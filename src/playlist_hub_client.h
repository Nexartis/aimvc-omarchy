#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

#include "connectors/content_connector.h"

class PlaylistHubClient : public QObject {
    Q_OBJECT
public:
    using JsonCallback = std::function<void(bool ok, const QJsonObject &payload, const QString &error)>;
    using ImportCallback = std::function<void(bool ok, const SmartChannel &channel, const QJsonObject &meta, const QString &error)>;

    explicit PlaylistHubClient(QObject *parent = nullptr);

    static QString defaultHubUrl();

    QString hubUrl() const { return m_hubUrl; }
    void setHubUrl(const QString &url);

    void searchPlaylistsAsync(const QString &query, const QString &tag, const QString &sort, int limit,
                              JsonCallback cb);
    void searchPlaylistsAsync(const QString &query, const QString &tag, const QString &genre,
                              const QString &mood, bool featuredOnly, const QString &sort, int limit,
                              JsonCallback cb);

    void fetchPlaylistAsync(const QString &idOrSlug, bool recordImport, ImportCallback cb);

    void publishPlaylistAsync(const SmartChannel &channel, const QString &authorHandle,
                              const QString &description, const QStringList &tags,
                              const QString &bearerToken, JsonCallback cb,
                              const QString &deviceId = {}, const QString &creatorDid = {});

    void ratePlaylistAsync(const QString &idOrSlug, int score, const QString &bearerToken,
                           const QString &deviceId, const QString &creatorDid, JsonCallback cb);

    void fetchCommentsAsync(const QString &idOrSlug, int limit, JsonCallback cb);

    void postCommentAsync(const QString &idOrSlug, const QString &body, const QString &authorHandle,
                          const QString &bearerToken, const QString &deviceId,
                          const QString &creatorDid, JsonCallback cb);

    void monitorFeedAsync(const QString &sinceIso, const QStringList &tags, int limit, JsonCallback cb);

    static QJsonObject buildPublishPayload(const SmartChannel &channel, const QString &authorHandle,
                                           const QString &description, const QStringList &tags);
    static bool parseRemotePlaylist(const QJsonObject &playlistObj, SmartChannel *outChannel, QString *outError = nullptr);

private:
    QNetworkAccessManager m_nam;
    QString m_hubUrl;
};
