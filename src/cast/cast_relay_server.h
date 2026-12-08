#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

class QFile;

// Opt-in, read-only LAN HTTP Cast Relay Server for aimvc.
// Starts ONLY when the user initiates LAN Web Receiver or local-file casting,
// and tears down immediately when casting stops or the app exits.
//
// Security boundaries (never exposes control plane or arbitrary filesystem):
//   - Requires a per-session 24-byte random hex token (?t=<48-hex>), checked in
//     constant time via omarchy::fs::constantTimeEquals.
//   - Strictly read-only (GET / HEAD only).
//   - Serves ONLY three routes:
//       GET /?t=<tok>       — Studio Obsidian clean-feed HTML5 receiver
//       GET /events?t=<tok> — SSE stream of active channel / URL / play state
//       GET /media?t=<tok>  — HTTP Range (206) streamer for the single active local file
class CastRelayServer : public QObject {
    Q_OBJECT

public:
    explicit CastRelayServer(QObject *parent = nullptr);
    ~CastRelayServer() override;

    bool start(quint16 preferredPort = 0);
    void stop();

    bool isRunning() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }
    QString token() const { return m_token; }

    QString receiverUrl(const QString &hostIp) const;
    QString mediaUrl(const QString &hostIp) const;

    // Configure canonical root directories approved for local media relay over /media?t=...
    void setApprovedMediaRoots(const QStringList &roots);
    QStringList approvedMediaRoots() const { return m_approvedMediaRoots; }
    QString activeLocalFilePath() const { return m_localFilePath; }

    // Update the currently broadcast stream metadata & push SSE update to all connected screens.
    void updateMedia(const QString &title, const QString &subtitle, const QString &badge,
                     const QString &streamUrl, bool live, bool playing,
                     const QString &localFilePath = QString());

    int connectedClientCount() const;

    // Network interface detection helpers (prefers active RFC1918 Wi-Fi / Ethernet IPv4).
    static QString detectLanIpv4();
    static QString detectTailscaleIpv4();

signals:
    void runningChanged();
    void clientCountChanged();

private:
    struct ActiveStreamTransfer {
        QFile *file = nullptr;
        qint64 remaining = 0;
    };

    void handleNewConnection();
    void handleSocketReadyRead(QTcpSocket *socket);
    void handleHttpRequest(QTcpSocket *socket, const QByteArray &rawRequest);
    void sendReceiverHtml(QTcpSocket *socket, bool headOnly);
    void sendSseHandshake(QTcpSocket *socket);
    void sendLocalMedia(QTcpSocket *socket, const QHash<QByteArray, QByteArray> &headers, bool headOnly);
    void pumpMediaChunk(QTcpSocket *socket);
    void sendSimpleResponse(QTcpSocket *socket, int statusCode, const QByteArray &reason,
                            const QByteArray &contentType, const QByteArray &body);
    void broadcastSseState();
    QByteArray currentStateJson() const;
    void cleanupSocket(QTcpSocket *socket);

    QTcpServer m_server;
    QString m_token;
    QHash<QTcpSocket *, QByteArray> m_readBuffers;
    QHash<QTcpSocket *, ActiveStreamTransfer> m_transfers;
    QList<QPointer<QTcpSocket>> m_sseClients;
    QTimer m_sseKeepAlive;

    QString m_title;
    QString m_subtitle;
    QString m_badge;
    QString m_streamUrl;
    bool m_live = false;
    bool m_playing = false;
    QString m_localFilePath;
    QStringList m_approvedMediaRoots;
};
