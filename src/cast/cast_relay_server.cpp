#include "cast/cast_relay_server.h"

#include "cast/cast_protocols.h"
#include "platform/fs_util.h"

#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>

namespace {

constexpr qint64 kMaxHeaderBytes = 16 * 1024;
constexpr qint64 kMediaChunkBytes = 64 * 1024;
constexpr int kMaxConcurrentRelayConnections = 32;
constexpr int kRelayHeaderTimeoutMs = 5000;

bool isSafeRelayMediaFile(const QString &localFilePath, const QStringList &approvedRoots,
                          QString *outCanonicalPath = nullptr) {
    if (localFilePath.isEmpty() || approvedRoots.isEmpty())
        return false;
    const QFileInfo rawFi(localFilePath);
    const QString canonFile = rawFi.canonicalFilePath();
    if (canonFile.isEmpty())
        return false;
    const QFileInfo canonFi(canonFile);
    if (!canonFi.exists() || !canonFi.isFile())
        return false;
    const QString s = canonFi.suffix().toLower();
    const bool allowedExt = s == QStringLiteral("mp4") || s == QStringLiteral("mkv")
                            || s == QStringLiteral("webm") || s == QStringLiteral("mov")
                            || s == QStringLiteral("m4v") || s == QStringLiteral("m3u8")
                            || s == QStringLiteral("ts") || s == QStringLiteral("mp3")
                            || s == QStringLiteral("flac") || s == QStringLiteral("ogg")
                            || s == QStringLiteral("wav");
    if (!allowedExt)
        return false;

    bool withinApprovedRoot = false;
    for (const QString &root : approvedRoots) {
        const QString trimmed = root.trimmed();
        if (trimmed.isEmpty())
            continue;
        const QString canonRoot = QFileInfo(trimmed).canonicalFilePath();
        if (canonRoot.isEmpty() || canonRoot == QStringLiteral("/"))
            continue;
        if (canonFile.startsWith(canonRoot + QLatin1Char('/'))) {
            withinApprovedRoot = true;
            break;
        }
    }
    if (!withinApprovedRoot)
        return false;

    if (outCanonicalPath)
        *outCanonicalPath = canonFile;
    return true;
}

QString generateSessionToken() {
    QByteArray bytes(24, Qt::Uninitialized);
    auto *rng = QRandomGenerator::system();
    for (int i = 0; i < bytes.size(); i += 4) {
        const quint32 v = rng->generate();
        bytes[i] = static_cast<char>((v >> 24) & 0xFF);
        bytes[i + 1] = static_cast<char>((v >> 16) & 0xFF);
        bytes[i + 2] = static_cast<char>((v >> 8) & 0xFF);
        bytes[i + 3] = static_cast<char>(v & 0xFF);
    }
    return QString::fromLatin1(bytes.toHex());
}

bool isVirtualInterfaceName(const QString &name) {
    const QString n = name.toLower();
    return n.startsWith(QStringLiteral("lo"))
           || n.startsWith(QStringLiteral("docker"))
           || n.startsWith(QStringLiteral("br-"))
           || n.startsWith(QStringLiteral("virbr"))
           || n.startsWith(QStringLiteral("veth"))
           || n.startsWith(QStringLiteral("tun"))
           || n.startsWith(QStringLiteral("tap"))
           || n.startsWith(QStringLiteral("tailscale"))
           || n.startsWith(QStringLiteral("wg"))
           || n.startsWith(QStringLiteral("cni"))
           || n.startsWith(QStringLiteral("podman"));
}

bool isPrivateRfc1918(quint32 ipv4) {
    const quint8 a = static_cast<quint8>((ipv4 >> 24) & 0xFF);
    const quint8 b = static_cast<quint8>((ipv4 >> 16) & 0xFF);
    if (a == 10)
        return true;
    if (a == 172 && b >= 16 && b <= 31)
        return true;
    if (a == 192 && b == 168)
        return true;
    return false;
}

bool isTailscaleCgnat(quint32 ipv4) {
    const quint8 a = static_cast<quint8>((ipv4 >> 24) & 0xFF);
    const quint8 b = static_cast<quint8>((ipv4 >> 16) & 0xFF);
    return a == 100 && b >= 64 && b <= 127;
}

QByteArray buildReceiverHtmlDocument(const QString &token) {
    // Self-contained Studio Obsidian clean-feed HTML5 receiver.
    // Native HLS on Safari/iOS/iPadOS/macOS/SmartTVs; lazy hls.js fallback on Chrome/Firefox.
    // Local file streams (/media?t=...) work 100% offline with zero external requests.
    QString html = QStringLiteral(R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="referrer" content="no-referrer">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>Omarchy Rocks — Receiver</title>
<style>
  :root {
    --bg: #09090b;
    --fg: #ede7df;
    --muted: #9a949f;
    --accent: #7c5fb8;
    --live: #ef4444;
    --glass: rgba(14, 14, 18, 0.78);
    --border: rgba(255, 255, 255, 0.11);
  }
  * { box-sizing: border-box; margin: 0; padding: 0; }
  html, body {
    width: 100%; height: 100%; overflow: hidden;
    background: var(--bg); color: var(--fg);
    font-family: -apple-system, BlinkMacSystemFont, "Poppins", "Segoe UI", Roboto, sans-serif;
    user-select: none;
  }
  body.hide-cursor { cursor: none; }
  #stage {
    position: fixed; inset: 0; display: flex; align-items: center; justify-content: center;
    background: radial-gradient(circle at 50% 35%, #191328 0%, #09090b 70%);
  }
  video {
    width: 100%; height: 100%; object-fit: contain; background: #000;
    opacity: 0; transition: opacity 280ms ease;
  }
  video.ready { opacity: 1; }
  #idle {
    position: absolute; inset: 0; display: flex; flex-direction: column;
    align-items: center; justify-content: center; gap: 14px; text-align: center;
    padding: 28px; transition: opacity 280ms ease;
  }
  #idle.hidden { opacity: 0; pointer-events: none; }
  .brand-pill {
    display: inline-flex; align-items: center; gap: 8px; padding: 6px 14px;
    border-radius: 999px; background: rgba(124, 95, 184, 0.18);
    border: 1px solid rgba(124, 95, 184, 0.42); font-size: 12px; font-weight: 600;
    letter-spacing: 0.08em; text-transform: uppercase; color: #d6c8f5;
  }
  .dot {
    width: 8px; height: 8px; border-radius: 50%; background: var(--accent);
    box-shadow: 0 0 10px var(--accent);
  }
  .dot.live { background: var(--live); box-shadow: 0 0 10px var(--live); }
  #idle h1 { font-size: clamp(22px, 4vw, 38px); font-weight: 700; letter-spacing: -0.02em; }
  #idle p { color: var(--muted); max-width: 460px; font-size: 14px; line-height: 1.5; }
  #hud {
    position: fixed; left: 20px; right: 20px; bottom: 20px;
    display: flex; align-items: center; justify-content: space-between; gap: 14px;
    padding: 12px 16px; border-radius: 14px;
    background: var(--glass); border: 1px solid var(--border);
    backdrop-filter: blur(14px); -webkit-backdrop-filter: blur(14px);
    transition: opacity 260ms ease, transform 260ms ease;
    z-index: 20;
  }
  body.hide-cursor #hud { opacity: 0; transform: translateY(10px); pointer-events: none; }
  .meta { min-width: 0; display: flex; flex-direction: column; gap: 3px; }
  .meta-top { display: flex; align-items: center; gap: 8px; min-width: 0; }
  .badge {
    font-size: 10px; font-weight: 700; letter-spacing: 0.08em; padding: 3px 8px;
    border-radius: 999px; background: rgba(124, 95, 184, 0.28); color: #e2d8f8;
    flex-shrink: 0; text-transform: uppercase;
  }
  .badge.live { background: rgba(239, 68, 68, 0.25); color: #fca5a5; }
  .title { font-size: 15px; font-weight: 600; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .sub { font-size: 12px; color: var(--muted); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .actions { display: flex; align-items: center; gap: 8px; flex-shrink: 0; }
  button {
    appearance: none; border: 1px solid var(--border); border-radius: 10px;
    background: rgba(255, 255, 255, 0.08); color: var(--fg);
    padding: 8px 13px; font-size: 12px; font-weight: 600; cursor: pointer;
    transition: background 150ms ease, border-color 150ms ease;
  }
  button:hover { background: rgba(124, 95, 184, 0.35); border-color: rgba(124, 95, 184, 0.6); }
  #unmuteBanner {
    position: fixed; top: 20px; left: 50%; transform: translateX(-50%);
    padding: 10px 18px; border-radius: 999px; background: var(--accent); color: #fff;
    font-size: 13px; font-weight: 600; border: none; box-shadow: 0 10px 30px rgba(0,0,0,0.45);
    display: none; z-index: 30;
  }
  #unmuteBanner.show { display: inline-flex; align-items: center; gap: 8px; }
</style>
</head>
<body>
<div id="stage">
  <video id="v" playsinline autoplay x-webkit-airplay="allow"></video>
  <div id="idle">
    <div class="brand-pill"><span class="dot live"></span>Omarchy Rocks</div>
    <h1 id="idleTitle">Connected to Omarchy Rocks</h1>
    <p id="idleMsg">Waiting for stream from Omarchy Rocks desktop...</p>
  </div>
</div>
<button id="unmuteBanner" type="button">Tap to Enable Sound</button>
<div id="hud">
  <div class="meta">
    <div class="meta-top">
      <span id="badge" class="badge">OMARCHY ROCKS</span>
      <span id="title" class="title">Omarchy Rocks</span>
    </div>
    <div id="sub" class="sub">LAN Clean Feed Receiver</div>
  </div>
  <div class="actions">
    <button id="btnAirPlay" type="button" style="display:none">AirPlay</button>
    <button id="btnMute" type="button">Mute</button>
    <button id="btnFs" type="button">Fullscreen</button>
  </div>
</div>
<script>
(function() {
  const TOKEN = "__TOKEN__";
  const video = document.getElementById("v");
  const idle = document.getElementById("idle");
  const idleTitle = document.getElementById("idleTitle");
  const idleMsg = document.getElementById("idleMsg");
  const badgeEl = document.getElementById("badge");
  const titleEl = document.getElementById("title");
  const subEl = document.getElementById("sub");
  const unmuteBanner = document.getElementById("unmuteBanner");
  const btnAirPlay = document.getElementById("btnAirPlay");
  const btnMute = document.getElementById("btnMute");
  const btnFs = document.getElementById("btnFs");

  // Native Safari / iOS / macOS AirPlay picker when receivers exist on LAN
  if (window.WebKitPlaybackTargetAvailabilityEvent && typeof video.webkitShowPlaybackTargetPicker === "function") {
    video.addEventListener("webkitplaybacktargetavailabilitychanged", (ev) => {
      btnAirPlay.style.display = ev.availability === "available" ? "inline-flex" : "none";
    });
    btnAirPlay.addEventListener("click", () => {
      try { video.webkitShowPlaybackTargetPicker(); } catch (_) {}
    });
  }

  let currentUrl = "";
  let hlsInstance = null;
  let hlsScriptPromise = null;
  let hideTimer = null;

  function wakeHud() {
    document.body.classList.remove("hide-cursor");
    clearTimeout(hideTimer);
    hideTimer = setTimeout(() => {
      if (!video.paused && currentUrl) document.body.classList.add("hide-cursor");
    }, 3200);
  }
  ["mousemove", "touchstart", "keydown", "click"].forEach(ev =>
    window.addEventListener(ev, wakeHud, { passive: true })
  );

  function syncMuteUi() {
    btnMute.textContent = video.muted ? "Unmute" : "Mute";
    if (!video.muted) unmuteBanner.classList.remove("show");
  }

  unmuteBanner.addEventListener("click", () => {
    video.muted = false;
    video.play().catch(() => {});
    syncMuteUi();
  });

  btnMute.addEventListener("click", () => {
    video.muted = !video.muted;
    if (!video.muted) video.play().catch(() => {});
    syncMuteUi();
  });

  btnFs.addEventListener("click", () => {
    if (!document.fullscreenElement) {
      document.documentElement.requestFullscreen?.().catch(() => {});
    } else {
      document.exitFullscreen?.().catch(() => {});
    }
  });

  function tryPlay() {
    video.play().then(() => {
      video.classList.add("ready");
      idle.classList.add("hidden");
      syncMuteUi();
      wakeHud();
    }).catch(() => {
      video.muted = true;
      syncMuteUi();
      video.play().then(() => {
        video.classList.add("ready");
        idle.classList.add("hidden");
        unmuteBanner.classList.add("show");
        wakeHud();
      }).catch(() => {
        idleMsg.textContent = "Tap anywhere to start playback.";
      });
    });
  }

  function loadHlsJs() {
    if (window.Hls) return Promise.resolve(window.Hls);
    if (hlsScriptPromise) return hlsScriptPromise;
    hlsScriptPromise = new Promise((resolve, reject) => {
      const s = document.createElement("script");
      s.src = "https://cdn.jsdelivr.net/npm/hls.js@1/dist/hls.min.js";
      s.async = true;
      s.onload = () => resolve(window.Hls);
      s.onerror = () => reject(new Error("hls.js unavailable"));
      document.head.appendChild(s);
    });
    return hlsScriptPromise;
  }

  function attachStream(url, shouldPlay) {
    if (!url) {
      currentUrl = "";
      if (hlsInstance) { hlsInstance.destroy(); hlsInstance = null; }
      video.pause();
      video.removeAttribute("src");
      video.load();
      video.classList.remove("ready");
      idle.classList.remove("hidden");
      idleTitle.textContent = "Connected to Omarchy Rocks";
      idleMsg.textContent = "Tune any channel in Omarchy Rocks on your desktop to cast here.";
      return;
    }

    if (url === currentUrl) {
      if (shouldPlay && video.paused) tryPlay();
      else if (!shouldPlay && !video.paused) video.pause();
      return;
    }

    currentUrl = url;
    if (hlsInstance) { hlsInstance.destroy(); hlsInstance = null; }

    const isHls = /\.m3u8(\?|$)/i.test(url) || url.includes("/live/");
    if (isHls && !video.canPlayType("application/vnd.apple.mpegurl")) {
      loadHlsJs().then((Hls) => {
        if (currentUrl !== url) return;
        if (Hls && Hls.isSupported()) {
          hlsInstance = new Hls({
            enableWorker: true,
            lowLatencyMode: false,
            liveSyncDurationCount: 3,
            liveMaxLatencyDurationCount: 10,
            maxBufferLength: 30,
            maxMaxBufferLength: 60,
            backBufferLength: 15
          });
          hlsInstance.loadSource(url);
          hlsInstance.attachMedia(video);
          hlsInstance.on(Hls.Events.MANIFEST_PARSED, () => {
            if (shouldPlay) tryPlay();
          });
          hlsInstance.on(Hls.Events.ERROR, (_ev, data) => {
            if (!data || !data.fatal || !hlsInstance) return;
            if (data.type === Hls.ErrorTypes.NETWORK_ERROR) {
              hlsInstance.startLoad();
            } else if (data.type === Hls.ErrorTypes.MEDIA_ERROR) {
              hlsInstance.recoverMediaError();
            } else {
              hlsInstance.destroy();
              hlsInstance = null;
            }
          });
        } else {
          video.src = url;
          if (shouldPlay) tryPlay();
        }
      }).catch(() => {
        video.src = url;
        if (shouldPlay) tryPlay();
      });
    } else {
      video.src = url;
      if (shouldPlay) tryPlay();
    }
  }

  function applyState(st) {
    titleEl.textContent = st.title || "Omarchy Rocks";
    subEl.textContent = st.subtitle || "LAN Clean Feed Receiver";
    badgeEl.textContent = st.badge || (st.live ? "LIVE" : "OMARCHY ROCKS");
    badgeEl.classList.toggle("live", !!st.live);
    let url = st.streamUrl || "";
    if (url.startsWith("/")) url = window.location.origin + url;
    attachStream(url, st.playing !== false);
  }

  const es = new EventSource("/events?t=" + encodeURIComponent(TOKEN));
  es.onmessage = (ev) => {
    try { applyState(JSON.parse(ev.data)); } catch (_) {}
  };
  es.onerror = () => {
    subEl.textContent = "Reconnecting to Omarchy Rocks...";
  };
})();
</script>
</body>
</html>
)HTML");
    html.replace(QStringLiteral("__TOKEN__"), token);
    return html.toUtf8();
}

} // namespace

CastRelayServer::CastRelayServer(QObject *parent)
    : QObject(parent) {
    connect(&m_server, &QTcpServer::newConnection, this, &CastRelayServer::handleNewConnection);
    m_sseKeepAlive.setInterval(20000);
    connect(&m_sseKeepAlive, &QTimer::timeout, this, [this] {
        bool removed = false;
        for (int i = m_sseClients.size() - 1; i >= 0; --i) {
            QTcpSocket *sock = m_sseClients.at(i).data();
            if (!sock || sock->state() != QAbstractSocket::ConnectedState) {
                m_sseClients.removeAt(i);
                removed = true;
                continue;
            }
            sock->write(": keepalive\n\n");
            sock->flush();
        }
        if (removed)
            emit clientCountChanged();
    });
}

CastRelayServer::~CastRelayServer() {
    stop();
}

bool CastRelayServer::start(quint16 preferredPort) {
    if (m_server.isListening())
        return true;

    m_token = generateSessionToken();
    if (!m_server.listen(QHostAddress::AnyIPv4, preferredPort))
        return false;

    m_sseKeepAlive.start();
    emit runningChanged();
    return true;
}

void CastRelayServer::stop() {
    m_sseKeepAlive.stop();

    for (auto it = m_transfers.begin(); it != m_transfers.end(); ++it) {
        if (it.value().file) {
            it.value().file->close();
            delete it.value().file;
        }
        if (it.key()) {
            it.key()->disconnectFromHost();
            it.key()->deleteLater();
        }
    }
    m_transfers.clear();
    for (auto it = m_readBuffers.begin(); it != m_readBuffers.end(); ++it) {
        if (it.key()) {
            it.key()->disconnectFromHost();
            it.key()->deleteLater();
        }
    }
    m_readBuffers.clear();

    for (const QPointer<QTcpSocket> &sock : m_sseClients) {
        if (sock) {
            sock->disconnectFromHost();
            sock->deleteLater();
        }
    }
    m_sseClients.clear();

    const bool wasListening = m_server.isListening();
    if (wasListening)
        m_server.close();
    m_token.clear();
    m_localFilePath.clear();

    if (wasListening) {
        emit runningChanged();
        emit clientCountChanged();
    }
}

QString CastRelayServer::receiverUrl(const QString &hostIp) const {
    if (!m_server.isListening() || hostIp.isEmpty() || m_token.isEmpty())
        return {};
    return QStringLiteral("http://%1:%2/?t=%3")
        .arg(hostIp)
        .arg(m_server.serverPort())
        .arg(m_token);
}

QString CastRelayServer::mediaUrl(const QString &hostIp) const {
    if (!m_server.isListening() || hostIp.isEmpty() || m_token.isEmpty())
        return {};
    return QStringLiteral("http://%1:%2/media?t=%3")
        .arg(hostIp)
        .arg(m_server.serverPort())
        .arg(m_token);
}

void CastRelayServer::setApprovedMediaRoots(const QStringList &roots) {
    m_approvedMediaRoots = roots;
    if (!m_localFilePath.isEmpty()) {
        QString canonPath;
        m_localFilePath = isSafeRelayMediaFile(m_localFilePath, m_approvedMediaRoots, &canonPath) ? canonPath : QString();
    }
}

void CastRelayServer::updateMedia(const QString &title, const QString &subtitle, const QString &badge,
                                  const QString &streamUrl, bool live, bool playing,
                                  const QString &localFilePath) {
    m_title = title;
    m_subtitle = subtitle;
    m_badge = badge;
    m_streamUrl = streamUrl;
    m_live = live;
    m_playing = playing;

    if (!localFilePath.isEmpty()) {
        QString canonPath;
        m_localFilePath = isSafeRelayMediaFile(localFilePath, m_approvedMediaRoots, &canonPath) ? canonPath : QString();
    } else {
        m_localFilePath.clear();
    }

    if (m_server.isListening())
        broadcastSseState();
}

int CastRelayServer::connectedClientCount() const {
    int count = 0;
    for (const QPointer<QTcpSocket> &sock : m_sseClients) {
        if (sock && sock->state() == QAbstractSocket::ConnectedState)
            ++count;
    }
    return count;
}

QString CastRelayServer::detectLanIpv4() {
    QString bestPrivate;
    QString fallbackNonLoopback;

    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp)
            || !flags.testFlag(QNetworkInterface::IsRunning)
            || flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        if (isVirtualInterfaceName(iface.name()))
            continue;

        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLoopback())
                continue;
            const quint32 ipv4 = ip.toIPv4Address();
            if (isTailscaleCgnat(ipv4))
                continue;
            if (isPrivateRfc1918(ipv4)) {
                if (bestPrivate.isEmpty())
                    bestPrivate = ip.toString();
            } else if (fallbackNonLoopback.isEmpty()) {
                fallbackNonLoopback = ip.toString();
            }
        }
    }
    return !bestPrivate.isEmpty() ? bestPrivate : fallbackNonLoopback;
}

QString CastRelayServer::detectTailscaleIpv4() {
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning))
            continue;
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            if (isTailscaleCgnat(ip.toIPv4Address()))
                return ip.toString();
        }
    }
    return {};
}

void CastRelayServer::handleNewConnection() {
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        if (m_server.findChildren<QTcpSocket *>().size() > kMaxConcurrentRelayConnections) {
            socket->disconnectFromHost();
            socket->deleteLater();
            continue;
        }
        auto *headerTimer = new QTimer(socket);
        headerTimer->setSingleShot(true);
        headerTimer->setInterval(kRelayHeaderTimeoutMs);
        connect(headerTimer, &QTimer::timeout, socket, [socket] { socket->disconnectFromHost(); });
        headerTimer->start();

        connect(socket, &QTcpSocket::readyRead, this, [this, socket, headerTimer] {
            if (!m_readBuffers.contains(socket) && (m_transfers.contains(socket) || m_sseClients.contains(socket)))
                return;
            handleSocketReadyRead(socket);
            if (!m_readBuffers.contains(socket))
                headerTimer->stop();
        });
        connect(socket, &QTcpSocket::bytesWritten, this, [this, socket] {
            if (m_transfers.contains(socket))
                pumpMediaChunk(socket);
        });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            cleanupSocket(socket);
            socket->deleteLater();
        });
    }
}

void CastRelayServer::handleSocketReadyRead(QTcpSocket *socket) {
    QByteArray &buf = m_readBuffers[socket];
    const qint64 remaining = (kMaxHeaderBytes + 1) - buf.size();
    if (remaining > 0)
        buf.append(socket->read(remaining));
    if (buf.size() > kMaxHeaderBytes) {
        m_readBuffers.remove(socket);
        disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
        sendSimpleResponse(socket, 431, "Request Header Fields Too Large", "text/plain", "Header too large\n");
        return;
    }

    const int headerEnd = buf.indexOf("\r\n\r\n");
    if (headerEnd < 0)
        return;

    const QByteArray rawRequest = buf.left(headerEnd + 4);
    m_readBuffers.remove(socket);
    disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
    handleHttpRequest(socket, rawRequest);
}

void CastRelayServer::handleHttpRequest(QTcpSocket *socket, const QByteArray &rawRequest) {
    const QList<QByteArray> lines = rawRequest.split('\n');
    if (lines.isEmpty()) {
        sendSimpleResponse(socket, 400, "Bad Request", "text/plain", "Bad request\n");
        return;
    }

    const QList<QByteArray> reqParts = lines.first().trimmed().split(' ');
    if (reqParts.size() < 2) {
        sendSimpleResponse(socket, 400, "Bad Request", "text/plain", "Malformed request line\n");
        return;
    }

    const QByteArray method = reqParts.at(0).toUpper();
    if (method == "OPTIONS") {
        QByteArray resp;
        resp += "HTTP/1.1 204 No Content\r\n";
        resp += "Access-Control-Allow-Origin: *\r\n";
        resp += "Access-Control-Allow-Methods: GET, HEAD, OPTIONS\r\n";
        resp += "Access-Control-Allow-Headers: Range, Content-Type\r\n";
        resp += "Access-Control-Expose-Headers: Content-Range, Content-Length, Accept-Ranges\r\n";
        resp += "Access-Control-Max-Age: 600\r\n";
        resp += "Content-Length: 0\r\n";
        resp += "Connection: close\r\n\r\n";
        socket->write(resp);
        socket->disconnectFromHost();
        return;
    }
    if (method != "GET" && method != "HEAD") {
        sendSimpleResponse(socket, 405, "Method Not Allowed", "text/plain", "Read-only relay\n");
        return;
    }

    const bool headOnly = (method == "HEAD");

    QHash<QByteArray, QByteArray> headers;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const int colon = line.indexOf(':');
        if (colon > 0)
            headers.insert(line.left(colon).trimmed().toLower(), line.mid(colon + 1).trimmed());
    }

    const QUrl url(QString::fromUtf8(reqParts.at(1)));
    const QString path = url.path();
    const QString providedToken = QUrlQuery(url).queryItemValue(QStringLiteral("t"));

    if (m_token.isEmpty() || !omarchy::fs::constantTimeEquals(providedToken.toUtf8(), m_token.toUtf8())) {
        sendSimpleResponse(socket, 403, "Forbidden", "text/plain", "Invalid or missing cast token\n");
        return;
    }

    if (path == QStringLiteral("/") || path == QStringLiteral("/index.html")) {
        sendReceiverHtml(socket, headOnly);
        return;
    }

    if (path == QStringLiteral("/events")) {
        if (headOnly) {
            sendSimpleResponse(socket, 200, "OK", "text/event-stream; charset=utf-8", QByteArray());
            return;
        }
        sendSseHandshake(socket);
        return;
    }

    if (path == QStringLiteral("/media")) {
        sendLocalMedia(socket, headers, headOnly);
        return;
    }

    sendSimpleResponse(socket, 404, "Not Found", "text/plain", "Not found\n");
}

void CastRelayServer::sendReceiverHtml(QTcpSocket *socket, bool headOnly) {
    const QByteArray body = buildReceiverHtmlDocument(m_token);
    QByteArray resp;
    resp += "HTTP/1.1 200 OK\r\n";
    resp += "Content-Type: text/html; charset=utf-8\r\n";
    resp += "Cache-Control: no-store\r\n";
    resp += "X-Content-Type-Options: nosniff\r\n";
    resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    resp += "Connection: close\r\n\r\n";
    if (!headOnly)
        resp += body;
    socket->write(resp);
    socket->disconnectFromHost();
}

void CastRelayServer::sendSseHandshake(QTcpSocket *socket) {
    QByteArray resp;
    resp += "HTTP/1.1 200 OK\r\n";
    resp += "Content-Type: text/event-stream; charset=utf-8\r\n";
    resp += "Cache-Control: no-cache, no-store\r\n";
    resp += "Connection: keep-alive\r\n";
    resp += "X-Accel-Buffering: no\r\n\r\n";
    resp += "data: " + currentStateJson() + "\n\n";
    socket->write(resp);
    socket->flush();

    m_sseClients.append(QPointer<QTcpSocket>(socket));
    emit clientCountChanged();
}

void CastRelayServer::sendLocalMedia(QTcpSocket *socket, const QHash<QByteArray, QByteArray> &headers, bool headOnly) {
    QString canonPath;
    if (m_localFilePath.isEmpty() || !isSafeRelayMediaFile(m_localFilePath, m_approvedMediaRoots, &canonPath)) {
        sendSimpleResponse(socket, 404, "Not Found", "text/plain", "No local file active\n");
        return;
    }

    auto *file = new QFile(canonPath);
    if (!file->open(QIODevice::ReadOnly)) {
        delete file;
        sendSimpleResponse(socket, 404, "Not Found", "text/plain", "Local file unreadable\n");
        return;
    }

    const qint64 totalSize = file->size();
    qint64 start = 0;
    qint64 end = totalSize > 0 ? totalSize - 1 : 0;
    bool partial = false;

    const QByteArray rangeHeader = headers.value("range");
    if (rangeHeader.startsWith("bytes=")) {
        const QByteArray spec = rangeHeader.mid(6).split(',').first().trimmed();
        const int dash = spec.indexOf('-');
        if (dash >= 0) {
            const QByteArray startPart = spec.left(dash).trimmed();
            const QByteArray endPart = spec.mid(dash + 1).trimmed();
            bool okStart = false;
            bool okEnd = false;
            if (!startPart.isEmpty()) {
                const qint64 parsedStart = startPart.toLongLong(&okStart);
                if (okStart && parsedStart >= 0 && parsedStart < totalSize) {
                    start = parsedStart;
                    partial = true;
                    if (!endPart.isEmpty()) {
                        const qint64 parsedEnd = endPart.toLongLong(&okEnd);
                        if (okEnd && parsedEnd >= start)
                            end = std::min(parsedEnd, totalSize - 1);
                    }
                } else {
                    delete file;
                    QByteArray resp;
                    resp += "HTTP/1.1 416 Range Not Satisfiable\r\n";
                    resp += "Content-Range: bytes */" + QByteArray::number(totalSize) + "\r\n";
                    resp += "Content-Length: 0\r\nConnection: close\r\n\r\n";
                    socket->write(resp);
                    socket->disconnectFromHost();
                    return;
                }
            } else if (!endPart.isEmpty()) {
                const qint64 suffix = endPart.toLongLong(&okEnd);
                if (okEnd && suffix > 0) {
                    start = std::max<qint64>(0, totalSize - suffix);
                    partial = true;
                }
            }
        }
    }

    const qint64 contentLength = (totalSize > 0) ? (end - start + 1) : 0;
    const QByteArray mime = CastProtocols::mimeTypeForMediaUrl(m_localFilePath, false).toUtf8();

    QByteArray resp;
    if (partial)
        resp += "HTTP/1.1 206 Partial Content\r\n";
    else
        resp += "HTTP/1.1 200 OK\r\n";
    resp += "Content-Type: " + mime + "\r\n";
    resp += "Accept-Ranges: bytes\r\n";
    resp += "Cache-Control: no-store\r\n";
    if (partial) {
        resp += "Content-Range: bytes " + QByteArray::number(start) + "-" + QByteArray::number(end) + "/"
                + QByteArray::number(totalSize) + "\r\n";
    }
    resp += "Content-Length: " + QByteArray::number(contentLength) + "\r\n";
    resp += "Connection: close\r\n\r\n";
    socket->write(resp);

    if (headOnly || contentLength <= 0) {
        delete file;
        socket->disconnectFromHost();
        return;
    }

    file->seek(start);
    m_transfers.insert(socket, ActiveStreamTransfer{file, contentLength});
    pumpMediaChunk(socket);
}

void CastRelayServer::pumpMediaChunk(QTcpSocket *socket) {
    auto it = m_transfers.find(socket);
    if (it == m_transfers.end())
        return;

    ActiveStreamTransfer &tr = it.value();
    if (!tr.file || tr.remaining <= 0) {
        if (tr.file) {
            tr.file->close();
            delete tr.file;
        }
        m_transfers.erase(it);
        socket->disconnectFromHost();
        return;
    }

    // Backpressure: wait for socket buffer to drain below 256 KB before queueing more chunks.
    if (socket->bytesToWrite() > 256 * 1024)
        return;

    const qint64 toRead = std::min(kMediaChunkBytes, tr.remaining);
    const QByteArray chunk = tr.file->read(toRead);
    if (chunk.isEmpty()) {
        tr.file->close();
        delete tr.file;
        m_transfers.erase(it);
        socket->disconnectFromHost();
        return;
    }

    tr.remaining -= chunk.size();
    socket->write(chunk);

    if (tr.remaining <= 0) {
        tr.file->close();
        delete tr.file;
        m_transfers.erase(it);
        socket->disconnectFromHost();
    }
}

void CastRelayServer::sendSimpleResponse(QTcpSocket *socket, int statusCode, const QByteArray &reason,
                                         const QByteArray &contentType, const QByteArray &body) {
    QByteArray resp;
    resp += "HTTP/1.1 " + QByteArray::number(statusCode) + " " + reason + "\r\n";
    resp += "Content-Type: " + contentType + "\r\n";
    resp += "Cache-Control: no-store\r\n";
    resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    resp += "Connection: close\r\n\r\n";
    resp += body;
    socket->write(resp);
    socket->disconnectFromHost();
}

void CastRelayServer::broadcastSseState() {
    const QByteArray payload = "data: " + currentStateJson() + "\n\n";
    bool removed = false;
    for (int i = m_sseClients.size() - 1; i >= 0; --i) {
        QTcpSocket *sock = m_sseClients.at(i).data();
        if (!sock || sock->state() != QAbstractSocket::ConnectedState) {
            m_sseClients.removeAt(i);
            removed = true;
            continue;
        }
        sock->write(payload);
        sock->flush();
    }
    if (removed)
        emit clientCountChanged();
}

QByteArray CastRelayServer::currentStateJson() const {
    QString effectiveUrl = m_streamUrl;
    if (!m_localFilePath.isEmpty() && !m_token.isEmpty())
        effectiveUrl = QStringLiteral("/media?t=%1").arg(m_token);

    QJsonObject obj;
    obj[QStringLiteral("title")] = m_title;
    obj[QStringLiteral("subtitle")] = m_subtitle;
    obj[QStringLiteral("badge")] = m_badge;
    obj[QStringLiteral("streamUrl")] = effectiveUrl;
    obj[QStringLiteral("live")] = m_live;
    obj[QStringLiteral("playing")] = m_playing;
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

void CastRelayServer::cleanupSocket(QTcpSocket *socket) {
    m_readBuffers.remove(socket);
    if (auto it = m_transfers.find(socket); it != m_transfers.end()) {
        if (it.value().file) {
            it.value().file->close();
            delete it.value().file;
        }
        m_transfers.erase(it);
    }

    bool removedSse = false;
    for (int i = m_sseClients.size() - 1; i >= 0; --i) {
        if (m_sseClients.at(i).data() == socket || m_sseClients.at(i).isNull()) {
            m_sseClients.removeAt(i);
            removedSse = true;
        }
    }
    if (removedSse)
        emit clientCountChanged();
}
