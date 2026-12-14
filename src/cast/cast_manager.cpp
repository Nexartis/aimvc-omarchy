#include "cast/cast_manager.h"

#include "backend.h"
#include "cast/qr_matrix.h"
#include "vault_stream_proxy.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <functional>

namespace {

constexpr const char *kCastDefaultMediaReceiverAppId = "CC1AD845";
constexpr const char *kCastSenderId = "sender-0";
constexpr const char *kCastReceiverId = "receiver-0";

int protocolSortRank(const QString &proto) {
    if (proto == QStringLiteral("chromecast"))
        return 0;
    if (proto == QStringLiteral("dlna"))
        return 1;
    if (proto == QStringLiteral("airplay"))
        return 2;
    if (proto == QStringLiteral("kodi"))
        return 3;
    if (proto == QStringLiteral("monitor"))
        return 4;
    return 5;
}

} // namespace

CastManager::CastManager(Backend *backend, bool enableNetworkDiscovery, QObject *parent)
    : QObject(parent),
      m_backend(backend),
      m_enableNetworkDiscovery(enableNetworkDiscovery) {
    m_lanIp = CastRelayServer::detectLanIpv4();

    connect(&m_relay, &CastRelayServer::runningChanged, this, &CastManager::relayChanged);
    connect(&m_relay, &CastRelayServer::clientCountChanged, this, &CastManager::relayChanged);

    m_ssdpTimeout.setSingleShot(true);
    connect(&m_ssdpTimeout, &QTimer::timeout, this, [this] {
        if (m_ssdpSocket) {
            m_ssdpSocket->close();
            m_ssdpSocket->deleteLater();
            m_ssdpSocket = nullptr;
            markProbeFinished();
        }
    });

    m_castHeartbeat.setInterval(5000);
    connect(&m_castHeartbeat, &QTimer::timeout, this, [this] {
        if (m_castSocket && m_castSocket->state() == QAbstractSocket::ConnectedState) {
            QJsonObject ping;
            ping[QStringLiteral("type")] = QStringLiteral("PING");
            sendCastV2Json(QString::fromLatin1(kCastReceiverId),
                           QStringLiteral("urn:x-cast:com.google.cast.tp.heartbeat"), ping);
        }
    });

    if (m_backend) {
        syncRelayApprovedRoots();
        connect(m_backend, &Backend::streamChanged, this, &CastManager::syncBackendMediaToActiveCast);
        connect(m_backend, &Backend::currentChannelChanged, this, &CastManager::syncBackendMediaToActiveCast);
        connect(m_backend, &Backend::playbackStateChanged, this, &CastManager::syncBackendMediaToActiveCast);
    }
}

CastManager::~CastManager() {
    teardownChromecast(false);
    m_relay.stop();
}

QVariantList CastManager::devices() const {
    QVariantList out;
    out.reserve(m_devices.size());
    for (const CastDevice &d : m_devices)
        out.append(d.toVariantMap());
    return out;
}

const CastDevice *CastManager::findDevice(const QString &deviceId) const {
    for (const CastDevice &d : m_devices) {
        if (d.id == deviceId)
            return &d;
    }
    return nullptr;
}

void CastManager::upsertDevice(const CastDevice &device) {
    if (device.id.isEmpty() || device.name.isEmpty())
        return;

    for (CastDevice &existing : m_devices) {
        if (existing.id == device.id) {
            existing = device;
            emit devicesChanged();
            return;
        }
    }

    m_devices.append(device);
    std::sort(m_devices.begin(), m_devices.end(), [](const CastDevice &a, const CastDevice &b) {
        const int ra = protocolSortRank(a.protocol);
        const int rb = protocolSortRank(b.protocol);
        if (ra != rb)
            return ra < rb;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    emit devicesChanged();
}

void CastManager::discoverDevices() {
    m_lanIp = CastRelayServer::detectLanIpv4();
    emit relayChanged();

    if (!m_enableNetworkDiscovery) {
        m_discovering = false;
        emit discoveryChanged();
        return;
    }

    if (m_discovering)
        return;

    m_devices.clear();
    m_seenSsdpLocations.clear();
    emit devicesChanged();

    m_discovering = true;
    m_activeProbes = 0;
    emit discoveryChanged();

    const bool hasAvahi = !QStandardPaths::findExecutable(QStringLiteral("avahi-browse")).isEmpty();
    if (hasAvahi) {
        startAvahiProbe(QStringLiteral("_googlecast._tcp"));
        startAvahiProbe(QStringLiteral("_airplay._tcp"));
        startAvahiProbe(QStringLiteral("_xbmc-jsonrpc._tcp"));
    }

    startSsdpProbe();

    if (!QStandardPaths::findExecutable(QStringLiteral("hyprctl")).isEmpty())
        startHyprlandMonitorProbe();

    if (m_activeProbes == 0) {
        m_discovering = false;
        emit discoveryChanged();
    }
}

void CastManager::startAvahiProbe(const QString &serviceType) {
    auto *proc = new QProcess(this);
    ++m_activeProbes;

    auto *killTimer = new QTimer(proc);
    killTimer->setSingleShot(true);
    connect(killTimer, &QTimer::timeout, proc, [proc] {
        if (proc->state() != QProcess::NotRunning)
            proc->terminate();
    });
    killTimer->start(3500);

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int, QProcess::ExitStatus) {
                const QByteArray out = proc->readAllStandardOutput();
                const auto parsed = CastProtocols::parseAvahiBrowseOutput(out);
                for (const CastDevice &d : parsed)
                    upsertDevice(d);
                proc->deleteLater();
                markProbeFinished();
            });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            proc->deleteLater();
            markProbeFinished();
        }
    });

    proc->start(QStringLiteral("avahi-browse"),
                {QStringLiteral("-r"), QStringLiteral("-t"), QStringLiteral("-p"), QStringLiteral("-k"), serviceType});
}

void CastManager::startSsdpProbe() {
    if (m_ssdpSocket) {
        m_ssdpSocket->close();
        m_ssdpSocket->deleteLater();
        m_ssdpSocket = nullptr;
    }

    auto *sock = new QUdpSocket(this);
    if (!sock->bind(QHostAddress::AnyIPv4, 0, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        sock->deleteLater();
        return;
    }

    m_ssdpSocket = sock;
    ++m_activeProbes;

    connect(sock, &QUdpSocket::readyRead, this, [this, sock] {
        while (sock->hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(static_cast<int>(sock->pendingDatagramSize()));
            QHostAddress senderAddr;
            sock->readDatagram(datagram.data(), datagram.size(), &senderAddr);

            QString location;
            QString usn;
            QString server;
            if (CastProtocols::parseSsdpResponse(datagram, &location, &usn, &server)) {
                if (!m_seenSsdpLocations.contains(location)) {
                    m_seenSsdpLocations.insert(location);
                    fetchUpnpDescription(location, senderAddr);
                }
            }
        }
    });

    const QHostAddress ssdpGroup(QStringLiteral("239.255.255.250"));
    const QByteArray queryMediaRenderer =
        CastProtocols::buildSsdpSearchDatagram(QStringLiteral("urn:schemas-upnp-org:device:MediaRenderer:1"));
    const QByteArray queryAvTransport =
        CastProtocols::buildSsdpSearchDatagram(QStringLiteral("urn:schemas-upnp-org:service:AVTransport:1"));
    sock->writeDatagram(queryMediaRenderer, ssdpGroup, 1900);
    sock->writeDatagram(queryAvTransport, ssdpGroup, 1900);

    m_ssdpTimeout.start(2200);
}

void CastManager::fetchUpnpDescription(const QString &locationUrl, const QHostAddress &senderAddr) {
    const QUrl url(locationUrl);
    const QString scheme = url.scheme().toLower();
    if (!url.isValid() || (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")))
        return;

    // Anti-SSRF: require UPnP description host to be a private RFC1918 LAN IPv4 matching senderAddr.
    QHostAddress hostIp;
    if (!hostIp.setAddress(url.host()) || hostIp.protocol() != QAbstractSocket::IPv4Protocol
        || hostIp.isLoopback() || hostIp.isLinkLocal())
        return;
    const quint32 ip = hostIp.toIPv4Address();
    const bool isRfc1918 = ((ip & 0xFF000000u) == 0x0A000000u)
                           || ((ip & 0xFFF00000u) == 0xAC100000u)
                           || ((ip & 0xFFFF0000u) == 0xC0A80000u);
    if (!isRfc1918)
        return;
    if (!senderAddr.isNull()) {
        const QHostAddress senderV4(senderAddr.toIPv4Address());
        if (senderV4 != hostIp)
            return;
    }

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(2500);
    QNetworkReply *reply = m_network.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError)
            return;
        CastDevice dev;
        if (CastProtocols::parseUpnpDeviceDescription(reply->read(256 * 1024), url, &dev))
            upsertDevice(dev);
    });
}

void CastManager::startHyprlandMonitorProbe() {
    auto *proc = new QProcess(this);
    ++m_activeProbes;

    auto *killTimer = new QTimer(proc);
    killTimer->setSingleShot(true);
    connect(killTimer, &QTimer::timeout, proc, [proc] {
        if (proc->state() != QProcess::NotRunning)
            proc->terminate();
    });
    killTimer->start(2000);

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int exitCode, QProcess::ExitStatus) {
                if (exitCode == 0) {
                    const auto monitors = CastProtocols::parseHyprlandMonitorsJson(proc->readAllStandardOutput());
                    for (const CastDevice &d : monitors)
                        upsertDevice(d);
                }
                proc->deleteLater();
                markProbeFinished();
            });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            proc->deleteLater();
            markProbeFinished();
        }
    });

    proc->start(QStringLiteral("hyprctl"), {QStringLiteral("monitors"), QStringLiteral("-j")});
}

void CastManager::markProbeFinished() {
    m_activeProbes = std::max(0, m_activeProbes - 1);
    if (m_activeProbes == 0 && m_discovering) {
        m_discovering = false;
        emit discoveryChanged();
    }
}

void CastManager::syncRelayApprovedRoots() {
    QStringList roots;
    if (m_backend) {
        if (auto *connectors = m_backend->connectors()) {
            if (connectors->localMediaEnabled() && !connectors->localMediaDir().trimmed().isEmpty())
                roots.append(connectors->localMediaDir().trimmed());
        }
        if (!m_backend->prerollDirectory().trimmed().isEmpty())
            roots.append(m_backend->prerollDirectory().trimmed());
    }
    m_relay.setApprovedMediaRoots(roots);
}

QString CastManager::resolveCastMediaUrl(bool *outIsLive, QString *outTitle, QString *outLocalFile) {
    if (outIsLive)
        *outIsLive = false;
    if (outTitle)
        *outTitle = QStringLiteral("Omarchy Rocks");
    if (outLocalFile)
        *outLocalFile = QString();

    if (!m_backend)
        return {};

    const QUrl active = m_backend->activeStreamUrl();
    if (!active.isValid() || active.isEmpty())
        return {};

    // Fail-closed: private encrypted vault streams MUST NEVER be exposed or cast over LAN
    // (check BEFORE populating outTitle / outIsLive so no private metadata escapes).
    if (m_backend->currentIsPrivateVaultStream() || VaultStreamProxy::isVaultProxyUrl(active))
        return {};

    if (outIsLive)
        *outIsLive = m_backend->currentLive();
    if (outTitle && !m_backend->currentTitle().isEmpty())
        *outTitle = m_backend->currentTitle();

    if (active.isLocalFile()) {
        const QString localPath = active.toLocalFile();
        if (outLocalFile)
            *outLocalFile = localPath;
        if (!m_relay.isRunning() && !m_relay.start())
            return {};
        m_lanIp = CastRelayServer::detectLanIpv4();
        const QString host = !m_lanIp.isEmpty() ? m_lanIp : QStringLiteral("127.0.0.1");
        syncRelayApprovedRoots();
        m_relay.updateMedia(m_backend->currentTitle(), m_backend->currentSubtitle(), m_backend->currentBadge(),
                            QString(), false, m_backend->playing(), localPath);
        updateQrForRelay();
        return m_relay.mediaUrl(host);
    }

    return active.toString();
}

void CastManager::updateQrForRelay() {
    m_lanIp = CastRelayServer::detectLanIpv4();
    const QString host = !m_lanIp.isEmpty() ? m_lanIp : QStringLiteral("127.0.0.1");
    if (m_relay.isRunning()) {
        m_relayUrl = m_relay.receiverUrl(host);
        const QString tsIp = CastRelayServer::detectTailscaleIpv4();
        m_tailscaleUrl = tsIp.isEmpty() ? QString() : m_relay.receiverUrl(tsIp);
        const QrMatrix qr = QrMatrix::encode(m_relayUrl);
        if (qr.isValid()) {
            m_qrSize = qr.size;
            m_qrModules = qr.toVariantList();
        } else {
            m_qrSize = 0;
            m_qrModules.clear();
        }
    } else {
        m_relayUrl.clear();
        m_tailscaleUrl.clear();
        m_qrSize = 0;
        m_qrModules.clear();
    }
    emit relayChanged();
}

void CastManager::setStatus(const QString &msg) {
    if (m_statusMessage == msg)
        return;
    m_statusMessage = msg;
    emit castStateChanged();
}

bool CastManager::startLanWebCast() {
    if (m_backend && m_backend->currentIsPrivateVaultStream()) {
        stopCasting();
        setStatus(tr("Private encrypted vault streams cannot be cast over LAN."));
        m_backend->showToast(m_statusMessage, QStringLiteral("warning"));
        return false;
    }

    ++m_castGen;
    teardownChromecast(false);

    if (!m_relay.isRunning() && !m_relay.start()) {
        setStatus(tr("Unable to open LAN Web Receiver port."));
        if (m_backend)
            m_backend->showToast(m_statusMessage, QStringLiteral("error"));
        return false;
    }

    // If nothing is tuned yet, auto-tune AIMVC Live so the receiver gets video immediately.
    if (m_backend && m_backend->activeStreamUrl().isEmpty() && m_backend->musicVideoChannelEnabled()) {
        m_backend->tuneChannelById(QStringLiteral("mvc-live"), true);
    }

    bool isLive = false;
    QString title;
    QString localFile;
    const QString mediaUrl = resolveCastMediaUrl(&isLive, &title, &localFile);
    syncRelayApprovedRoots();
    m_relay.updateMedia(title, m_backend ? m_backend->currentSubtitle() : QString(),
                        m_backend ? m_backend->currentBadge() : QStringLiteral("OMARCHY ROCKS"),
                        localFile.isEmpty() ? mediaUrl : QString(), isLive,
                        m_backend ? (m_backend->playing() || m_backend->playbackRequested()) : true, localFile);

    updateQrForRelay();

    m_casting = true;
    m_activeDeviceId = QStringLiteral("lan_web");
    m_activeDeviceName = tr("LAN Web Receiver");
    m_activeProtocol = QStringLiteral("web");
    m_activeState = QStringLiteral("playing");
    m_activeControlUrl.clear();
    m_activeHost.clear();
    m_activePort = 0;
    m_pendingCastDeviceId.clear();
    m_statusMessage = tr("Scan the QR code or open %1 on any phone, tablet, Mac, or TV browser.").arg(m_relayUrl);

    emit castStateChanged();
    if (m_backend)
        m_backend->showToast(tr("LAN Web Receiver live on %1").arg(m_relayUrl), QStringLiteral("success"));
    return true;
}

bool CastManager::castToDevice(const QString &deviceId) {
    if (deviceId == QStringLiteral("lan_web") || deviceId == QStringLiteral("web"))
        return startLanWebCast();

    const CastDevice *devPtr = findDevice(deviceId);
    if (!devPtr) {
        setStatus(tr("Cast target no longer available. Scan again."));
        return false;
    }
    const CastDevice dev = *devPtr;

    if (dev.protocol == QStringLiteral("monitor"))
        return castViaHyprlandMonitor(dev);

    if (m_backend && m_backend->currentIsPrivateVaultStream()) {
        stopCasting();
        setStatus(tr("Private encrypted vault streams cannot be cast over LAN."));
        m_backend->showToast(m_statusMessage, QStringLiteral("warning"));
        return false;
    }

    // If no stream is playing yet, tune AIMVC Live and automatically finish casting once streamChanged fires.
    if (m_backend && m_backend->activeStreamUrl().isEmpty()) {
        if (m_backend->musicVideoChannelEnabled()) {
            m_pendingCastDeviceId = dev.id;
            m_casting = true;
            m_activeDeviceId = dev.id;
            m_activeDeviceName = dev.name;
            m_activeProtocol = dev.protocol;
            m_activeState = QStringLiteral("connecting");
            m_statusMessage = tr("Tuning AI Music Video Channel for %1...").arg(dev.name);
            emit castStateChanged();
            m_backend->tuneChannelById(QStringLiteral("mvc-live"), true);
            return true;
        }
        setStatus(tr("Tune a channel first, then click Cast."));
        if (m_backend)
            m_backend->showToast(m_statusMessage, QStringLiteral("info"));
        return false;
    }

    bool isLive = false;
    QString title;
    QString localFile;
    const QString mediaUrl = resolveCastMediaUrl(&isLive, &title, &localFile);
    if (mediaUrl.isEmpty()) {
        setStatus(tr("No active stream URL available to cast."));
        return false;
    }

    m_pendingCastDeviceId.clear();
    m_lastPushedUrl = mediaUrl;

    if (dev.protocol == QStringLiteral("dlna"))
        return castViaDlna(dev, mediaUrl, title, isLive);
    if (dev.protocol == QStringLiteral("chromecast"))
        return castViaChromecast(dev, mediaUrl, title, isLive);
    if (dev.protocol == QStringLiteral("airplay"))
        return castViaAirPlay(dev, mediaUrl, title);
    if (dev.protocol == QStringLiteral("kodi"))
        return castViaKodi(dev, mediaUrl);

    return startLanWebCast();
}

void CastManager::syncBackendMediaToActiveCast() {
    if (!m_backend)
        return;

    const QUrl active = m_backend->activeStreamUrl();

    // Complete a deferred cast that was waiting for AIMVC Live session bootstrap.
    if (!m_pendingCastDeviceId.isEmpty() && active.isValid() && !active.isEmpty()) {
        const QString target = m_pendingCastDeviceId;
        m_pendingCastDeviceId.clear();
        castToDevice(target);
        return;
    }

    // Fail-closed: never allow LAN Web Receiver to remain open or receive metadata
    // when a private encrypted vault stream is active (even during local monitor casting).
    if (m_backend->currentIsPrivateVaultStream()) {
        if (m_relay.isRunning()) {
            m_relay.stop();
            updateQrForRelay();
        }
        if (m_casting && m_activeProtocol != QStringLiteral("monitor")) {
            stopCasting();
            setStatus(tr("LAN casting stopped: private encrypted vault streams stay local."));
            m_backend->showToast(m_statusMessage, QStringLiteral("warning"));
        }
        return;
    }

    if (!m_casting)
        return;

    bool isLive = false;
    QString title;
    QString localFile;
    const QString mediaUrl = resolveCastMediaUrl(&isLive, &title, &localFile);

    // Always keep LAN Web Receiver SSE clients in sync.
    if (m_relay.isRunning()) {
        syncRelayApprovedRoots();
        m_relay.updateMedia(title, m_backend->currentSubtitle(), m_backend->currentBadge(),
                            localFile.isEmpty() ? mediaUrl : QString(), isLive,
                            m_backend->playing() || m_backend->playbackRequested(), localFile);
    }

    // If the user surfed to a new channel while casting to Chromecast / DLNA / Kodi, push the new stream!
    if (!mediaUrl.isEmpty() && mediaUrl != m_lastPushedUrl && m_activeProtocol != QStringLiteral("web")
        && m_activeProtocol != QStringLiteral("monitor")) {
        m_lastPushedUrl = mediaUrl;
        if (m_activeProtocol == QStringLiteral("dlna") && !m_activeControlUrl.isEmpty()) {
            const CastDevice *dev = findDevice(m_activeDeviceId);
            if (dev)
                castViaDlna(*dev, mediaUrl, title, isLive);
        } else if (m_activeProtocol == QStringLiteral("chromecast")) {
            m_castPendingMediaUrl = mediaUrl;
            m_castPendingTitle = title;
            m_castPendingLive = isLive;
            m_castLoaded = false;
            if (!m_castTransportId.isEmpty())
                sendChromecastLoad();
        } else if (m_activeProtocol == QStringLiteral("kodi")) {
            const CastDevice *dev = findDevice(m_activeDeviceId);
            if (dev)
                castViaKodi(*dev, mediaUrl);
        }
    }
}

bool CastManager::castViaDlna(const CastDevice &dev, const QString &mediaUrl, const QString &title, bool isLive) {
    teardownChromecast(false);

    if (dev.controlUrl.isEmpty()) {
        setStatus(tr("%1 has no AVTransport control endpoint.").arg(dev.name));
        return false;
    }

    const int gen = ++m_castGen;
    m_casting = true;
    m_activeDeviceId = dev.id;
    m_activeDeviceName = dev.name;
    m_activeProtocol = QStringLiteral("dlna");
    m_activeState = QStringLiteral("connecting");
    m_activeControlUrl = dev.controlUrl;
    m_activeHost = dev.host;
    m_activePort = dev.port;
    m_statusMessage = tr("Sending stream to %1 (DLNA)...").arg(dev.name);
    emit castStateChanged();

    const QByteArray setUriSoap = CastProtocols::buildDlnaSetUriSoap(mediaUrl, title, isLive);
    sendDlnaSoapAction(dev.controlUrl, QStringLiteral("SetAVTransportURI"), setUriSoap,
                       [this, dev, gen](bool ok, int httpStatus) {
                           if (gen != m_castGen)
                               return;
                           if (!ok) {
                               m_activeState = QStringLiteral("idle");
                               m_casting = false;
                               setStatus(tr("%1 declined DLNA stream (HTTP %2). Try LAN Web Receiver QR instead.")
                                             .arg(dev.name)
                                             .arg(httpStatus));
                               if (m_backend)
                                   m_backend->showToast(m_statusMessage, QStringLiteral("error"));
                               return;
                           }
                           sendDlnaSoapAction(dev.controlUrl, QStringLiteral("Play"), CastProtocols::buildDlnaPlaySoap(),
                                              [this, dev, gen](bool playOk, int) {
                                                  if (gen != m_castGen)
                                                      return;
                                                  m_activeState = playOk ? QStringLiteral("playing") : QStringLiteral("idle");
                                                  m_casting = playOk;
                                                  setStatus(playOk ? tr("Casting to %1 via DLNA").arg(dev.name)
                                                                   : tr("Failed to start playback on %1").arg(dev.name));
                                                  if (playOk && m_backend)
                                                      m_backend->showToast(tr("Casting to %1").arg(dev.name),
                                                                           QStringLiteral("success"));
                                              });
                       });
    return true;
}

void CastManager::sendDlnaSoapAction(const QString &controlUrl, const QString &action, const QByteArray &soapXml,
                                     std::function<void(bool ok, int httpStatus)> onDone) {
    QNetworkRequest req{QUrl(controlUrl)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(5000);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/xml; charset=\"utf-8\""));
    req.setRawHeader("SOAPACTION", QStringLiteral("\"urn:schemas-upnp-org:service:AVTransport:1#%1\"").arg(action).toUtf8());

    QNetworkReply *reply = m_network.post(req, soapXml);
    connect(reply, &QNetworkReply::finished, this, [reply, onDone = std::move(onDone)] {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = (reply->error() == QNetworkReply::NoError) && (code >= 200 && code < 300);
        reply->deleteLater();
        if (onDone)
            onDone(ok, code);
    });
}

bool CastManager::castViaChromecast(const CastDevice &dev, const QString &mediaUrl, const QString &title, bool isLive) {
    ++m_castGen;
    teardownChromecast(false);

    m_casting = true;
    m_activeDeviceId = dev.id;
    m_activeDeviceName = dev.name;
    m_activeProtocol = QStringLiteral("chromecast");
    m_activeState = QStringLiteral("connecting");
    m_activeHost = dev.host;
    m_activePort = dev.port > 0 ? dev.port : 8009;
    m_activeControlUrl.clear();
    m_castPendingMediaUrl = mediaUrl;
    m_castPendingTitle = title;
    m_castPendingLive = isLive;
    m_castTransportId.clear();
    m_castMediaSessionId = 0;
    m_castLoaded = false;
    m_castReadBuf.clear();
    m_statusMessage = tr("Connecting to %1 (Chromecast)...").arg(dev.name);
    emit castStateChanged();

    auto *sock = new QSslSocket(this);
    m_castSocket = sock;
    // Chromecast devices present self-signed device certificates over local LAN TLS.
    sock->setPeerVerifyMode(QSslSocket::VerifyNone);

    connect(sock, &QSslSocket::encrypted, this, [this] {
        QJsonObject conn;
        conn[QStringLiteral("type")] = QStringLiteral("CONNECT");
        sendCastV2Json(QString::fromLatin1(kCastReceiverId),
                       QStringLiteral("urn:x-cast:com.google.cast.tp.connection"), conn);

        QJsonObject launch;
        launch[QStringLiteral("type")] = QStringLiteral("LAUNCH");
        launch[QStringLiteral("appId")] = QString::fromLatin1(kCastDefaultMediaReceiverAppId);
        launch[QStringLiteral("requestId")] = m_castRequestId++;
        sendCastV2Json(QString::fromLatin1(kCastReceiverId),
                       QStringLiteral("urn:x-cast:com.google.cast.receiver"), launch);

        m_castHeartbeat.start();
    });

    connect(sock, &QSslSocket::readyRead, this, &CastManager::handleChromecastReadyRead);
    connect(sock, &QSslSocket::errorOccurred, this, [this, dev](QAbstractSocket::SocketError) {
        if (m_activeProtocol == QStringLiteral("chromecast") && m_activeDeviceId == dev.id) {
            const QString err = m_castSocket ? m_castSocket->errorString() : tr("Connection error");
            teardownChromecast(false);
            m_casting = false;
            m_activeState = QStringLiteral("idle");
            setStatus(tr("Chromecast %1 error: %2").arg(dev.name, err));
            if (m_backend)
                m_backend->showToast(m_statusMessage, QStringLiteral("error"));
        }
    });

    sock->connectToHostEncrypted(m_activeHost, static_cast<quint16>(m_activePort));
    return true;
}

void CastManager::sendCastV2Json(const QString &destId, const QString &ns, const QJsonObject &payload) {
    if (!m_castSocket || m_castSocket->state() != QAbstractSocket::ConnectedState)
        return;
    CastV2Message msg;
    msg.sourceId = QString::fromLatin1(kCastSenderId);
    msg.destinationId = destId;
    msg.ns = ns;
    msg.payloadUtf8 = QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact));
    m_castSocket->write(CastProtocols::encodeCastV2Frame(msg));
    m_castSocket->flush();
}

void CastManager::handleChromecastReadyRead() {
    if (!m_castSocket)
        return;
    m_castReadBuf.append(m_castSocket->readAll());

    while (m_castReadBuf.size() >= 4) {
        const auto *b = reinterpret_cast<const unsigned char *>(m_castReadBuf.constData());
        const quint32 frameLen = (quint32(b[0]) << 24) | (quint32(b[1]) << 16) | (quint32(b[2]) << 8) | quint32(b[3]);
        if (frameLen > 4 * 1024 * 1024) {
            teardownChromecast(false);
            return;
        }
        if (m_castReadBuf.size() < static_cast<qsizetype>(4 + frameLen))
            return;

        const QByteArray payload = m_castReadBuf.mid(4, static_cast<qsizetype>(frameLen));
        m_castReadBuf.remove(0, static_cast<qsizetype>(4 + frameLen));

        CastV2Message msg;
        if (CastProtocols::decodeCastV2Message(payload, &msg))
            handleChromecastMessage(msg);
    }
}

void CastManager::handleChromecastMessage(const CastV2Message &msg) {
    const QJsonDocument doc = QJsonDocument::fromJson(msg.payloadUtf8.toUtf8());
    if (!doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();

    if (msg.ns == QStringLiteral("urn:x-cast:com.google.cast.tp.heartbeat") && type == QStringLiteral("PING")) {
        QJsonObject pong;
        pong[QStringLiteral("type")] = QStringLiteral("PONG");
        sendCastV2Json(msg.sourceId, msg.ns, pong);
        return;
    }

    if (msg.ns == QStringLiteral("urn:x-cast:com.google.cast.receiver")
        && type == QStringLiteral("RECEIVER_STATUS")) {
        const QJsonArray apps = obj.value(QStringLiteral("status")).toObject().value(QStringLiteral("applications")).toArray();
        for (const QJsonValue &av : apps) {
            const QJsonObject appObj = av.toObject();
            const QString transportId = appObj.value(QStringLiteral("transportId")).toString();
            if (!transportId.isEmpty() && !m_castLoaded) {
                m_castTransportId = transportId;
                QJsonObject conn;
                conn[QStringLiteral("type")] = QStringLiteral("CONNECT");
                sendCastV2Json(m_castTransportId, QStringLiteral("urn:x-cast:com.google.cast.tp.connection"), conn);
                sendChromecastLoad();
                break;
            }
        }
        return;
    }

    if (msg.ns == QStringLiteral("urn:x-cast:com.google.cast.media") && type == QStringLiteral("MEDIA_STATUS")) {
        const QJsonArray statuses = obj.value(QStringLiteral("status")).toArray();
        if (!statuses.isEmpty()) {
            const QJsonObject st = statuses.first().toObject();
            m_castMediaSessionId = st.value(QStringLiteral("mediaSessionId")).toInt(m_castMediaSessionId);
            const QString state = st.value(QStringLiteral("playerState")).toString();
            if (state == QStringLiteral("PLAYING") || state == QStringLiteral("BUFFERING")) {
                m_activeState = QStringLiteral("playing");
                setStatus(tr("Casting to %1 via Chromecast").arg(m_activeDeviceName));
            } else if (state == QStringLiteral("PAUSED")) {
                m_activeState = QStringLiteral("paused");
                emit castStateChanged();
            }
        }
    }
}

void CastManager::sendChromecastLoad() {
    if (m_castTransportId.isEmpty() || m_castPendingMediaUrl.isEmpty())
        return;

    m_castLoaded = true;
    QJsonObject metadata;
    metadata[QStringLiteral("metadataType")] = 0;
    metadata[QStringLiteral("title")] = m_castPendingTitle;

    QJsonObject media;
    media[QStringLiteral("contentId")] = m_castPendingMediaUrl;
    media[QStringLiteral("contentType")] = CastProtocols::mimeTypeForMediaUrl(m_castPendingMediaUrl, m_castPendingLive);
    media[QStringLiteral("streamType")] = m_castPendingLive ? QStringLiteral("LIVE") : QStringLiteral("BUFFERED");
    media[QStringLiteral("metadata")] = metadata;

    QJsonObject load;
    load[QStringLiteral("type")] = QStringLiteral("LOAD");
    load[QStringLiteral("requestId")] = m_castRequestId++;
    load[QStringLiteral("autoplay")] = true;
    load[QStringLiteral("media")] = media;

    sendCastV2Json(m_castTransportId, QStringLiteral("urn:x-cast:com.google.cast.media"), load);
    m_activeState = QStringLiteral("playing");
    setStatus(tr("Casting to %1 via Chromecast").arg(m_activeDeviceName));
    if (m_backend)
        m_backend->showToast(tr("Casting to %1").arg(m_activeDeviceName), QStringLiteral("success"));
}

void CastManager::teardownChromecast(bool sendStop) {
    m_castHeartbeat.stop();
    if (m_castSocket) {
        if (sendStop && m_castSocket->state() == QAbstractSocket::ConnectedState) {
            if (!m_castTransportId.isEmpty() && m_castMediaSessionId > 0) {
                QJsonObject stop;
                stop[QStringLiteral("type")] = QStringLiteral("STOP");
                stop[QStringLiteral("mediaSessionId")] = m_castMediaSessionId;
                stop[QStringLiteral("requestId")] = m_castRequestId++;
                sendCastV2Json(m_castTransportId, QStringLiteral("urn:x-cast:com.google.cast.media"), stop);
            }
            QJsonObject close;
            close[QStringLiteral("type")] = QStringLiteral("CLOSE");
            sendCastV2Json(QString::fromLatin1(kCastReceiverId),
                           QStringLiteral("urn:x-cast:com.google.cast.tp.connection"), close);
        }
        m_castSocket->disconnect(this);
        m_castSocket->disconnectFromHost();
        m_castSocket->deleteLater();
        m_castSocket = nullptr;
    }
    m_castReadBuf.clear();
    m_castTransportId.clear();
    m_castMediaSessionId = 0;
    m_castLoaded = false;
}

bool CastManager::castViaAirPlay(const CastDevice &dev, const QString &mediaUrl, const QString &title) {
    Q_UNUSED(title);
    teardownChromecast(false);

    // Modern macOS / tvOS AirPlay 2 receivers advertise HAP pairing (`pk`/`pi`) and reject
    // unauthenticated AirPlay 1 /play requests. Start the instant Safari-native LAN Web Receiver
    // immediately so the user never hits a dead end.
    if (dev.requiresAirPlay2Pairing) {
        const bool ok = startLanWebCast();
        if (ok) {
            setStatus(tr("%1 requires AirPlay 2 pairing — LAN Receiver ready! Open %2 in Safari on %1.")
                          .arg(dev.name, m_relayUrl));
            if (m_backend)
                m_backend->showToast(tr("AirPlay 2 detected on %1 — QR & Safari link ready").arg(dev.name),
                                     QStringLiteral("info"));
        }
        return ok;
    }

    const int gen = ++m_castGen;
    m_casting = true;
    m_activeDeviceId = dev.id;
    m_activeDeviceName = dev.name;
    m_activeProtocol = QStringLiteral("airplay");
    m_activeState = QStringLiteral("connecting");
    m_activeHost = dev.host;
    m_activePort = dev.port > 0 ? dev.port : 7000;
    m_statusMessage = tr("Sending stream to %1 (AirPlay)...").arg(dev.name);
    emit castStateChanged();

    const QUrl playUrl(QStringLiteral("http://%1:%2/play").arg(m_activeHost).arg(m_activePort));
    QNetworkRequest req(playUrl);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(4500);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/parameters"));
    req.setRawHeader("User-Agent", "MediaControl/1.0");
    QString safeMediaUrl = mediaUrl;
    safeMediaUrl.remove(QLatin1Char('\r'));
    safeMediaUrl.remove(QLatin1Char('\n'));
    const QByteArray body =
        QStringLiteral("Content-Location: %1\nStart-Position: 0.0\n").arg(safeMediaUrl).toUtf8();

    QNetworkReply *reply = m_network.post(req, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, dev, gen] {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = (reply->error() == QNetworkReply::NoError) && (code >= 200 && code < 300);
        reply->deleteLater();
        if (gen != m_castGen)
            return;
        if (ok) {
            m_activeState = QStringLiteral("playing");
            setStatus(tr("Casting to %1 via AirPlay").arg(dev.name));
            if (m_backend)
                m_backend->showToast(tr("Casting to %1").arg(dev.name), QStringLiteral("success"));
            return;
        }
        // Fallback to Safari-native LAN Web Receiver if AirPlay 2 rejects unauthenticated /play.
        if (startLanWebCast()) {
            setStatus(tr("%1 requires AirPlay 2 pairing (HTTP %2) — open %3 in Safari instead.")
                          .arg(dev.name)
                          .arg(code)
                          .arg(m_relayUrl));
        }
    });
    return true;
}

bool CastManager::castViaKodi(const CastDevice &dev, const QString &mediaUrl) {
    teardownChromecast(false);

    const int gen = ++m_castGen;
    m_casting = true;
    m_activeDeviceId = dev.id;
    m_activeDeviceName = dev.name;
    m_activeProtocol = QStringLiteral("kodi");
    m_activeState = QStringLiteral("connecting");
    m_activeHost = dev.host;
    m_activePort = dev.port > 0 ? dev.port : 8080;
    m_statusMessage = tr("Sending stream to %1 (Kodi)...").arg(dev.name);
    emit castStateChanged();

    QJsonObject item;
    item[QStringLiteral("file")] = mediaUrl;
    QJsonObject params;
    params[QStringLiteral("item")] = item;
    QJsonObject rpc;
    rpc[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    rpc[QStringLiteral("id")] = 1;
    rpc[QStringLiteral("method")] = QStringLiteral("Player.Open");
    rpc[QStringLiteral("params")] = params;

    QNetworkRequest req(QUrl(QStringLiteral("http://%1:%2/jsonrpc").arg(m_activeHost).arg(m_activePort)));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(4500);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

    QNetworkReply *reply = m_network.post(req, QJsonDocument(rpc).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, dev, gen] {
        const bool ok = (reply->error() == QNetworkReply::NoError);
        reply->deleteLater();
        if (gen != m_castGen)
            return;
        if (ok) {
            m_activeState = QStringLiteral("playing");
            setStatus(tr("Casting to %1 via Kodi").arg(dev.name));
            if (m_backend)
                m_backend->showToast(tr("Casting to %1").arg(dev.name), QStringLiteral("success"));
        } else {
            m_casting = false;
            m_activeState = QStringLiteral("idle");
            setStatus(tr("Could not reach Kodi on %1").arg(dev.name));
        }
    });
    return true;
}

bool CastManager::castViaHyprlandMonitor(const CastDevice &dev) {
    ++m_castGen;
    teardownChromecast(false);
    if (dev.host.isEmpty())
        return false;

    const QString hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
    if (hyprctl.isEmpty()) {
        setStatus(tr("Hyprland is not active on this session."));
        return false;
    }

    QProcess::startDetached(hyprctl, {QStringLiteral("dispatch"), QStringLiteral("movewindow"),
                                      QStringLiteral("mon:") + dev.host});
    QProcess::startDetached(hyprctl, {QStringLiteral("dispatch"), QStringLiteral("fullscreen"), QStringLiteral("0")});

    m_casting = true;
    m_activeDeviceId = dev.id;
    m_activeDeviceName = dev.name;
    m_activeProtocol = QStringLiteral("monitor");
    m_activeState = QStringLiteral("playing");
    m_statusMessage = tr("Moved fullscreen output to %1").arg(dev.name);
    emit castStateChanged();
    if (m_backend)
        m_backend->showToast(m_statusMessage, QStringLiteral("success"));
    return true;
}

void CastManager::castPlay() {
    // Fail-closed: never allow LAN Web Receiver to remain open or receive metadata
    // when a private encrypted vault stream is active (even during local monitor casting).
    if (m_backend->currentIsPrivateVaultStream()) {
        if (m_relay.isRunning()) {
            m_relay.stop();
            updateQrForRelay();
        }
        if (m_casting && m_activeProtocol != QStringLiteral("monitor")) {
            stopCasting();
            setStatus(tr("LAN casting stopped: private encrypted vault streams stay local."));
            m_backend->showToast(m_statusMessage, QStringLiteral("warning"));
        }
        return;
    }

    if (!m_casting)
        return;

    if (m_activeProtocol == QStringLiteral("dlna") && !m_activeControlUrl.isEmpty()) {
        sendDlnaSoapAction(m_activeControlUrl, QStringLiteral("Play"), CastProtocols::buildDlnaPlaySoap());
    } else if (m_activeProtocol == QStringLiteral("chromecast") && !m_castTransportId.isEmpty()
               && m_castMediaSessionId > 0) {
        QJsonObject play;
        play[QStringLiteral("type")] = QStringLiteral("PLAY");
        play[QStringLiteral("mediaSessionId")] = m_castMediaSessionId;
        play[QStringLiteral("requestId")] = m_castRequestId++;
        sendCastV2Json(m_castTransportId, QStringLiteral("urn:x-cast:com.google.cast.media"), play);
    } else if (m_activeProtocol == QStringLiteral("airplay") && !m_activeHost.isEmpty()) {
        QNetworkRequest req(QUrl(QStringLiteral("http://%1:%2/rate?value=1").arg(m_activeHost).arg(m_activePort)));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        QNetworkReply *r = m_network.post(req, QByteArray());
        connect(r, &QNetworkReply::finished, r, &QNetworkReply::deleteLater);
    } else if (m_activeProtocol == QStringLiteral("web") && m_relay.isRunning() && m_backend) {
        syncRelayApprovedRoots();
        m_relay.updateMedia(m_backend->currentTitle(), m_backend->currentSubtitle(), m_backend->currentBadge(),
                            m_backend->activeStreamUrl().isLocalFile() ? QString() : m_backend->activeStreamUrl().toString(),
                            m_backend->currentLive(), true,
                            m_backend->activeStreamUrl().isLocalFile() ? m_backend->activeStreamUrl().toLocalFile() : QString());
    }

    m_activeState = QStringLiteral("playing");
    emit castStateChanged();
}

void CastManager::castPause() {
    // Fail-closed: never allow LAN Web Receiver to remain open or receive metadata
    // when a private encrypted vault stream is active (even during local monitor casting).
    if (m_backend->currentIsPrivateVaultStream()) {
        if (m_relay.isRunning()) {
            m_relay.stop();
            updateQrForRelay();
        }
        if (m_casting && m_activeProtocol != QStringLiteral("monitor")) {
            stopCasting();
            setStatus(tr("LAN casting stopped: private encrypted vault streams stay local."));
            m_backend->showToast(m_statusMessage, QStringLiteral("warning"));
        }
        return;
    }

    if (!m_casting)
        return;

    if (m_activeProtocol == QStringLiteral("dlna") && !m_activeControlUrl.isEmpty()) {
        sendDlnaSoapAction(m_activeControlUrl, QStringLiteral("Pause"), CastProtocols::buildDlnaPauseSoap());
    } else if (m_activeProtocol == QStringLiteral("chromecast") && !m_castTransportId.isEmpty()
               && m_castMediaSessionId > 0) {
        QJsonObject pause;
        pause[QStringLiteral("type")] = QStringLiteral("PAUSE");
        pause[QStringLiteral("mediaSessionId")] = m_castMediaSessionId;
        pause[QStringLiteral("requestId")] = m_castRequestId++;
        sendCastV2Json(m_castTransportId, QStringLiteral("urn:x-cast:com.google.cast.media"), pause);
    } else if (m_activeProtocol == QStringLiteral("airplay") && !m_activeHost.isEmpty()) {
        QNetworkRequest req(QUrl(QStringLiteral("http://%1:%2/rate?value=0").arg(m_activeHost).arg(m_activePort)));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        QNetworkReply *r = m_network.post(req, QByteArray());
        connect(r, &QNetworkReply::finished, r, &QNetworkReply::deleteLater);
    } else if (m_activeProtocol == QStringLiteral("web") && m_relay.isRunning() && m_backend) {
        syncRelayApprovedRoots();
        m_relay.updateMedia(m_backend->currentTitle(), m_backend->currentSubtitle(), m_backend->currentBadge(),
                            m_backend->activeStreamUrl().isLocalFile() ? QString() : m_backend->activeStreamUrl().toString(),
                            m_backend->currentLive(), false,
                            m_backend->activeStreamUrl().isLocalFile() ? m_backend->activeStreamUrl().toLocalFile() : QString());
    }

    m_activeState = QStringLiteral("paused");
    emit castStateChanged();
}

void CastManager::stopCasting() {
    ++m_castGen;
    if (m_activeProtocol == QStringLiteral("dlna") && !m_activeControlUrl.isEmpty()) {
        sendDlnaSoapAction(m_activeControlUrl, QStringLiteral("Stop"), CastProtocols::buildDlnaStopSoap());
    } else if (m_activeProtocol == QStringLiteral("chromecast")) {
        teardownChromecast(true);
    } else if (m_activeProtocol == QStringLiteral("airplay") && !m_activeHost.isEmpty()) {
        QNetworkRequest req(QUrl(QStringLiteral("http://%1:%2/stop").arg(m_activeHost).arg(m_activePort)));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        QNetworkReply *r = m_network.post(req, QByteArray());
        connect(r, &QNetworkReply::finished, r, &QNetworkReply::deleteLater);
    } else if (m_activeProtocol == QStringLiteral("kodi") && !m_activeHost.isEmpty()) {
        QJsonObject params;
        params[QStringLiteral("playerid")] = 1;
        QJsonObject rpc;
        rpc[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        rpc[QStringLiteral("id")] = 2;
        rpc[QStringLiteral("method")] = QStringLiteral("Player.Stop");
        rpc[QStringLiteral("params")] = params;
        QNetworkRequest req(QUrl(QStringLiteral("http://%1:%2/jsonrpc").arg(m_activeHost).arg(m_activePort)));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        QNetworkReply *r = m_network.post(req, QJsonDocument(rpc).toJson(QJsonDocument::Compact));
        connect(r, &QNetworkReply::finished, r, &QNetworkReply::deleteLater);
    }

    if (m_relay.isRunning())
        m_relay.stop();
    updateQrForRelay();

    const bool wasCasting = m_casting;
    m_casting = false;
    m_activeDeviceId.clear();
    m_activeDeviceName.clear();
    m_activeProtocol.clear();
    m_activeState = QStringLiteral("idle");
    m_activeControlUrl.clear();
    m_activeHost.clear();
    m_activePort = 0;
    m_pendingCastDeviceId.clear();
    m_lastPushedUrl.clear();
    m_statusMessage.clear();

    emit castStateChanged();
    if (wasCasting && m_backend)
        m_backend->showToast(tr("Stopped casting"), QStringLiteral("info"));
}

void CastManager::copyRelayUrl() {
    if (m_relayUrl.isEmpty())
        return;
    if (QClipboard *cb = QGuiApplication::clipboard())
        cb->setText(m_relayUrl);
    if (m_backend)
        m_backend->showToast(tr("Copied LAN receiver link"), QStringLiteral("success"));
}
