#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>
#include <QVariantMap>

struct CastDevice {
    QString id;
    QString name;
    QString protocol;    // "chromecast", "dlna", "airplay", "kodi", "monitor", "web"
    QString badge;       // "CAST", "DLNA", "AIRPLAY", "KODI", "HDMI", "WEB"
    QString host;
    int port = 0;
    QString model;
    QString locationUrl; // SSDP description URL (DLNA)
    QString controlUrl;  // Resolved UPnP AVTransport control URL
    bool requiresAirPlay2Pairing = false;

    QVariantMap toVariantMap() const;
};

struct CastV2Message {
    QString sourceId;
    QString destinationId;
    QString ns;
    QString payloadUtf8;
};

// Pure, deterministic protocol parsers & wire encoders for multi-protocol
// LAN casting (Zero external libraries — unit-tested directly).
namespace CastProtocols {

// 1. Avahi mDNS (`avahi-browse -rtp ...`) parser for Chromecast, AirPlay, Kodi.
QList<CastDevice> parseAvahiBrowseOutput(const QByteArray &raw);

// 2. SSDP M-SEARCH datagram builder & response parser for DLNA / UPnP TVs & Roku.
QByteArray buildSsdpSearchDatagram(const QString &searchTarget = QStringLiteral("urn:schemas-upnp-org:device:MediaRenderer:1"));
bool parseSsdpResponse(const QByteArray &datagram, QString *outLocation, QString *outUsn, QString *outServer);

// 3. UPnP Device Description XML parser -> extracts friendlyName, model, AVTransport controlURL.
bool parseUpnpDeviceDescription(const QByteArray &xmlBytes, const QUrl &baseLocation, CastDevice *outDevice);

// 4. DLNA / UPnP SOAP AVTransport:1 XML action builders.
QString xmlEscape(const QString &raw);
QString mimeTypeForMediaUrl(const QString &url, bool isLive = false);
QByteArray buildDlnaSetUriSoap(const QString &mediaUrl, const QString &title, bool isLive = false);
QByteArray buildDlnaPlaySoap();
QByteArray buildDlnaPauseSoap();
QByteArray buildDlnaStopSoap();

// 5. Google CastV2 protobuf wire framing (big-endian 4-byte length + CastMessage).
QByteArray encodeCastV2Frame(const CastV2Message &msg);
bool decodeCastV2Message(const QByteArray &payload, CastV2Message *outMsg);

// 6. Hyprland `hyprctl monitors -j` parser for HDMI / USB-C projector targets.
QList<CastDevice> parseHyprlandMonitorsJson(const QByteArray &jsonBytes);

} // namespace CastProtocols
