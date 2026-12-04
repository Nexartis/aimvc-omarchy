#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

struct MediaItem {
    QString id;
    QString connector; // "youtube", "archive", "iptv", "partner", "local"
    QString title;
    QString creator;
    int durationSec = 0;
    QString thumbnailUrl;
    QString sourceUri;
    QString playableUrl;
    bool live = false;

    QJsonObject toJson() const;
    static MediaItem fromJson(const QJsonObject &obj);
    QVariantMap toVariantMap() const;
};

struct SmartChannel {
    QString id;
    QString title;
    QString subtitle;
    QString query;
    QStringList connectors;
    QList<MediaItem> items;
    int cursor = 0;
    QString updatedAt;

    QJsonObject toJson() const;
    static SmartChannel fromJson(const QJsonObject &obj);
    QVariantMap toVariantMap() const;
};

// Parallel open & configurable content connector manager:
// - YouTube via pre-installed `yt-dlp` (zero API key, JIT stream resolution)
// - Internet Archive (`archive.org`) open cinema & public domain JSON API
// - Local media folder scanner (`~/Videos` or operator-configured path)
// - Stream health probe (`HEAD`) for IPTV/M3U verification
class ConnectorManager : public QObject {
    Q_OBJECT
public:
    using SearchCallback = std::function<void(const QList<MediaItem> &results, const QString &summaryNote)>;
    using ResolveCallback = std::function<void(bool ok, const QUrl &playableUrl, const QString &error)>;
    using ProbeCallback = std::function<void(bool ok, int httpStatus, const QString &contentType)>;

    explicit ConnectorManager(QObject *parent = nullptr);

    bool youtubeEnabled() const { return m_youtubeEnabled; }
    bool archiveEnabled() const { return m_archiveEnabled; }
    bool localMediaEnabled() const { return m_localMediaEnabled; }
    QString localMediaDir() const { return m_localMediaDir; }
    int maxResolution() const { return m_maxResolution; }

    void setYoutubeEnabled(bool on) { m_youtubeEnabled = on; }
    void setArchiveEnabled(bool on) { m_archiveEnabled = on; }
    void setLocalMediaEnabled(bool on) { m_localMediaEnabled = on; }
    void setLocalMediaDir(const QString &dir) { m_localMediaDir = dir; }
    void setMaxResolution(int height) { m_maxResolution = qBound(360, height, 2160); }

    QVariantMap statusMap() const;

    void searchAsync(const QString &query, const QStringList &connectors, int limitPerSource, SearchCallback cb);
    void resolvePlayableUrlAsync(const MediaItem &item, ResolveCallback cb);
    void probeStreamAsync(const QString &url, ProbeCallback cb);

    // Pure parsers exposed for deterministic unit tests.
    static QList<MediaItem> parseYtDlpFlatJsonLines(const QByteArray &ndjson);
    static QList<MediaItem> parseArchiveSearchJson(const QByteArray &jsonBytes);
    static QString pickArchiveMp4FromMetadata(const QString &identifier, const QByteArray &jsonBytes);
    static QList<MediaItem> scanLocalFolder(const QString &dirPath, const QString &query, int limit = 12);

private:
    struct CachedUrl {
        QUrl url;
        qint64 expiresAtMs = 0;
    };

    QNetworkAccessManager m_network;
    QHash<QString, CachedUrl> m_urlCache;
    bool m_youtubeEnabled = true;
    bool m_archiveEnabled = true;
    bool m_localMediaEnabled = false;
    QString m_localMediaDir;
    int m_maxResolution = 1080;
};
