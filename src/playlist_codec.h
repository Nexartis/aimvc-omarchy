#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <functional>

#include "connectors/content_connector.h"

struct PlaylistDecodeResult {
    bool ok = false;
    SmartChannel channel;
    QString format; // "uri", "json", "m3u8"
    QString error;
    QStringList domains;
};

// Zero-lock-in 4-way playlist sharing & import codec:
// 1. Serverless compressed URI: omarchytv://playlist?v=1&d=<qCompress+Base64Url>
// 2. Lossless JSON bundle:      *.omarchytv.json
// 3. Universal extended M3U8:   *.m3u8 (with #EXT-OMARCHY-* metadata)
// 4. Optional GitHub Gist:      `gh gist create` (async, zero credentials stored)
class PlaylistCodec {
public:
    using GistCallback = std::function<void(bool ok, const QString &gistUrl, const QString &error)>;

    static constexpr int kMaxShareUriB64Bytes = 128 * 1024;
    static constexpr quint32 kMaxUncompressedBytes = 512 * 1024;
    static constexpr int kMaxImportItems = 250;

    static QString encodeShareUri(const SmartChannel &channel);
    static PlaylistDecodeResult decodeShareUri(const QString &uri);

    static QByteArray toBundleJson(const SmartChannel &channel);
    static PlaylistDecodeResult fromBundleJson(const QByteArray &jsonBytes, bool allowLocalFiles = false);

    static QString toExtendedM3u8(const SmartChannel &channel);
    static PlaylistDecodeResult fromExtendedM3u8(const QString &m3uText, const QString &fallbackTitle = {},
                                                 bool allowLocalFiles = false);

    static QStringList extractUniqueDomains(const SmartChannel &channel);
    static bool isSafeExternalUrl(const QString &url, bool allowLocalFiles = false);
    static QString slugifyFilename(const QString &title);
    static QString formatTotalDuration(int totalSeconds);

    static void publishGistAsync(const SmartChannel &channel, GistCallback cb, QObject *context = nullptr);
};
