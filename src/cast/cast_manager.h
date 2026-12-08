#pragma once

#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSslSocket>
#include <QString>
#include <QTimer>
#include <QUdpSocket>
#include <QVariantList>

#include "cast/cast_protocols.h"
#include "cast/cast_relay_server.h"

class Backend;

// Multi-protocol LAN Casting & Second-Screen Controller for aimvc.
// Discovers and casts to:
//   - Google Chromecast / Android TV / Google TV (mDNS + native CastV2 TLS)
//   - DLNA / UPnP Smart TVs & Roku MediaRenderers (SSDP + AVTransport SOAP)
//   - Apple AirPlay receivers (mDNS + AirPlay HTTP /play with automatic AirPlay 2 QR fallback)
//   - Kodi Media Centers (mDNS + JSON-RPC Player.Open)
//   - Secondary HDMI / DisplayPort / USB-C monitors (Hyprland hyprctl monitors)
//   - Any Screen / Browser / Phone / Tablet via opt-in LAN Web Receiver + native QR code
class CastManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool discovering READ discovering NOTIFY discoveryChanged)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(int deviceCount READ deviceCount NOTIFY devicesChanged)
    Q_PROPERTY(bool casting READ casting NOTIFY castStateChanged)
    Q_PROPERTY(QString activeDeviceId READ activeDeviceId NOTIFY castStateChanged)
    Q_PROPERTY(QString activeDeviceName READ activeDeviceName NOTIFY castStateChanged)
    Q_PROPERTY(QString activeProtocol READ activeProtocol NOTIFY castStateChanged)
    Q_PROPERTY(QString activeState READ activeState NOTIFY castStateChanged)
    Q_PROPERTY(bool relayActive READ relayActive NOTIFY relayChanged)
    Q_PROPERTY(QString relayUrl READ relayUrl NOTIFY relayChanged)
    Q_PROPERTY(QString tailscaleUrl READ tailscaleUrl NOTIFY relayChanged)
    Q_PROPERTY(int relayClients READ relayClients NOTIFY relayChanged)
    Q_PROPERTY(int qrSize READ qrSize NOTIFY relayChanged)
    Q_PROPERTY(QVariantList qrModules READ qrModules NOTIFY relayChanged)
    Q_PROPERTY(QString lanIp READ lanIp NOTIFY relayChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY castStateChanged)

public:
    explicit CastManager(Backend *backend, bool enableNetworkDiscovery = true, QObject *parent = nullptr);
    ~CastManager() override;

    bool discovering() const { return m_discovering; }
    QVariantList devices() const;
    int deviceCount() const { return static_cast<int>(m_devices.size()); }
    bool casting() const { return m_casting; }
    QString activeDeviceId() const { return m_activeDeviceId; }
    QString activeDeviceName() const { return m_activeDeviceName; }
    QString activeProtocol() const { return m_activeProtocol; }
    QString activeState() const { return m_activeState; }
    bool relayActive() const { return m_relay.isRunning(); }
    QString relayUrl() const { return m_relayUrl; }
    QString tailscaleUrl() const { return m_tailscaleUrl; }
    int relayClients() const { return m_relay.connectedClientCount(); }
    int qrSize() const { return m_qrSize; }
    QVariantList qrModules() const { return m_qrModules; }
    QString lanIp() const { return m_lanIp; }
    QString statusMessage() const { return m_statusMessage; }

    Q_INVOKABLE void discoverDevices();
    Q_INVOKABLE bool startLanWebCast();
    Q_INVOKABLE bool castToDevice(const QString &deviceId);
    Q_INVOKABLE void castPlay();
    Q_INVOKABLE void castPause();
    Q_INVOKABLE void stopCasting();
    Q_INVOKABLE void copyRelayUrl();

signals:
    void discoveryChanged();
    void devicesChanged();
    void castStateChanged();
    void relayChanged();

private:
    const CastDevice *findDevice(const QString &deviceId) const;
    void upsertDevice(const CastDevice &device);
    void startAvahiProbe(const QString &serviceType);
    void startSsdpProbe();
    void fetchUpnpDescription(const QString &locationUrl, const QHostAddress &senderAddr = {});
    void startHyprlandMonitorProbe();
    void markProbeFinished();

    // Media URL resolution (direct HTTPS/HLS or local file via CastRelayServer).
    void syncRelayApprovedRoots();
    QString resolveCastMediaUrl(bool *outIsLive = nullptr, QString *outTitle = nullptr,
                                QString *outLocalFile = nullptr);
    void syncBackendMediaToActiveCast();

    // Protocol launchers & transport controls.
    bool castViaDlna(const CastDevice &dev, const QString &mediaUrl, const QString &title, bool isLive);
    void sendDlnaSoapAction(const QString &controlUrl, const QString &action, const QByteArray &soapXml,
                            std::function<void(bool ok, int httpStatus)> onDone = {});

    bool castViaChromecast(const CastDevice &dev, const QString &mediaUrl, const QString &title, bool isLive);
    void sendCastV2Json(const QString &destId, const QString &ns, const QJsonObject &payload);
    void handleChromecastReadyRead();
    void handleChromecastMessage(const CastV2Message &msg);
    void sendChromecastLoad();
    void teardownChromecast(bool sendStop = true);

    bool castViaAirPlay(const CastDevice &dev, const QString &mediaUrl, const QString &title);
    bool castViaKodi(const CastDevice &dev, const QString &mediaUrl);
    bool castViaHyprlandMonitor(const CastDevice &dev);

    void updateQrForRelay();
    void setStatus(const QString &msg);

    Backend *m_backend = nullptr;
    bool m_enableNetworkDiscovery = true;
    QNetworkAccessManager m_network;
    CastRelayServer m_relay;

    bool m_discovering = false;
    int m_activeProbes = 0;
    QList<CastDevice> m_devices;
    QSet<QString> m_seenSsdpLocations;
    QPointer<QUdpSocket> m_ssdpSocket;
    QTimer m_ssdpTimeout;

    bool m_casting = false;
    int m_castGen = 0;
    QString m_activeDeviceId;
    QString m_activeDeviceName;
    QString m_activeProtocol;
    QString m_activeState = QStringLiteral("idle");
    QString m_activeControlUrl;
    QString m_activeHost;
    int m_activePort = 0;
    QString m_statusMessage;
    QString m_pendingCastDeviceId;
    QString m_lastPushedUrl;

    QString m_lanIp;
    QString m_relayUrl;
    QString m_tailscaleUrl;
    int m_qrSize = 0;
    QVariantList m_qrModules;

    // Active Google CastV2 TLS session state.
    QPointer<QSslSocket> m_castSocket;
    QByteArray m_castReadBuf;
    QTimer m_castHeartbeat;
    QString m_castTransportId;
    int m_castMediaSessionId = 0;
    int m_castRequestId = 1;
    QString m_castPendingMediaUrl;
    QString m_castPendingTitle;
    bool m_castPendingLive = false;
    bool m_castLoaded = false;
};
