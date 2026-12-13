#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTcpServer>
#include <QUrl>
#include <functional>

class QNetworkReply;
class QTcpSocket;

// Loopback-only HLS live-edge manifest proxy.
//
// Why this exists:
//   FFmpeg's HLS demuxer defaults to `live_start_index = -3` (3 segments behind
//   live) while setting `AVFormatContext::start_time` from the earliest segment
//   in the sliding window. Qt 6.12's FFmpeg PlaybackEngine offsets every decoded
//   frame PTS against `start_time` while starting its playback clock at 0 — so a
//   20-segment (60s) live playlist stalls video/audio rendering for ~51 seconds
//   before frame #1 appears.
//
// Security & reliability invariants:
//   - Binds strictly to 127.0.0.1:<ephemeral> with a 256-bit random path token
//     compared in constant time, rejecting browser `Origin:` headers, non-loopback
//     or port-mismatched `Host:` headers, duplicate `Host:`, `Transfer-Encoding:`,
//     and non-empty bodies on GET/HEAD.
//   - Caps concurrent sockets (32) with 5s idle timers and aborts all active sockets
//     and upstream replies cleanly on stop().
//   - Only fetches upstream URLs explicitly registered via `registerStream()`
//     (or public HTTPS variant playlists discovered inside a registered master
//     manifest). Enforces strict private/loopback/link-local/CGNAT/ULA/shorthand-IP
//     SSRF guards on upstream URLs, redirects (max 3 hops), and rewritten manifest URIs.
//   - Zero media-byte proxying: only rewrites `.m3u8` text manifests; segment URIs
//     resolve directly to validated absolute upstream URLs.
class HlsLiveEdgeProxy : public QObject {
    Q_OBJECT

public:
    static constexpr int kDefaultLiveEdgeSegments = 3;

    explicit HlsLiveEdgeProxy(QObject *parent = nullptr);
    ~HlsLiveEdgeProxy() override;

    bool ensureStarted();
    void stop();
    bool isRunning() const;
    quint16 port() const;

    // Register (or update) a named stream slot and return its loopback proxy URL.
    // `slotId` must match `^[A-Za-z0-9._-]{1,64}$` and not end with `.m3u8`.
    // Loopback upstreams are rejected unless `allowLoopback` is explicitly set (local dev/tests).
    QUrl registerStream(const QString &slotId, const QUrl &upstreamUrl, bool allowLoopback = false);
    void warmStream(const QString &slotId, const QUrl &upstreamUrl);
    void clearSlot(const QString &slotId);

    static bool isValidSlotId(const QString &slotId);
    static bool isPrivateOrLoopbackHost(const QString &host);
    static bool isAllowedUpstreamUrl(const QUrl &url, bool allowLoopback = false);
    static bool isLikelyHlsUrl(const QUrl &url);

    // Pure RFC 8216 manifest rewriter exposed for deterministic unit tests.
    // `allowLoopbackTargets` is true ONLY when rewriting a local dev/test loopback origin.
    static QByteArray rewritePlaylist(const QByteArray &rawManifest, const QUrl &upstreamUrl,
                                      const std::function<QUrl(const QUrl &)> &registerVariant,
                                      int liveEdgeSegments = kDefaultLiveEdgeSegments,
                                      bool allowLoopbackTargets = false);

private:
    void warmManifestHop(const QUrl &targetUrl, const QString &inFlightKey, bool allowLoopback,
                         int redirectsRemaining, bool warmFirstVariant, quint64 generation);
    void putWarmManifest(const QString &key, const QByteArray &manifest, const QUrl &effectiveUrl);
    void sendResponse(QTcpSocket *socket, int statusCode, const QByteArray &reason,
                      const QByteArray &contentType, const QByteArray &body, bool headOnly = false);
    QString registerVariantUrl(const QUrl &variantUrl, bool allowLoopback,
                               const QString &parentSlotId = QString(), int variantIndex = -1,
                               quint64 slotRevision = 0);

    struct UpstreamEntry {
        QUrl url;
        bool allowLoopback = false;
        quint64 revision = 0;        // used by m_slots (slot revision) and m_variants (parent slot revision when resolved)
        QString parentSlotId;        // non-empty for variants discovered from a registered slot
        int variantIndex = -1;       // 0-based order in the parent slot'\''s master playlist
    };

    struct WarmEntry {
        QByteArray manifest;
        QUrl effectiveUrl;
        qint64 cachedAtMs = 0;
    };

    void handleNewConnection();
    void handleHttpRequest(QTcpSocket *socket, const QByteArray &rawRequest);
    void fetchUpstreamManifest(QPointer<QTcpSocket> sockGuard, const QUrl &targetUrl,
                               bool allowLoopback, bool headOnly, int redirectsRemaining,
                               const QString &slotId = QString(), quint64 slotRevision = 0);
    void refreshSlotAndServeVariant(QPointer<QTcpSocket> sockGuard, const QString &slotId,
                                    const QString &requestedVarId, int requestedVariantIndex,
                                    bool headOnly, int redirectsRemaining,
                                    const QUrl &overrideUrl = QUrl(), bool hasOverrideLoopback = false,
                                    bool overrideLoopback = false, quint64 expectedSlotRevision = 0);

    QTcpServer m_server;
    QNetworkAccessManager m_network;
    QByteArray m_token;
    QHash<QString, UpstreamEntry> m_slots;
    QQueue<QString> m_slotOrder;
    QHash<QString, QList<QString>> m_slotVariants;
    QHash<QString, UpstreamEntry> m_variants;
    QHash<QString, QString> m_variantUrlToId;
    QQueue<QString> m_variantOrder;
    QHash<QString, WarmEntry> m_warmCache;
    QQueue<QString> m_warmOrder;
    QSet<QString> m_warmInFlight;
    QSet<QTcpSocket *> m_activeSockets;
    QSet<QNetworkReply *> m_activeReplies;
    int m_nextVariantSeq = 0;
    quint64 m_nextSlotRevision = 0;
    quint64 m_generation = 0;
};
