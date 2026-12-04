#include "playlist_hub_client.h"

#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

#include "playlist_codec.h"

namespace {

constexpr const char *kDefaultPlaylistHubUrl = "https://aimvc-playlists-api.nexartis.workers.dev";
constexpr int kRequestTimeoutMs = 15000;

QString normalizeHubBase(const QString &raw) {
    QString trimmed = raw.trimmed();
    while (trimmed.endsWith(QLatin1Char('/')))
        trimmed.chop(1);
    return trimmed;
}

} // namespace

PlaylistHubClient::PlaylistHubClient(QObject *parent)
    : QObject(parent), m_hubUrl(defaultHubUrl()) {}

QString PlaylistHubClient::defaultHubUrl() {
    const QString envUrl = qEnvironmentVariable("AIMVC_PLAYLIST_HUB_URL").trimmed();
    if (!envUrl.isEmpty())
        return normalizeHubBase(envUrl);
    return QString::fromLatin1(kDefaultPlaylistHubUrl);
}

void PlaylistHubClient::setHubUrl(const QString &url) {
    const QString clean = normalizeHubBase(url);
    if (!clean.isEmpty())
        m_hubUrl = clean;
}

QJsonObject PlaylistHubClient::buildPublishPayload(const SmartChannel &channel, const QString &authorHandle,
                                                   const QString &description, const QStringList &tags) {
    QJsonArray itemsArr;
    for (const MediaItem &item : channel.items) {
        if (!PlaylistCodec::isSafeExternalUrl(item.sourceUri, false))
            continue;
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), item.id);
        obj.insert(QStringLiteral("title"), item.title);
        obj.insert(QStringLiteral("creator"), item.creator);
        obj.insert(QStringLiteral("connector"), item.connector.isEmpty() ? QStringLiteral("web") : item.connector);
        obj.insert(QStringLiteral("sourceUri"), item.sourceUri);
        obj.insert(QStringLiteral("durationSec"), qMax(0, item.durationSec));
        if (PlaylistCodec::isSafeExternalUrl(item.thumbnailUrl, false))
            obj.insert(QStringLiteral("thumbnailUrl"), item.thumbnailUrl);
        itemsArr.append(obj);
    }

    QJsonArray tagsArr;
    for (const QString &t : tags) {
        const QString cleaned = t.trimmed();
        if (!cleaned.isEmpty())
            tagsArr.append(cleaned);
    }
    if (tagsArr.isEmpty() && !channel.folder.trimmed().isEmpty())
        tagsArr.append(channel.folder.trimmed());

    QJsonObject payload;
    payload.insert(QStringLiteral("title"), channel.title.trimmed());
    payload.insert(QStringLiteral("description"),
                   description.trimmed().isEmpty() ? channel.query.trimmed() : description.trimmed());
    if (!authorHandle.trimmed().isEmpty())
        payload.insert(QStringLiteral("authorHandle"), authorHandle.trimmed());
    payload.insert(QStringLiteral("tags"), tagsArr);
    payload.insert(QStringLiteral("shareUri"), PlaylistCodec::encodeShareUri(channel));
    payload.insert(QStringLiteral("items"), itemsArr);
    return payload;
}

bool PlaylistHubClient::parseRemotePlaylist(const QJsonObject &playlistObj, SmartChannel *outChannel,
                                            QString *outError) {
    if (!outChannel)
        return false;

    const QString title = playlistObj.value(QStringLiteral("title")).toString().trimmed();
    const QJsonArray itemsArr = playlistObj.value(QStringLiteral("items")).toArray();
    if (title.isEmpty() || itemsArr.isEmpty()) {
        if (outError)
            *outError = QStringLiteral("Remote playlist is missing title or playable items.");
        return false;
    }

    SmartChannel ch;
    const QString remoteId = playlistObj.value(QStringLiteral("id")).toString().trimmed();
    ch.id = remoteId.isEmpty() ? QStringLiteral("smart-community") : QStringLiteral("smart-") + remoteId;
    ch.title = title;
    ch.query = playlistObj.value(QStringLiteral("description")).toString().trimmed();
    ch.folder = QStringLiteral("Community");
    ch.playMode = QStringLiteral("sequential");

    QStringList connectors;
    for (const QJsonValue &v : itemsArr) {
        const QJsonObject row = v.toObject();
        const QString uri = row.value(QStringLiteral("sourceUri")).toString().trimmed();
        if (!PlaylistCodec::isSafeExternalUrl(uri, false))
            continue;
        MediaItem item;
        item.id = row.value(QStringLiteral("id")).toString().trimmed();
        if (item.id.isEmpty())
            item.id = QStringLiteral("trk-%1").arg(ch.items.size() + 1);
        item.title = row.value(QStringLiteral("title")).toString().trimmed();
        if (item.title.isEmpty())
            item.title = QStringLiteral("Track %1").arg(ch.items.size() + 1);
        item.creator = row.value(QStringLiteral("creator")).toString().trimmed();
        item.connector = row.value(QStringLiteral("connector")).toString().trimmed().toLower();
        if (item.connector.isEmpty())
            item.connector = QStringLiteral("youtube");
        item.sourceUri = uri;
        item.durationSec = qMax(0, row.value(QStringLiteral("durationSec")).toInt(0));
        const QString thumb = row.value(QStringLiteral("thumbnailUrl")).toString().trimmed();
        if (PlaylistCodec::isSafeExternalUrl(thumb, false))
            item.thumbnailUrl = thumb;
        if (!connectors.contains(item.connector))
            connectors.append(item.connector);
        ch.items.append(item);
        if (ch.items.size() >= PlaylistCodec::kMaxImportItems)
            break;
    }

    if (ch.items.isEmpty()) {
        if (outError)
            *outError = QStringLiteral("Remote playlist contained no safe public http(s) media URLs.");
        return false;
    }
    ch.connectors = connectors;
    *outChannel = ch;
    return true;
}

void PlaylistHubClient::searchPlaylistsAsync(const QString &query, const QString &tag, const QString &sort,
                                             int limit, JsonCallback cb) {
    QUrl url(m_hubUrl + QStringLiteral("/v1/playlists"));
    QUrlQuery q;
    if (!query.trimmed().isEmpty())
        q.addQueryItem(QStringLiteral("q"), query.trimmed());
    if (!tag.trimmed().isEmpty())
        q.addQueryItem(QStringLiteral("tag"), tag.trimmed());
    if (!sort.trimmed().isEmpty())
        q.addQueryItem(QStringLiteral("sort"), sort.trimmed());
    q.addQueryItem(QStringLiteral("limit"), QString::number(qBound(1, limit, 30)));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setTransferTimeout(kRequestTimeoutMs);
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("User-Agent", "OmarchyTV/0.4.0 (Linux; Omarchy)");

    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, cb = std::move(cb)] {
        const QByteArray raw = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString netErr = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();

        const QJsonObject obj = QJsonDocument::fromJson(raw).object();
        if (!netErr.isEmpty() || status < 200 || status >= 300 || !obj.value(QStringLiteral("ok")).toBool()) {
            const QString msg = obj.value(QStringLiteral("message")).toString(
                obj.value(QStringLiteral("error")).toString(netErr.isEmpty() ? QStringLiteral("Search failed") : netErr));
            cb(false, obj, msg);
            return;
        }
        cb(true, obj, QString());
    });
}

void PlaylistHubClient::fetchPlaylistAsync(const QString &idOrSlug, bool recordImport, ImportCallback cb) {
    const QString cleanId = idOrSlug.trimmed();
    if (cleanId.isEmpty()) {
        cb(false, SmartChannel{}, QJsonObject{}, QStringLiteral("Missing playlist ID."));
        return;
    }

    const QString suffix = recordImport
                               ? QStringLiteral("/v1/playlists/") + QString::fromUtf8(QUrl::toPercentEncoding(cleanId)) + QStringLiteral("/import")
                               : QStringLiteral("/v1/playlists/") + QString::fromUtf8(QUrl::toPercentEncoding(cleanId));

    QNetworkRequest req(QUrl(m_hubUrl + suffix));
    req.setTransferTimeout(kRequestTimeoutMs);
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("User-Agent", "OmarchyTV/0.4.0 (Linux; Omarchy)");

    QNetworkReply *reply = recordImport ? m_nam.post(req, QByteArray{}) : m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, cb = std::move(cb)] {
        const QByteArray raw = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString netErr = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();

        const QJsonObject obj = QJsonDocument::fromJson(raw).object();
        if (!netErr.isEmpty() || status < 200 || status >= 300 || !obj.value(QStringLiteral("ok")).toBool()) {
            const QString msg = obj.value(QStringLiteral("message")).toString(
                obj.value(QStringLiteral("error")).toString(netErr.isEmpty() ? QStringLiteral("Playlist fetch failed") : netErr));
            cb(false, SmartChannel{}, obj, msg);
            return;
        }

        const QJsonObject plObj = obj.value(QStringLiteral("playlist")).toObject();
        SmartChannel ch;
        QString parseErr;
        if (!parseRemotePlaylist(plObj, &ch, &parseErr)) {
            cb(false, SmartChannel{}, plObj, parseErr);
            return;
        }
        cb(true, ch, plObj, QString());
    });
}

void PlaylistHubClient::publishPlaylistAsync(const SmartChannel &channel, const QString &authorHandle,
                                             const QString &description, const QStringList &tags,
                                             const QString &bearerToken, JsonCallback cb) {
    const QJsonObject payload = buildPublishPayload(channel, authorHandle, description, tags);
    if (payload.value(QStringLiteral("items")).toArray().isEmpty()) {
        cb(false, QJsonObject{}, QStringLiteral("Playlist has no shareable public http(s) tracks."));
        return;
    }

    QNetworkRequest req(QUrl(m_hubUrl + QStringLiteral("/v1/playlists")));
    req.setTransferTimeout(kRequestTimeoutMs);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("User-Agent", "OmarchyTV/0.4.0 (Linux; Omarchy)");
    if (!bearerToken.trimmed().isEmpty())
        req.setRawHeader("Authorization", "Bearer " + bearerToken.trimmed().toUtf8());

    QNetworkReply *reply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, cb = std::move(cb)] {
        const QByteArray raw = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString netErr = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();

        const QJsonObject obj = QJsonDocument::fromJson(raw).object();
        if (!netErr.isEmpty() || status < 200 || status >= 300 || !obj.value(QStringLiteral("ok")).toBool()) {
            const QString msg = obj.value(QStringLiteral("message")).toString(
                obj.value(QStringLiteral("error")).toString(netErr.isEmpty() ? QStringLiteral("Publish failed") : netErr));
            cb(false, obj, msg);
            return;
        }
        cb(true, obj, QString());
    });
}

void PlaylistHubClient::monitorFeedAsync(const QString &sinceIso, const QStringList &tags, int limit,
                                         JsonCallback cb) {
    QUrl url(m_hubUrl + QStringLiteral("/v1/feed"));
    QUrlQuery q;
    if (!sinceIso.trimmed().isEmpty())
        q.addQueryItem(QStringLiteral("since"), sinceIso.trimmed());
    QStringList cleanTags;
    for (const QString &t : tags) {
        if (!t.trimmed().isEmpty())
            cleanTags.append(t.trimmed());
    }
    if (!cleanTags.isEmpty())
        q.addQueryItem(QStringLiteral("tags"), cleanTags.join(QLatin1Char(',')));
    q.addQueryItem(QStringLiteral("limit"), QString::number(qBound(1, limit, 30)));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setTransferTimeout(kRequestTimeoutMs);
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("User-Agent", "OmarchyTV/0.4.0 (Linux; Omarchy)");

    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, cb = std::move(cb)] {
        const QByteArray raw = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString netErr = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();

        const QJsonObject obj = QJsonDocument::fromJson(raw).object();
        if (!netErr.isEmpty() || status < 200 || status >= 300 || !obj.value(QStringLiteral("ok")).toBool()) {
            const QString msg = obj.value(QStringLiteral("message")).toString(
                obj.value(QStringLiteral("error")).toString(netErr.isEmpty() ? QStringLiteral("Feed check failed") : netErr));
            cb(false, obj, msg);
            return;
        }
        cb(true, obj, QString());
    });
}
