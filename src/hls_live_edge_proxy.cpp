#include "hls_live_edge_proxy.h"

#include <QHostAddress>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTimer>
#include <limits>

#include "platform/fs_util.h"

namespace {

constexpr int kMaxRequestBytes = 16 * 1024;
constexpr qint64 kMaxManifestBytes = 2 * 1024 * 1024;
constexpr int kUpstreamTimeoutMs = 8000;
constexpr int kSocketIdleTimeoutMs = 5000;
constexpr int kMaxConcurrentSockets = 32;
constexpr int kMaxRegisteredSlots = 64;
constexpr int kMaxRegisteredVariants = 512;
constexpr int kMaxVariantsPerManifest = 64;
constexpr int kMaxRedirects = 3;
constexpr const char *kProxyUserAgent = "aimvc/0.5.1 (Omarchy Linux; +https://musicvideochannel.ai)";

QByteArray generateTokenHex() {
    QByteArray raw(32, Qt::Uninitialized);
    QRandomGenerator *rng = QRandomGenerator::system();
    for (int i = 0; i < raw.size(); i += 4) {
        const quint32 v = rng->generate();
        raw[i] = static_cast<char>((v >> 24) & 0xFF);
        raw[i + 1] = static_cast<char>((v >> 16) & 0xFF);
        raw[i + 2] = static_cast<char>((v >> 8) & 0xFF);
        raw[i + 3] = static_cast<char>(v & 0xFF);
    }
    return raw.toHex();
}

bool isStrictLoopbackHostHeader(const QString &hostHeader, quint16 expectedPort) {
    const QString h = hostHeader.trimmed().toLower();
    if (h.isEmpty() || expectedPort == 0)
        return false;
    return h == QStringLiteral("127.0.0.1:%1").arg(expectedPort)
           || h == QStringLiteral("localhost:%1").arg(expectedPort)
           || h == QStringLiteral("[::1]:%1").arg(expectedPort);
}

bool isLoopbackLiteralHost(const QString &host) {
    QString h = host.trimmed().toLower();
    while (h.endsWith(QLatin1Char('.')))
        h.chop(1);
    if (h.startsWith(QLatin1Char('[')) && h.endsWith(QLatin1Char(']')))
        h = h.mid(1, h.size() - 2);
    if (const qsizetype pct = h.indexOf(QLatin1Char('%')); pct >= 0)
        h = h.left(pct);
    return h == QStringLiteral("127.0.0.1") || h == QStringLiteral("localhost") || h == QStringLiteral("::1");
}

bool isShorthandOrNumericIpv4Host(const QString &host) {
    // Reject decimal/octal/hex single-integer or 2/3-part shorthand IPv4 hosts like `127.1`, `2130706433`, `0x7f000001`.
    static const QRegularExpression allNumLabels(QStringLiteral(R"(^(?:0x[0-9a-f]+|0[0-7]*|[0-9]+)(?:\.(?:0x[0-9a-f]+|0[0-7]*|[0-9]+)){0,3}$)"),
                                                 QRegularExpression::CaseInsensitiveOption);
    return allNumLabels.match(host).hasMatch();
}

// Rewrites ALL `*URI="..."` attributes inside an HLS tag (e.g. `URI=`, `SERVER-URI=`,
// `KEY-URI=`). Returns empty string if the tag contains any unsafe, unquoted, empty, or
// whitespace-only URI attribute.
QString rewriteUriAttributeSafe(const QString &tagLine, const QUrl &baseUrl, bool allowLoopbackTargets,
                                const std::function<QUrl(const QUrl &)> &mapUrl) {
    static const QRegularExpression badUriRe(
        QStringLiteral(R"re((?:^|[:, \t])[A-Z0-9-]*URI\s*=\s*(?:""|"\s*"|[^"\s]))re"),
        QRegularExpression::CaseInsensitiveOption);
    if (badUriRe.match(tagLine).hasMatch())
        return {};

    static const QRegularExpression uriAttrRe(
        QStringLiteral(R"re((^|[:, \t])([A-Z0-9-]*URI)\s*=\s*"([^"]+)")re"),
        QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatchIterator it = uriAttrRe.globalMatch(tagLine);
    if (!it.hasNext())
        return tagLine;

    QString out;
    out.reserve(tagLine.size() + 64);
    qsizetype lastPos = 0;
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString rawVal = m.captured(3).trimmed();
        if (rawVal.isEmpty())
            return {};
        const QUrl resolved = baseUrl.resolved(QUrl(rawVal));
        if (!HlsLiveEdgeProxy::isAllowedUpstreamUrl(resolved, allowLoopbackTargets))
            return {};
        const QUrl mapped = mapUrl ? mapUrl(resolved) : resolved;
        out.append(tagLine.mid(lastPos, m.capturedStart(0) - lastPos));
        out.append(m.captured(1));
        out.append(m.captured(2));
        out.append(QStringLiteral("=\"%1\"").arg(mapped.toString(QUrl::FullyEncoded)));
        lastPos = m.capturedEnd(0);
    }
    out.append(tagLine.mid(lastPos));
    return out;
}

QString extractKeyFormat(const QString &keyTagLine) {
    static const QRegularExpression kfRe(QStringLiteral(R"re(KEYFORMAT="([^"]*)")re"));
    const QRegularExpressionMatch m = kfRe.match(keyTagLine);
    return m.hasMatch() ? m.captured(1) : QStringLiteral("identity");
}

qint64 safeAddNonNegative(qint64 a, qint64 b) {
    if (a < 0)
        a = 0;
    if (b <= 0)
        return a;
    if (a > std::numeric_limits<qint64>::max() - b)
        return std::numeric_limits<qint64>::max();
    return a + b;
}

} // namespace

HlsLiveEdgeProxy::HlsLiveEdgeProxy(QObject *parent)
    : QObject(parent),
      m_token(generateTokenHex()) {
    connect(&m_server, &QTcpServer::newConnection, this, &HlsLiveEdgeProxy::handleNewConnection);
}

HlsLiveEdgeProxy::~HlsLiveEdgeProxy() {
    stop();
}

bool HlsLiveEdgeProxy::ensureStarted() {
    if (m_server.isListening())
        return true;
    return m_server.listen(QHostAddress::LocalHost, 0);
}

void HlsLiveEdgeProxy::stop() {
    if (m_server.isListening())
        m_server.close();
    const QList<QNetworkReply *> replies = m_activeReplies.values();
    m_activeReplies.clear();
    for (QNetworkReply *reply : replies) {
        if (reply) {
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
        }
    }
    const QList<QTcpSocket *> sockets = m_activeSockets.values();
    m_activeSockets.clear();
    for (QTcpSocket *sock : sockets) {
        if (sock) {
            sock->disconnect(this);
            sock->abort();
            sock->deleteLater();
        }
    }
    m_slots.clear();
    m_slotOrder.clear();
    m_variants.clear();
    m_variantUrlToId.clear();
    m_variantOrder.clear();
}

bool HlsLiveEdgeProxy::isRunning() const {
    return m_server.isListening();
}

quint16 HlsLiveEdgeProxy::port() const {
    return m_server.serverPort();
}

bool HlsLiveEdgeProxy::isValidSlotId(const QString &slotId) {
    if (slotId.isEmpty() || slotId.size() > 64 || slotId.endsWith(QStringLiteral(".m3u8"), Qt::CaseInsensitive))
        return false;
    if (slotId == QStringLiteral(".") || slotId == QStringLiteral("..") || slotId.contains(QStringLiteral("..")))
        return false;
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9._-]{1,64}$"));
    return re.match(slotId).hasMatch();
}

bool HlsLiveEdgeProxy::isPrivateOrLoopbackHost(const QString &host) {
    QString h = host.trimmed().toLower();
    while (h.endsWith(QLatin1Char('.')))
        h.chop(1);
    if (h.startsWith(QLatin1Char('[')) && h.endsWith(QLatin1Char(']')))
        h = h.mid(1, h.size() - 2);
    if (const qsizetype pct = h.indexOf(QLatin1Char('%')); pct >= 0)
        h = h.left(pct);
    if (h.isEmpty() || h == QStringLiteral("localhost") || h.endsWith(QStringLiteral(".localhost"))
        || h.endsWith(QStringLiteral(".local")) || h.endsWith(QStringLiteral(".internal"))
        || h.endsWith(QStringLiteral(".localdomain")) || h.endsWith(QStringLiteral(".arpa"))
        || h == QStringLiteral("metadata.goog") || h.endsWith(QStringLiteral(".metadata.goog"))
        || h == QStringLiteral("instance-data") || h.endsWith(QStringLiteral(".instance-data"))) {
        return true;
    }

    QHostAddress addr;
    if (addr.setAddress(h)) {
        if (addr.isLoopback() || addr.isLinkLocal() || addr.isMulticast() || addr.isNull()
            || addr.isUniqueLocalUnicast() || addr.isSiteLocal() || !addr.isGlobal()) {
            return true;
        }
        bool okV4 = false;
        const quint32 ip4 = addr.toIPv4Address(&okV4);
        if (okV4) {
            const quint8 a = (ip4 >> 24) & 0xFF;
            const quint8 b = (ip4 >> 16) & 0xFF;
            if (a == 0 || a == 10 || a == 127 || (a == 100 && (b & 0xC0) == 64)
                || (a == 169 && b == 254) || (a == 172 && b >= 16 && b <= 31)
                || (a == 192 && b == 168)) {
                return true;
            }
            return false;
        }
        if (addr.protocol() == QAbstractSocket::IPv6Protocol) {
            const Q_IPV6ADDR v6 = addr.toIPv6Address();
            const bool isAllZero96 = v6[0] == 0 && v6[1] == 0 && v6[2] == 0 && v6[3] == 0
                                     && v6[4] == 0 && v6[5] == 0 && v6[6] == 0 && v6[7] == 0
                                     && v6[8] == 0 && v6[9] == 0 && v6[10] == 0 && v6[11] == 0;
            if (isAllZero96) // ::/96 deprecated IPv4-compatible IPv6
                return true;
            if (v6[0] == 0x01 && v6[1] == 0x00 && v6[2] == 0 && v6[3] == 0 && v6[4] == 0
                && v6[5] == 0 && v6[6] == 0 && v6[7] == 0) // 100::/64 Discard-Only
                return true;
            if (v6[0] == 0x00 && v6[1] == 0x64 && v6[2] == 0xff && v6[3] == 0x9b) {
                if (v6[4] == 0 && v6[5] == 0 && v6[6] == 0 && v6[7] == 0 && v6[8] == 0
                    && v6[9] == 0 && v6[10] == 0 && v6[11] == 0) // 64:ff9b::/96 NAT64
                    return true;
                if (v6[4] == 0 && v6[5] == 1) // 64:ff9b:1::/48 Local-Use NAT64
                    return true;
            }
            if (v6[0] == 0x20 && v6[1] == 0x02) // 2002::/16 6to4
                return true;
            if (v6[0] == 0x20 && v6[1] == 0x01 && v6[2] == 0x00 && v6[3] == 0x00) // 2001::/32 Teredo
                return true;
            if (v6[0] == 0x20 && v6[1] == 0x01 && v6[2] == 0x00 && v6[3] == 0x02
                && v6[4] == 0 && v6[5] == 0) // 2001:2::/48 Benchmarking
                return true;
            if (v6[0] == 0x20 && v6[1] == 0x01 && v6[2] == 0x0d && v6[3] == 0xb8) // 2001:db8::/32 Docs
                return true;
        }
        return false;
    }

    if (isShorthandOrNumericIpv4Host(h))
        return true;
    return false;
}

bool HlsLiveEdgeProxy::isAllowedUpstreamUrl(const QUrl &url, bool allowLoopback) {
    if (!url.isValid() || url.isRelative() || !url.userInfo().isEmpty())
        return false;
    const QString host = url.host();
    if (host.isEmpty())
        return false;
    const QString scheme = url.scheme().toLower();
    if (scheme == QStringLiteral("https")) {
        if (isPrivateOrLoopbackHost(host))
            return allowLoopback && isLoopbackLiteralHost(host);
        return true;
    }
    if (allowLoopback && scheme == QStringLiteral("http") && isLoopbackLiteralHost(host))
        return true;
    return false;
}

bool HlsLiveEdgeProxy::isLikelyHlsUrl(const QUrl &url) {
    if (!isAllowedUpstreamUrl(url, /*allowLoopback=*/true))
        return false;
    const QString path = url.path().toLower();
    static const QStringList kNonHlsExts = {
        QStringLiteral(".mp4"),  QStringLiteral(".m4s"),  QStringLiteral(".m4v"),
        QStringLiteral(".ts"),   QStringLiteral(".mkv"),  QStringLiteral(".webm"),
        QStringLiteral(".mov"),  QStringLiteral(".mp3"),  QStringLiteral(".flac"),
        QStringLiteral(".ogg"),  QStringLiteral(".wav"),  QStringLiteral(".aac"),
    };
    for (const QString &ext : kNonHlsExts) {
        if (path.endsWith(ext))
            return false;
    }
    return path.endsWith(QStringLiteral(".m3u8")) || path.endsWith(QStringLiteral(".m3u"))
           || path.contains(QStringLiteral("playlist.m3u8"))
           || path.contains(QStringLiteral("master.m3u8"));
}

QUrl HlsLiveEdgeProxy::registerStream(const QString &slotId, const QUrl &upstreamUrl) {
    const QString cleanSlot = slotId.trimmed();
    if (!isValidSlotId(cleanSlot) || !isAllowedUpstreamUrl(upstreamUrl, /*allowLoopback=*/true))
        return upstreamUrl;
    if (!ensureStarted())
        return upstreamUrl;

    const bool allowLoopback = isLoopbackLiteralHost(upstreamUrl.host());
    if (!m_slots.contains(cleanSlot)) {
        while (m_slots.size() >= kMaxRegisteredSlots && !m_slotOrder.isEmpty()) {
            const QString evict = m_slotOrder.dequeue();
            m_slots.remove(evict);
        }
        m_slotOrder.enqueue(cleanSlot);
    }
    m_slots.insert(cleanSlot, UpstreamEntry{upstreamUrl, allowLoopback});
    return QUrl(QStringLiteral("http://127.0.0.1:%1/hls/%2/slot/%3.m3u8")
                    .arg(m_server.serverPort())
                    .arg(QString::fromLatin1(m_token), cleanSlot));
}

void HlsLiveEdgeProxy::clearSlot(const QString &slotId) {
    const QString clean = slotId.trimmed();
    m_slots.remove(clean);
}

QString HlsLiveEdgeProxy::registerVariantUrl(const QUrl &variantUrl, bool allowLoopback) {
    const QString key = variantUrl.toString(QUrl::FullyEncoded);
    auto existing = m_variantUrlToId.constFind(key);
    if (existing != m_variantUrlToId.constEnd())
        return existing.value();
    // Bounded FIFO eviction: evict only the single oldest entry, never wipe active variants.
    while (m_variants.size() >= kMaxRegisteredVariants && !m_variantOrder.isEmpty()) {
        const QString oldestId = m_variantOrder.dequeue();
        if (auto it = m_variants.find(oldestId); it != m_variants.end()) {
            m_variantUrlToId.remove(it->url.toString(QUrl::FullyEncoded));
            m_variants.erase(it);
        }
    }
    const QString id = QStringLiteral("v%1").arg(++m_nextVariantSeq);
    m_variants.insert(id, UpstreamEntry{variantUrl, allowLoopback});
    m_variantUrlToId.insert(key, id);
    m_variantOrder.enqueue(id);
    return id;
}

QByteArray HlsLiveEdgeProxy::rewritePlaylist(const QByteArray &rawManifest, const QUrl &upstreamUrl,
                                             const std::function<QUrl(const QUrl &)> &registerVariant,
                                             int liveEdgeSegments, bool allowLoopbackTargets) {
    const QString text = QString::fromUtf8(rawManifest);
    const QStringList rawLines = text.split(QLatin1Char('\n'));
    QStringList lines;
    lines.reserve(rawLines.size());
    for (QString ln : rawLines) {
        if (ln.endsWith(QLatin1Char('\r')))
            ln.chop(1);
        const QString trimmed = ln.trimmed();
        if (!trimmed.isEmpty())
            lines.append(trimmed);
    }
    if (lines.isEmpty() || !lines.first().startsWith(QStringLiteral("#EXTM3U")))
        return rawManifest;

    bool isMaster = false;
    bool hasEndList = false;
    bool hasRelativeByteRange = false;
    for (const QString &ln : lines) {
        if (ln.startsWith(QStringLiteral("#EXT-X-STREAM-INF:"))
            || ln.startsWith(QStringLiteral("#EXT-X-I-FRAME-STREAM-INF:"))) {
            isMaster = true;
        } else if (ln == QStringLiteral("#EXT-X-ENDLIST")) {
            hasEndList = true;
        } else if (ln.startsWith(QStringLiteral("#EXT-X-BYTERANGE:")) && !ln.contains(QLatin1Char('@'))) {
            hasRelativeByteRange = true;
        }
    }

    // 1. Master playlist: rewrite validated variant playlists to route back through the local proxy.
    if (isMaster) {
        QStringList out;
        out.reserve(lines.size());
        QString pendingStreamInf;
        int registeredCount = 0;
        for (const QString &ln : lines) {
            if (ln.startsWith(QStringLiteral("#EXT-X-STREAM-INF:"))) {
                pendingStreamInf = ln;
            } else if (ln.startsWith(QStringLiteral("#EXT-X-MEDIA:"))) {
                pendingStreamInf.clear();
                const QString rewritten = rewriteUriAttributeSafe(
                    ln, upstreamUrl, allowLoopbackTargets,
                    [&registerVariant, &registeredCount, allowLoopbackTargets](const QUrl &u) {
                        if (registerVariant && registeredCount < kMaxVariantsPerManifest
                            && isAllowedUpstreamUrl(u, allowLoopbackTargets)) {
                            ++registeredCount;
                            return registerVariant(u);
                        }
                        return u;
                    });
                if (!rewritten.isEmpty())
                    out.append(rewritten);
            } else if (ln.startsWith(QStringLiteral("#EXT-X-I-FRAME-STREAM-INF:"))) {
                pendingStreamInf.clear();
                const QString rewritten = rewriteUriAttributeSafe(
                    ln, upstreamUrl, allowLoopbackTargets, [](const QUrl &u) { return u; });
                if (!rewritten.isEmpty())
                    out.append(rewritten);
            } else if (ln.startsWith(QLatin1Char('#'))) {
                pendingStreamInf.clear();
                out.append(ln);
            } else if (!pendingStreamInf.isEmpty()) {
                const QUrl resolved = upstreamUrl.resolved(QUrl(ln));
                if (isAllowedUpstreamUrl(resolved, allowLoopbackTargets)) {
                    out.append(pendingStreamInf);
                    if (registerVariant && registeredCount < kMaxVariantsPerManifest) {
                        ++registeredCount;
                        out.append(registerVariant(resolved).toString(QUrl::FullyEncoded));
                    } else {
                        out.append(resolved.toString(QUrl::FullyEncoded));
                    }
                }
                pendingStreamInf.clear();
            }
        }
        return (out.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8();
    }

    // 2. Media playlist: parse header tags and per-segment entries.
    struct SegmentEntry {
        QStringList tags;
        QString uri;
        bool hadDiscontinuity = false;
        QHash<QString, QString> activeKeysByFormat;
        QString activeMapTag;
    };

    QStringList headerLines;
    QStringList trailingLines;
    QList<SegmentEntry> segments;

    bool hasMediaSequence = false;
    qint64 mediaSequence = 0;
    bool hasDiscontSequence = false;
    qint64 discontSequence = 0;

    QStringList pendingSegTags;
    bool pendingDiscontinuity = false;
    QHash<QString, QString> currentKeysByFormat;
    QString currentMapTag;
    bool seenSegment = false;

    for (const QString &ln : lines) {
        if (ln.startsWith(QStringLiteral("#EXT-X-MEDIA-SEQUENCE:"))) {
            bool ok = false;
            const qint64 v = ln.mid(22).trimmed().toLongLong(&ok);
            if (ok && v >= 0) {
                mediaSequence = v;
                hasMediaSequence = true;
            }
            if (!seenSegment)
                headerLines.append(QStringLiteral("__MEDIA_SEQ__"));
            continue;
        }
        if (ln.startsWith(QStringLiteral("#EXT-X-DISCONTINUITY-SEQUENCE:"))) {
            bool ok = false;
            const qint64 v = ln.mid(30).trimmed().toLongLong(&ok);
            if (ok && v >= 0) {
                discontSequence = v;
                hasDiscontSequence = true;
            }
            if (!seenSegment)
                headerLines.append(QStringLiteral("__DISCONT_SEQ__"));
            continue;
        }
        if (ln == QStringLiteral("#EXT-X-ENDLIST")) {
            trailingLines.append(ln);
            continue;
        }
        if (ln.startsWith(QStringLiteral("#EXT-X-KEY:"))) {
            const QString rewritten = rewriteUriAttributeSafe(
                ln, upstreamUrl, allowLoopbackTargets, [](const QUrl &u) { return u; });
            if (!rewritten.isEmpty()) {
                currentKeysByFormat.insert(extractKeyFormat(rewritten), rewritten);
                pendingSegTags.append(rewritten);
            }
            continue;
        }
        if (ln.startsWith(QStringLiteral("#EXT-X-MAP:"))) {
            const QString rewritten = rewriteUriAttributeSafe(
                ln, upstreamUrl, allowLoopbackTargets, [](const QUrl &u) { return u; });
            if (!rewritten.isEmpty()) {
                currentMapTag = rewritten;
                pendingSegTags.append(rewritten);
            }
            continue;
        }
        if (ln.startsWith(QStringLiteral("#EXTINF:"))
            || ln.startsWith(QStringLiteral("#EXT-X-PROGRAM-DATE-TIME:"))
            || ln.startsWith(QStringLiteral("#EXT-X-BYTERANGE:"))
            || ln.startsWith(QStringLiteral("#EXT-X-BITRATE:"))
            || ln.startsWith(QStringLiteral("#EXT-X-GAP"))
            || ln == QStringLiteral("#EXT-X-DISCONTINUITY")) {
            if (ln == QStringLiteral("#EXT-X-DISCONTINUITY"))
                pendingDiscontinuity = true;
            pendingSegTags.append(ln);
            continue;
        }
        if (ln.startsWith(QLatin1Char('#'))) {
            if (!seenSegment)
                headerLines.append(ln);
            else
                pendingSegTags.append(ln);
            continue;
        }

        // Segment URI line: validate against SSRF / scheme policy and resolve directly upstream.
        seenSegment = true;
        const QUrl resolved = upstreamUrl.resolved(QUrl(ln));
        if (isAllowedUpstreamUrl(resolved, allowLoopbackTargets)) {
            SegmentEntry entry;
            entry.tags = pendingSegTags;
            entry.uri = resolved.toString(QUrl::FullyEncoded);
            entry.hadDiscontinuity = pendingDiscontinuity;
            entry.activeKeysByFormat = currentKeysByFormat;
            entry.activeMapTag = currentMapTag;
            segments.append(entry);
        }
        pendingSegTags.clear();
        pendingDiscontinuity = false;
    }

    const int keepCount = qMax(1, liveEdgeSegments);
    // Do not trim playlists using relative #EXT-X-BYTERANGE without @offset (RFC 8216 offset chain).
    const int dropCount = (!hasEndList && !hasRelativeByteRange && segments.size() > keepCount)
                              ? (static_cast<int>(segments.size()) - keepCount)
                              : 0;

    qint64 droppedDisconts = 0;
    QHash<QString, QString> carriedKeysByFormat;
    QString carriedMapTag;
    for (int i = 0; i < dropCount; ++i) {
        if (segments.at(i).hadDiscontinuity)
            ++droppedDisconts;
        if (!segments.at(i).activeKeysByFormat.isEmpty())
            carriedKeysByFormat = segments.at(i).activeKeysByFormat;
        if (!segments.at(i).activeMapTag.isEmpty())
            carriedMapTag = segments.at(i).activeMapTag;
    }

    const qint64 finalMediaSeq = safeAddNonNegative(mediaSequence, dropCount);
    const qint64 finalDiscontSeq = safeAddNonNegative(discontSequence, droppedDisconts);

    QStringList out;
    out.reserve(lines.size() + 6);
    bool emittedMediaSeq = false;
    bool emittedDiscontSeq = false;
    for (const QString &h : headerLines) {
        if (h == QStringLiteral("__MEDIA_SEQ__")) {
            out.append(QStringLiteral("#EXT-X-MEDIA-SEQUENCE:%1").arg(finalMediaSeq));
            emittedMediaSeq = true;
        } else if (h == QStringLiteral("__DISCONT_SEQ__")) {
            out.append(QStringLiteral("#EXT-X-DISCONTINUITY-SEQUENCE:%1").arg(finalDiscontSeq));
            emittedDiscontSeq = true;
        } else {
            out.append(h);
        }
    }
    if (!emittedMediaSeq && (hasMediaSequence || dropCount > 0))
        out.append(QStringLiteral("#EXT-X-MEDIA-SEQUENCE:%1").arg(finalMediaSeq));
    if (!emittedDiscontSeq && (hasDiscontSequence || droppedDisconts > 0))
        out.append(QStringLiteral("#EXT-X-DISCONTINUITY-SEQUENCE:%1").arg(finalDiscontSeq));

    if (dropCount > 0 && dropCount < segments.size()) {
        const SegmentEntry &firstKept = segments.at(dropCount);
        QSet<QString> firstKeyFormats;
        bool hasMap = false;
        for (const QString &t : firstKept.tags) {
            if (t.startsWith(QStringLiteral("#EXT-X-KEY:")))
                firstKeyFormats.insert(extractKeyFormat(t));
            else if (t.startsWith(QStringLiteral("#EXT-X-MAP:")))
                hasMap = true;
        }
        for (auto it = carriedKeysByFormat.constBegin(); it != carriedKeysByFormat.constEnd(); ++it) {
            if (!firstKeyFormats.contains(it.key()))
                out.append(it.value());
        }
        if (!carriedMapTag.isEmpty() && !hasMap)
            out.append(carriedMapTag);
    }

    for (int i = dropCount; i < segments.size(); ++i) {
        out.append(segments.at(i).tags);
        out.append(segments.at(i).uri);
    }
    out.append(trailingLines);
    return (out.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8();
}

void HlsLiveEdgeProxy::handleNewConnection() {
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        if (m_activeSockets.size() >= kMaxConcurrentSockets) {
            sendResponse(socket, 503, "Service Unavailable", "text/plain", "too many connections\n");
            socket->deleteLater();
            continue;
        }
        m_activeSockets.insert(socket);
        auto buffer = std::make_shared<QByteArray>();
        auto handled = std::make_shared<bool>(false);
        auto *idleTimer = new QTimer(socket);
        idleTimer->setSingleShot(true);
        idleTimer->setInterval(kSocketIdleTimeoutMs);
        connect(idleTimer, &QTimer::timeout, socket, [this, socket, handled] {
            if (!*handled) {
                *handled = true;
                sendResponse(socket, 408, "Request Timeout", "text/plain", "request timeout\n");
            } else {
                socket->abort();
            }
        });
        idleTimer->start();

        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            m_activeSockets.remove(socket);
            socket->deleteLater();
        });
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer, handled, idleTimer] {
            if (*handled)
                return;
            buffer->append(socket->read(kMaxRequestBytes - buffer->size()));
            if (buffer->size() >= kMaxRequestBytes && !buffer->contains("\r\n\r\n")) {
                *handled = true;
                idleTimer->stop();
                sendResponse(socket, 431, "Request Header Fields Too Large", "text/plain", "headers too large\n");
                return;
            }
            if (buffer->contains("\r\n\r\n")) {
                *handled = true;
                idleTimer->stop();
                handleHttpRequest(socket, *buffer);
            }
        });
    }
}

void HlsLiveEdgeProxy::handleHttpRequest(QTcpSocket *socket, const QByteArray &rawRequest) {
    const int hdrEnd = rawRequest.indexOf("\r\n\r\n");
    const QList<QByteArray> headerLines = rawRequest.left(hdrEnd).split('\n');
    if (headerLines.isEmpty()) {
        sendResponse(socket, 400, "Bad Request", "text/plain", "malformed request\n");
        return;
    }

    const QByteArray requestLine = headerLines.first().trimmed();
    const QList<QByteArray> reqParts = requestLine.split(' ');
    if (reqParts.size() != 3 || (reqParts.at(2) != "HTTP/1.1" && reqParts.at(2) != "HTTP/1.0")) {
        sendResponse(socket, 400, "Bad Request", "text/plain", "malformed request line\n");
        return;
    }

    const QByteArray method = reqParts.at(0);
    if (method != "GET" && method != "HEAD") {
        sendResponse(socket, 405, "Method Not Allowed", "text/plain", "method not allowed\n");
        return;
    }
    const bool headOnly = (method == "HEAD");

    QString hostHeader;
    int hostCount = 0;
    bool hasOriginHeader = false;
    bool hasBadFraming = false;
    for (int i = 1; i < headerLines.size(); ++i) {
        const QByteArray ln = headerLines.at(i).trimmed();
        if (ln.isEmpty())
            continue;
        const int colon = ln.indexOf(':');
        if (colon <= 0) {
            hasBadFraming = true;
            break;
        }
        const QByteArray name = ln.left(colon).trimmed().toLower();
        const QByteArray val = ln.mid(colon + 1).trimmed();
        if (name == "host") {
            ++hostCount;
            hostHeader = QString::fromLatin1(val);
        } else if (name == "origin") {
            hasOriginHeader = true;
        } else if (name == "transfer-encoding") {
            hasBadFraming = true;
        } else if (name == "content-length") {
            bool ok = false;
            const qint64 cl = val.toLongLong(&ok);
            if (!ok || cl != 0)
                hasBadFraming = true;
        }
    }

    if (hasBadFraming || hostCount != 1) {
        sendResponse(socket, 400, "Bad Request", "text/plain", "invalid headers\n", headOnly);
        return;
    }

    // Strict CSRF & DNS-rebinding guards matching McpLoopbackServer.
    if (hasOriginHeader || !isStrictLoopbackHostHeader(hostHeader, m_server.serverPort())) {
        sendResponse(socket, 403, "Forbidden", "text/plain", "forbidden\n", headOnly);
        return;
    }

    const QString path = QString::fromUtf8(reqParts.at(1)).section(QLatin1Char('?'), 0, 0);
    // Expected: /hls/<token>/slot/<slotId>.m3u8 OR /hls/<token>/variant/<varId>.m3u8
    const QStringList segs = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (segs.size() != 4 || segs.at(0) != QStringLiteral("hls")) {
        sendResponse(socket, 404, "Not Found", "text/plain", "not found\n", headOnly);
        return;
    }
    if (!omarchy::fs::constantTimeEquals(segs.at(1).toLatin1(), m_token)) {
        sendResponse(socket, 403, "Forbidden", "text/plain", "forbidden\n", headOnly);
        return;
    }

    const QString kind = segs.at(2);
    QString id = segs.at(3);
    if (id.endsWith(QStringLiteral(".m3u8")))
        id.chop(5);

    UpstreamEntry entry;
    if (kind == QStringLiteral("slot"))
        entry = m_slots.value(id);
    else if (kind == QStringLiteral("variant"))
        entry = m_variants.value(id);

    if (!isAllowedUpstreamUrl(entry.url, entry.allowLoopback)) {
        sendResponse(socket, 404, "Not Found", "text/plain", "unknown stream\n", headOnly);
        return;
    }

    fetchUpstreamManifest(QPointer<QTcpSocket>(socket), entry.url, entry.allowLoopback, headOnly, kMaxRedirects);
}

void HlsLiveEdgeProxy::fetchUpstreamManifest(QPointer<QTcpSocket> sockGuard, const QUrl &targetUrl,
                                             bool allowLoopback, bool headOnly, int redirectsRemaining) {
    if (!sockGuard || sockGuard->state() != QAbstractSocket::ConnectedState)
        return;

    QNetworkRequest req(targetUrl);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kProxyUserAgent));
    req.setRawHeader("Accept", "application/vnd.apple.mpegurl, application/x-mpegURL, */*");
    req.setTransferTimeout(kUpstreamTimeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);

    QNetworkReply *reply = m_network.get(req);
    m_activeReplies.insert(reply);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, sockGuard, targetUrl, allowLoopback, headOnly, redirectsRemaining] {
                m_activeReplies.remove(reply);
                reply->deleteLater();
                if (!sockGuard || sockGuard->state() != QAbstractSocket::ConnectedState)
                    return;

                const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if ((code == 301 || code == 302 || code == 303 || code == 307 || code == 308)
                    && redirectsRemaining > 0) {
                    const QUrl redirTarget = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
                    const QUrl nextUrl = targetUrl.resolved(redirTarget);
                    if (isAllowedUpstreamUrl(nextUrl, allowLoopback)) {
                        fetchUpstreamManifest(sockGuard, nextUrl, allowLoopback, headOnly, redirectsRemaining - 1);
                        return;
                    }
                    sendResponse(sockGuard, 502, "Bad Gateway", "text/plain", "blocked redirect target\n", headOnly);
                    return;
                }

                const QByteArray body = reply->read(kMaxManifestBytes + 1);
                if (body.size() > kMaxManifestBytes) {
                    sendResponse(sockGuard, 502, "Bad Gateway", "text/plain", "upstream manifest too large\n", headOnly);
                    return;
                }
                if (reply->error() != QNetworkReply::NoError || code < 200 || code >= 300) {
                    const int outCode = (code >= 400 && code < 600) ? code : 502;
                    sendResponse(sockGuard, outCode, "Upstream Error", "text/plain", "upstream error\n", headOnly);
                    return;
                }

                const QUrl effectiveUrl = reply->url().isValid() ? reply->url() : targetUrl;
                const QByteArray rewritten = rewritePlaylist(
                    body, effectiveUrl,
                    [this, allowLoopback](const QUrl &variantUrl) -> QUrl {
                        const QString varId = registerVariantUrl(variantUrl, allowLoopback);
                        return QUrl(QStringLiteral("http://127.0.0.1:%1/hls/%2/variant/%3.m3u8")
                                        .arg(m_server.serverPort())
                                        .arg(QString::fromLatin1(m_token), varId));
                    },
                    kDefaultLiveEdgeSegments, allowLoopback);

                sendResponse(sockGuard, 200, "OK", "application/vnd.apple.mpegurl", rewritten, headOnly);
            });
}

void HlsLiveEdgeProxy::sendResponse(QTcpSocket *socket, int statusCode, const QByteArray &reason,
                                    const QByteArray &contentType, const QByteArray &body, bool headOnly) {
    if (!socket || socket->state() != QAbstractSocket::ConnectedState)
        return;
    QByteArray resp;
    resp.reserve(320 + (headOnly ? 0 : body.size()));
    resp.append("HTTP/1.1 ");
    resp.append(QByteArray::number(statusCode));
    resp.append(' ');
    resp.append(reason);
    resp.append("\r\nContent-Type: ");
    resp.append(contentType);
    resp.append("\r\nX-Content-Type-Options: nosniff"
                "\r\nReferrer-Policy: no-referrer"
                "\r\nCache-Control: no-store, no-cache"
                "\r\nConnection: close"
                "\r\nContent-Length: ");
    resp.append(QByteArray::number(body.size()));
    resp.append("\r\n\r\n");
    if (!headOnly)
        resp.append(body);
    socket->write(resp);
    socket->disconnectFromHost();
}
