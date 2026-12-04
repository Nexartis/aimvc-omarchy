#include "playlist_codec.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QUrlQuery>
#include <QtEndian>
#include <algorithm>
#include <memory>

namespace {

QString sanitizeLine(QString s) {
    s.replace(QLatin1Char('\r'), QLatin1Char(' '));
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return s.trimmed();
}

} // namespace

bool PlaylistCodec::isSafeExternalUrl(const QString &url, bool allowLocalFiles) {
    const QString s = url.trimmed();
    if (s.isEmpty() || s.size() > 4096)
        return false;
    if (s.contains(QLatin1Char('\n')) || s.contains(QLatin1Char('\r')))
        return false;
    const QUrl parsed(s);
    if (!parsed.isValid())
        return false;
    const QString scheme = parsed.scheme().toLower();
    if (scheme == QStringLiteral("https") || scheme == QStringLiteral("http"))
        return !parsed.host().isEmpty();
    if (allowLocalFiles && scheme == QStringLiteral("file"))
        return !parsed.toLocalFile().isEmpty();
    return false;
}

QString PlaylistCodec::slugifyFilename(const QString &title) {
    QString slug = title.toLower().trimmed();
    static const QRegularExpression nonAlnum(QStringLiteral("[^a-z0-9]+"));
    slug.replace(nonAlnum, QStringLiteral("-"));
    while (slug.startsWith(QLatin1Char('-')))
        slug.remove(0, 1);
    while (slug.endsWith(QLatin1Char('-')))
        slug.chop(1);
    if (slug.isEmpty())
        slug = QStringLiteral("aimvc-playlist");
    return slug.left(48);
}

QString PlaylistCodec::formatTotalDuration(int totalSeconds) {
    if (totalSeconds <= 0)
        return QStringLiteral("0m");
    const int hours = totalSeconds / 3600;
    const int mins = (totalSeconds % 3600) / 60;
    if (hours > 0)
        return QStringLiteral("%1h %2m").arg(hours).arg(mins, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1m").arg(qMax(1, mins));
}

QStringList PlaylistCodec::extractUniqueDomains(const SmartChannel &channel) {
    QSet<QString> domains;
    for (const MediaItem &item : channel.items) {
        const QStringList candidates = {item.playableUrl, item.sourceUri};
        for (const QString &u : candidates) {
            if (u.isEmpty())
                continue;
            const QUrl parsed(u);
            const QString scheme = parsed.scheme().toLower();
            if (scheme == QStringLiteral("file")) {
                domains.insert(QStringLiteral("local-file"));
            } else if (!parsed.host().isEmpty()) {
                domains.insert(parsed.host().toLower());
            }
        }
    }
    QStringList out = domains.values();
    std::sort(out.begin(), out.end());
    return out;
}

QString PlaylistCodec::encodeShareUri(const SmartChannel &channel) {
    QJsonObject root;
    root.insert(QStringLiteral("v"), 1);
    root.insert(QStringLiteral("t"), channel.title.left(120));
    if (!channel.folder.isEmpty())
        root.insert(QStringLiteral("f"), channel.folder.left(60));
    if (!channel.playMode.isEmpty() && channel.playMode != QStringLiteral("sequential"))
        root.insert(QStringLiteral("m"), channel.playMode);
    if (!channel.query.isEmpty())
        root.insert(QStringLiteral("q"), channel.query.left(120));
    if (!channel.description.isEmpty())
        root.insert(QStringLiteral("ds"), channel.description.left(320));
    if (!channel.genre.isEmpty())
        root.insert(QStringLiteral("gn"), channel.genre.left(48));
    if (!channel.mood.isEmpty())
        root.insert(QStringLiteral("md"), channel.mood.left(48));
    if (!channel.curatorNote.isEmpty())
        root.insert(QStringLiteral("cn"), channel.curatorNote.left(240));
    if (!channel.tags.isEmpty()) {
        QJsonArray tarr;
        for (const QString &tag : channel.tags.mid(0, 12))
            tarr.append(tag.left(32));
        root.insert(QStringLiteral("g"), tarr);
    }

    QJsonArray items;
    const int cap = qMin(static_cast<int>(channel.items.size()), kMaxImportItems);
    for (int i = 0; i < cap; ++i) {
        const MediaItem &m = channel.items.at(i);
        // Never leak local file paths in public share URIs.
        const bool srcSafe = isSafeExternalUrl(m.sourceUri, false);
        const bool playSafe = isSafeExternalUrl(m.playableUrl, false);
        if (!srcSafe && !playSafe)
            continue;
        QJsonObject obj;
        if (!m.connector.isEmpty())
            obj.insert(QStringLiteral("c"), m.connector);
        obj.insert(QStringLiteral("t"), m.title.left(160));
        if (!m.creator.isEmpty())
            obj.insert(QStringLiteral("a"), m.creator.left(80));
        if (m.durationSec > 0)
            obj.insert(QStringLiteral("d"), m.durationSec);
        if (srcSafe)
            obj.insert(QStringLiteral("u"), m.sourceUri);
        if (playSafe && m.playableUrl != m.sourceUri)
            obj.insert(QStringLiteral("p"), m.playableUrl);
        if (m.live)
            obj.insert(QStringLiteral("l"), true);
        items.append(obj);
    }
    root.insert(QStringLiteral("i"), items);

    const QByteArray compact = QJsonDocument(root).toJson(QJsonDocument::Compact);
    const QByteArray compressed = qCompress(compact, 9);
    const QByteArray b64 = compressed.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QStringLiteral("aimvc://playlist?v=1&d=") + QString::fromLatin1(b64);
}

PlaylistDecodeResult PlaylistCodec::decodeShareUri(const QString &uri) {
    PlaylistDecodeResult out;
    out.format = QStringLiteral("uri");
    const QString trimmed = uri.trimmed();
    const QUrl parsed(trimmed);
    const QString scheme = parsed.scheme().toLower();
    if (!parsed.isValid() || (scheme != QStringLiteral("omarchytv") && scheme != QStringLiteral("aimvc"))
        || parsed.host().compare(QStringLiteral("playlist"), Qt::CaseInsensitive) != 0) {
        out.error = QStringLiteral("Not a valid aimvc:// or omarchytv:// playlist link");
        return out;
    }

    const QUrlQuery q(parsed);
    const QString dataParam = q.queryItemValue(QStringLiteral("d"), QUrl::FullyDecoded).trimmed();
    if (dataParam.isEmpty()) {
        out.error = QStringLiteral("Share link is missing playlist payload");
        return out;
    }
    if (dataParam.size() > kMaxShareUriB64Bytes) {
        out.error = QStringLiteral("Share link exceeds maximum safe size");
        return out;
    }

    const QByteArray compressed = QByteArray::fromBase64(dataParam.toLatin1(), QByteArray::Base64UrlEncoding);
    if (compressed.size() < 6) {
        out.error = QStringLiteral("Corrupted share link payload");
        return out;
    }

    // Anti-zip-bomb guard: check Qt qCompress 4-byte big-endian expected length before inflating.
    const quint32 expectedLen = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(compressed.constData()));
    if (expectedLen == 0 || expectedLen > kMaxUncompressedBytes) {
        out.error = QStringLiteral("Share link payload exceeds safe decompression limit");
        return out;
    }

    const QByteArray raw = qUncompress(compressed);
    if (raw.isEmpty() || static_cast<quint32>(raw.size()) > kMaxUncompressedBytes) {
        out.error = QStringLiteral("Could not decompress share link");
        return out;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        out.error = QStringLiteral("Invalid JSON in share link");
        return out;
    }

    const QJsonObject root = doc.object();
    SmartChannel sc;
    sc.title = root.value(QStringLiteral("t")).toString().trimmed().left(120);
    if (sc.title.isEmpty())
        sc.title = QStringLiteral("Shared Playlist");
    sc.folder = root.value(QStringLiteral("f")).toString().trimmed().left(60);
    sc.playMode = root.value(QStringLiteral("m")).toString(QStringLiteral("sequential")).trimmed().toLower();
    if (sc.playMode != QStringLiteral("shuffle") && sc.playMode != QStringLiteral("loop"))
        sc.playMode = QStringLiteral("sequential");
    sc.query = root.value(QStringLiteral("q")).toString().trimmed().left(120);
    sc.description = root.value(QStringLiteral("ds")).toString().trimmed().left(600);
    sc.genre = root.value(QStringLiteral("gn")).toString().trimmed().left(48);
    sc.mood = root.value(QStringLiteral("md")).toString().trimmed().left(48);
    sc.curatorNote = root.value(QStringLiteral("cn")).toString().trimmed().left(400);
    for (const QJsonValue &tv : root.value(QStringLiteral("g")).toArray()) {
        const QString tag = tv.toString().trimmed();
        if (!tag.isEmpty() && sc.tags.size() < 12)
            sc.tags.append(tag.left(32));
    }

    QSet<QString> conns;
    int idx = 0;
    for (const QJsonValue &iv : root.value(QStringLiteral("i")).toArray()) {
        if (sc.items.size() >= kMaxImportItems)
            break;
        const QJsonObject o = iv.toObject();
        const QString src = o.value(QStringLiteral("u")).toString().trimmed();
        const QString play = o.value(QStringLiteral("p")).toString().trimmed();
        const bool srcOk = isSafeExternalUrl(src, false);
        const bool playOk = isSafeExternalUrl(play, false);
        if (!srcOk && !playOk)
            continue;

        MediaItem m;
        m.connector = o.value(QStringLiteral("c")).toString(QStringLiteral("iptv")).trimmed().toLower();
        m.title = o.value(QStringLiteral("t")).toString().trimmed().left(160);
        if (m.title.isEmpty())
            m.title = QStringLiteral("Stream %1").arg(idx + 1);
        m.creator = o.value(QStringLiteral("a")).toString().trimmed().left(80);
        m.durationSec = qMax(0, o.value(QStringLiteral("d")).toInt());
        m.sourceUri = srcOk ? src : play;
        m.playableUrl = playOk ? play : QString();
        m.live = o.value(QStringLiteral("l")).toBool(false);
        m.id = QStringLiteral("shared-%1-%2").arg(m.connector).arg(++idx);
        sc.items.append(m);
        conns.insert(m.connector);
    }

    if (sc.items.isEmpty()) {
        out.error = QStringLiteral("Share link contained no safe HTTP/HTTPS stream items");
        return out;
    }

    sc.connectors = conns.values();
    sc.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    out.ok = true;
    out.channel = sc;
    out.domains = extractUniqueDomains(sc);
    return out;
}

QByteArray PlaylistCodec::toBundleJson(const SmartChannel &channel) {
    QJsonObject root = channel.toJson();
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("format"), QStringLiteral("aimvc-playlist"));
    root.insert(QStringLiteral("exportedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

PlaylistDecodeResult PlaylistCodec::fromBundleJson(const QByteArray &jsonBytes, bool allowLocalFiles) {
    PlaylistDecodeResult out;
    out.format = QStringLiteral("json");
    if (jsonBytes.size() > 2 * 1024 * 1024) {
        out.error = QStringLiteral("Playlist JSON file is too large (>2 MiB)");
        return out;
    }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        out.error = QStringLiteral("Invalid AIMVC JSON playlist");
        return out;
    }

    SmartChannel sc = SmartChannel::fromJson(doc.object());
    sc.id.clear(); // Always assign a clean local ID on import.
    if (sc.title.isEmpty())
        sc.title = QStringLiteral("Imported Playlist");

    QList<MediaItem> safeItems;
    QSet<QString> conns;
    for (MediaItem m : sc.items) {
        if (safeItems.size() >= kMaxImportItems)
            break;
        const bool srcOk = isSafeExternalUrl(m.sourceUri, allowLocalFiles);
        const bool playOk = isSafeExternalUrl(m.playableUrl, allowLocalFiles);
        if (!srcOk && !playOk)
            continue;
        if (!srcOk)
            m.sourceUri = m.playableUrl;
        if (!playOk)
            m.playableUrl.clear();
        if (m.connector.isEmpty())
            m.connector = QStringLiteral("iptv");
        safeItems.append(m);
        conns.insert(m.connector);
    }

    if (safeItems.isEmpty()) {
        out.error = QStringLiteral("No valid playable items found in JSON playlist");
        return out;
    }

    sc.items = safeItems;
    sc.connectors = conns.values();
    sc.cursor = 0;
    out.ok = true;
    out.channel = sc;
    out.domains = extractUniqueDomains(sc);
    return out;
}

QString PlaylistCodec::toExtendedM3u8(const SmartChannel &channel) {
    QStringList lines;
    lines << QStringLiteral("#EXTM3U");
    lines << QStringLiteral("#PLAYLIST:") + sanitizeLine(channel.title);
    if (!channel.folder.isEmpty())
        lines << QStringLiteral("#EXT-OMARCHY-FOLDER:") + sanitizeLine(channel.folder);
    if (!channel.playMode.isEmpty())
        lines << QStringLiteral("#EXT-OMARCHY-PLAYMODE:") + sanitizeLine(channel.playMode);
    if (!channel.query.isEmpty())
        lines << QStringLiteral("#EXT-OMARCHY-QUERY:") + sanitizeLine(channel.query);

    for (const MediaItem &item : channel.items) {
        const QString url = !item.playableUrl.isEmpty() ? item.playableUrl : item.sourceUri;
        if (url.isEmpty())
            continue;
        const int dur = item.live ? -1 : (item.durationSec > 0 ? item.durationSec : -1);
        QString extinf = QStringLiteral("#EXTINF:%1").arg(dur);
        if (!channel.folder.isEmpty()) {
            QString safeFolder = sanitizeLine(channel.folder);
            safeFolder.replace(QLatin1Char('"'), QLatin1Char('\''));
            extinf += QStringLiteral(" group-title=\"%1\"").arg(safeFolder);
        }
        extinf += QLatin1Char(',') + sanitizeLine(item.title);
        lines << extinf;
        if (!item.connector.isEmpty())
            lines << QStringLiteral("#EXT-OMARCHY-CONNECTOR:") + sanitizeLine(item.connector);
        if (!item.creator.isEmpty())
            lines << QStringLiteral("#EXT-OMARCHY-CREATOR:") + sanitizeLine(item.creator);
        if (!item.sourceUri.isEmpty() && item.sourceUri != url)
            lines << QStringLiteral("#EXT-OMARCHY-SOURCE:") + sanitizeLine(item.sourceUri);
        lines << sanitizeLine(url);
    }

    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

PlaylistDecodeResult PlaylistCodec::fromExtendedM3u8(const QString &m3uText, const QString &fallbackTitle,
                                                     bool allowLocalFiles) {
    PlaylistDecodeResult out;
    out.format = QStringLiteral("m3u8");

    SmartChannel sc;
    sc.title = fallbackTitle.trimmed();

    const QStringList lines = m3uText.split(QRegularExpression(QStringLiteral("\\r?\\n")));
    static const QRegularExpression groupRe(QStringLiteral("group-title=\"([^\"]*)\""));

    QString pendingTitle;
    QString pendingConnector;
    QString pendingCreator;
    QString pendingSource;
    int pendingDuration = 0;
    QSet<QString> conns;
    int idx = 0;

    for (const QString &raw : lines) {
        if (sc.items.size() >= kMaxImportItems)
            break;
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith(QStringLiteral("#PLAYLIST:"), Qt::CaseInsensitive)) {
            sc.title = line.mid(10).trimmed().left(120);
        } else if (line.startsWith(QStringLiteral("#EXT-OMARCHY-FOLDER:"), Qt::CaseInsensitive)) {
            sc.folder = line.mid(20).trimmed().left(60);
        } else if (line.startsWith(QStringLiteral("#EXT-OMARCHY-PLAYMODE:"), Qt::CaseInsensitive)) {
            const QString mode = line.mid(22).trimmed().toLower();
            if (mode == QStringLiteral("shuffle") || mode == QStringLiteral("loop"))
                sc.playMode = mode;
        } else if (line.startsWith(QStringLiteral("#EXT-OMARCHY-QUERY:"), Qt::CaseInsensitive)) {
            sc.query = line.mid(19).trimmed().left(120);
        } else if (line.startsWith(QStringLiteral("#EXT-OMARCHY-CONNECTOR:"), Qt::CaseInsensitive)) {
            pendingConnector = line.mid(23).trimmed().toLower();
        } else if (line.startsWith(QStringLiteral("#EXT-OMARCHY-CREATOR:"), Qt::CaseInsensitive)) {
            pendingCreator = line.mid(21).trimmed().left(80);
        } else if (line.startsWith(QStringLiteral("#EXT-OMARCHY-SOURCE:"), Qt::CaseInsensitive)) {
            pendingSource = line.mid(20).trimmed();
        } else if (line.startsWith(QStringLiteral("#EXTINF:"), Qt::CaseInsensitive)) {
            const qsizetype comma = line.indexOf(QLatin1Char(','));
            const QString header = comma >= 0 ? line.left(comma) : line;
            pendingTitle = comma >= 0 ? line.mid(comma + 1).trimmed() : QString();
            const QString durPart = header.mid(8).section(QLatin1Char(' '), 0, 0).trimmed();
            bool ok = false;
            const int parsedDur = durPart.toInt(&ok);
            pendingDuration = (ok && parsedDur > 0) ? parsedDur : 0;
            if (sc.folder.isEmpty()) {
                const QRegularExpressionMatch gm = groupRe.match(header);
                if (gm.hasMatch())
                    sc.folder = gm.captured(1).trimmed().left(60);
            }
        } else if (!line.startsWith(QLatin1Char('#'))) {
            if (isSafeExternalUrl(line, allowLocalFiles)) {
                MediaItem m;
                m.connector = pendingConnector.isEmpty() ? QStringLiteral("iptv") : pendingConnector;
                m.title = pendingTitle.isEmpty() ? QUrl(line).fileName() : pendingTitle;
                if (m.title.isEmpty())
                    m.title = QUrl(line).host();
                m.creator = pendingCreator.isEmpty() ? QUrl(line).host() : pendingCreator;
                m.durationSec = pendingDuration;
                m.live = (pendingDuration == 0 && (line.contains(QStringLiteral(".m3u8"), Qt::CaseInsensitive)));
                if (!pendingSource.isEmpty() && isSafeExternalUrl(pendingSource, allowLocalFiles)) {
                    m.sourceUri = pendingSource;
                    m.playableUrl = line;
                } else {
                    m.sourceUri = line;
                    if (m.connector != QStringLiteral("youtube") && m.connector != QStringLiteral("archive")
                        && m.connector != QStringLiteral("nasa") && m.connector != QStringLiteral("peertube")) {
                        m.playableUrl = line;
                    }
                }
                m.id = QStringLiteral("m3u-%1-%2").arg(m.connector).arg(++idx);
                sc.items.append(m);
                conns.insert(m.connector);
            }
            pendingTitle.clear();
            pendingConnector.clear();
            pendingCreator.clear();
            pendingSource.clear();
            pendingDuration = 0;
        }
    }

    if (sc.items.isEmpty()) {
        out.error = QStringLiteral("No valid stream URLs found in M3U8 playlist");
        return out;
    }

    if (sc.title.isEmpty())
        sc.title = QStringLiteral("Imported M3U8 Playlist");
    sc.connectors = conns.values();
    sc.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    out.ok = true;
    out.channel = sc;
    out.domains = extractUniqueDomains(sc);
    return out;
}

void PlaylistCodec::publishGistAsync(const SmartChannel &channel, GistCallback cb) {
    const QString gh = QStandardPaths::findExecutable(QStringLiteral("gh"));
    if (gh.isEmpty()) {
        cb(false, {}, QStringLiteral("GitHub CLI (`gh`) is not installed"));
        return;
    }

    auto tempDir = std::make_shared<QTemporaryDir>();
    if (!tempDir->isValid()) {
        cb(false, {}, QStringLiteral("Could not create temporary directory for Gist upload"));
        return;
    }

    const QString filename = slugifyFilename(channel.title) + QStringLiteral(".omarchytv.json");
    const QString filePath = tempDir->path() + QLatin1Char('/') + filename;
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        cb(false, {}, QStringLiteral("Could not write temporary playlist file"));
        return;
    }
    f.write(toBundleJson(channel));
    f.close();

    auto *proc = new QProcess();
    proc->setProgram(gh);
    proc->setArguments({
        QStringLiteral("gist"),
        QStringLiteral("create"),
        QStringLiteral("--public"),
        QStringLiteral("--desc"),
        QStringLiteral("OmarchyTV Playlist: ") + sanitizeLine(channel.title),
        filePath,
    });

    QObject::connect(proc, &QProcess::finished, proc, [proc, tempDir, cb = std::move(cb)](int code, QProcess::ExitStatus st) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        proc->deleteLater();
        if (st == QProcess::NormalExit && code == 0 && out.startsWith(QStringLiteral("https://"))) {
            cb(true, out.section(QLatin1Char('\n'), 0, 0).trimmed(), {});
        } else {
            cb(false, {}, err.isEmpty() ? QStringLiteral("gh gist create failed (check `gh auth status`)") : err.left(180));
        }
    });
    QObject::connect(proc, &QProcess::errorOccurred, proc, [proc, tempDir, cb](QProcess::ProcessError) {
        if (proc->state() == QProcess::NotRunning) {
            proc->deleteLater();
            cb(false, {}, QStringLiteral("Failed to launch GitHub CLI (`gh`)"));
        }
    });
    proc->start();
}
