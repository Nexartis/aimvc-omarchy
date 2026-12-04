#include "connectors/content_connector.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <memory>

namespace {

int parseRuntimeSeconds(const QString &runtimeStr) {
    const QString s = runtimeStr.trimmed();
    if (s.isEmpty())
        return 0;
    bool ok = false;
    const int plain = s.toInt(&ok);
    if (ok)
        return plain * 60;
    const QStringList parts = s.split(QLatin1Char(':'));
    if (parts.size() == 2)
        return parts[0].toInt() * 60 + parts[1].toInt();
    if (parts.size() == 3)
        return parts[0].toInt() * 3600 + parts[1].toInt() * 60 + parts[2].toInt();
    return 0;
}

QString formatDurationLabel(int sec) {
    if (sec <= 0)
        return QString();
    const int h = sec / 3600;
    const int m = (sec % 3600) / 60;
    const int s = sec % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

} // namespace

QJsonObject MediaItem::toJson() const {
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("connector"), connector},
        {QStringLiteral("title"), title},
        {QStringLiteral("creator"), creator},
        {QStringLiteral("durationSec"), durationSec},
        {QStringLiteral("thumbnailUrl"), thumbnailUrl},
        {QStringLiteral("sourceUri"), sourceUri},
        {QStringLiteral("playableUrl"), playableUrl},
        {QStringLiteral("live"), live},
    };
}

MediaItem MediaItem::fromJson(const QJsonObject &obj) {
    MediaItem m;
    m.id = obj.value(QStringLiteral("id")).toString();
    m.connector = obj.value(QStringLiteral("connector")).toString(QStringLiteral("iptv"));
    m.title = obj.value(QStringLiteral("title")).toString();
    m.creator = obj.value(QStringLiteral("creator")).toString();
    m.durationSec = obj.value(QStringLiteral("durationSec")).toInt(0);
    m.thumbnailUrl = obj.value(QStringLiteral("thumbnailUrl")).toString();
    m.sourceUri = obj.value(QStringLiteral("sourceUri")).toString();
    m.playableUrl = obj.value(QStringLiteral("playableUrl")).toString();
    m.live = obj.value(QStringLiteral("live")).toBool(false);
    return m;
}

QVariantMap MediaItem::toVariantMap() const {
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("connector"), connector},
        {QStringLiteral("title"), title},
        {QStringLiteral("creator"), creator},
        {QStringLiteral("durationSec"), durationSec},
        {QStringLiteral("durationLabel"), formatDurationLabel(durationSec)},
        {QStringLiteral("thumbnailUrl"), thumbnailUrl},
        {QStringLiteral("sourceUri"), sourceUri},
        {QStringLiteral("playableUrl"), playableUrl},
        {QStringLiteral("live"), live},
    };
}

QJsonObject SmartChannel::toJson() const {
    QJsonArray itemArr;
    for (const MediaItem &item : items)
        itemArr.append(item.toJson());
    QJsonArray connArr;
    for (const QString &c : connectors)
        connArr.append(c);
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("title"), title},
        {QStringLiteral("subtitle"), subtitle},
        {QStringLiteral("query"), query},
        {QStringLiteral("connectors"), connArr},
        {QStringLiteral("items"), itemArr},
        {QStringLiteral("cursor"), cursor},
        {QStringLiteral("updatedAt"), updatedAt},
    };
}

SmartChannel SmartChannel::fromJson(const QJsonObject &obj) {
    SmartChannel sc;
    sc.id = obj.value(QStringLiteral("id")).toString();
    sc.title = obj.value(QStringLiteral("title")).toString();
    sc.subtitle = obj.value(QStringLiteral("subtitle")).toString();
    sc.query = obj.value(QStringLiteral("query")).toString();
    sc.cursor = obj.value(QStringLiteral("cursor")).toInt(0);
    sc.updatedAt = obj.value(QStringLiteral("updatedAt")).toString();
    for (const QJsonValue &v : obj.value(QStringLiteral("connectors")).toArray())
        sc.connectors.append(v.toString());
    for (const QJsonValue &v : obj.value(QStringLiteral("items")).toArray())
        sc.items.append(MediaItem::fromJson(v.toObject()));
    return sc;
}

QVariantMap SmartChannel::toVariantMap() const {
    QVariantList list;
    for (const MediaItem &item : items)
        list.append(item.toVariantMap());
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("title"), title},
        {QStringLiteral("subtitle"), subtitle},
        {QStringLiteral("query"), query},
        {QStringLiteral("connectors"), connectors},
        {QStringLiteral("items"), list},
        {QStringLiteral("itemCount"), static_cast<int>(items.size())},
        {QStringLiteral("cursor"), cursor},
        {QStringLiteral("updatedAt"), updatedAt},
    };
}

ConnectorManager::ConnectorManager(QObject *parent)
    : QObject(parent),
      m_localMediaDir(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)) {
    if (m_localMediaDir.isEmpty())
        m_localMediaDir = QDir::homePath() + QStringLiteral("/Videos");
}

QVariantMap ConnectorManager::statusMap() const {
    return {
        {QStringLiteral("youtubeEnabled"), m_youtubeEnabled},
        {QStringLiteral("youtubeAvailable"), !QStandardPaths::findExecutable(QStringLiteral("yt-dlp")).isEmpty()},
        {QStringLiteral("archiveEnabled"), m_archiveEnabled},
        {QStringLiteral("localMediaEnabled"), m_localMediaEnabled},
        {QStringLiteral("localMediaDir"), m_localMediaDir},
        {QStringLiteral("maxResolution"), m_maxResolution},
    };
}

QList<MediaItem> ConnectorManager::parseYtDlpFlatJsonLines(const QByteArray &ndjson) {
    QList<MediaItem> out;
    for (const QByteArray &raw : ndjson.split('\n')) {
        const QByteArray trimmed = raw.trimmed();
        if (trimmed.isEmpty() || !trimmed.startsWith('{'))
            continue;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(trimmed, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject())
            continue;
        const QJsonObject obj = doc.object();
        const QString id = obj.value(QStringLiteral("id")).toString().trimmed();
        const QString title = obj.value(QStringLiteral("title")).toString().trimmed();
        if (id.isEmpty() || title.isEmpty())
            continue;

        MediaItem item;
        item.id = QStringLiteral("yt-") + id;
        item.connector = QStringLiteral("youtube");
        item.title = title;
        item.creator = obj.value(QStringLiteral("channel")).toString(
            obj.value(QStringLiteral("uploader")).toString(QStringLiteral("YouTube")));
        item.durationSec = qRound(obj.value(QStringLiteral("duration")).toDouble(0.0));
        item.live = obj.value(QStringLiteral("live_status")).toString() == QStringLiteral("is_live");
        QString url = obj.value(QStringLiteral("webpage_url")).toString().trimmed();
        if (url.isEmpty())
            url = obj.value(QStringLiteral("url")).toString().trimmed();
        if (!url.startsWith(QStringLiteral("http")))
            url = QStringLiteral("https://www.youtube.com/watch?v=") + id;
        item.sourceUri = url;
        const QJsonArray thumbs = obj.value(QStringLiteral("thumbnails")).toArray();
        if (!thumbs.isEmpty())
            item.thumbnailUrl = thumbs.last().toObject().value(QStringLiteral("url")).toString();
        out.append(item);
    }
    return out;
}

QList<MediaItem> ConnectorManager::parseArchiveSearchJson(const QByteArray &jsonBytes) {
    QList<MediaItem> out;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return out;
    const QJsonArray docs = doc.object().value(QStringLiteral("response")).toObject().value(QStringLiteral("docs")).toArray();
    for (const QJsonValue &v : docs) {
        const QJsonObject obj = v.toObject();
        const QString ident = obj.value(QStringLiteral("identifier")).toString().trimmed();
        const QString title = obj.value(QStringLiteral("title")).toString().trimmed();
        if (ident.isEmpty() || title.isEmpty())
            continue;
        MediaItem item;
        item.id = QStringLiteral("ia-") + ident;
        item.connector = QStringLiteral("archive");
        item.title = title;
        const QJsonValue creatorVal = obj.value(QStringLiteral("creator"));
        if (creatorVal.isArray() && !creatorVal.toArray().isEmpty())
            item.creator = creatorVal.toArray().first().toString();
        else
            item.creator = creatorVal.toString(QStringLiteral("Internet Archive"));
        item.durationSec = parseRuntimeSeconds(obj.value(QStringLiteral("runtime")).toString());
        item.sourceUri = QStringLiteral("https://archive.org/details/") + ident;
        item.thumbnailUrl = QStringLiteral("https://archive.org/services/img/") + ident;
        item.live = false;
        out.append(item);
    }
    return out;
}

QString ConnectorManager::pickArchiveMp4FromMetadata(const QString &identifier, const QByteArray &jsonBytes) {
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return QString();
    const QJsonArray files = doc.object().value(QStringLiteral("files")).toArray();

    QString bestName;
    int bestScore = -1;
    for (const QJsonValue &v : files) {
        const QJsonObject f = v.toObject();
        const QString name = f.value(QStringLiteral("name")).toString();
        const QString format = f.value(QStringLiteral("format")).toString().toLower();
        if (!name.endsWith(QStringLiteral(".mp4"), Qt::CaseInsensitive) && !format.contains(QStringLiteral("mpeg4")))
            continue;
        if (name.contains(QStringLiteral("_512kb"), Qt::CaseInsensitive))
            continue;
        int score = 10;
        if (format.contains(QStringLiteral("h.264")) || format.contains(QStringLiteral("mpeg4")))
            score += 20;
        if (name.contains(QStringLiteral("720")) || name.contains(QStringLiteral("1080")))
            score += 15;
        const qint64 sz = f.value(QStringLiteral("size")).toString().toLongLong();
        if (sz > 5 * 1024 * 1024)
            score += 5;
        if (score > bestScore) {
            bestScore = score;
            bestName = name;
        }
    }
    if (bestName.isEmpty())
        return QString();
    const QString encoded = QString::fromUtf8(QUrl::toPercentEncoding(bestName, "/"));
    return QStringLiteral("https://archive.org/download/%1/%2").arg(identifier, encoded);
}

QList<MediaItem> ConnectorManager::scanLocalFolder(const QString &dirPath, const QString &query, int limit) {
    QList<MediaItem> out;
    if (dirPath.isEmpty() || !QDir(dirPath).exists())
        return out;
    const QStringList terms = query.trimmed().toLower().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QDirIterator it(dirPath, {QStringLiteral("*.mp4"), QStringLiteral("*.mkv"), QStringLiteral("*.webm"), QStringLiteral("*.mov")},
                    QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext() && out.size() < limit) {
        const QFileInfo fi(it.next());
        const QString lowerName = fi.completeBaseName().toLower();
        bool matches = terms.isEmpty();
        for (const QString &t : terms) {
            if (lowerName.contains(t)) {
                matches = true;
                break;
            }
        }
        if (!matches)
            continue;
        MediaItem item;
        item.id = QStringLiteral("local-%1").arg(qHash(fi.absoluteFilePath()));
        item.connector = QStringLiteral("local");
        item.title = fi.completeBaseName();
        item.creator = QStringLiteral("Local Library");
        item.sourceUri = QUrl::fromLocalFile(fi.absoluteFilePath()).toString();
        item.playableUrl = item.sourceUri;
        out.append(item);
    }
    return out;
}

void ConnectorManager::searchAsync(const QString &query, const QStringList &connectors, int limitPerSource,
                                   SearchCallback cb) {
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        cb({}, QStringLiteral("Empty query"));
        return;
    }

    QStringList wanted = connectors;
    if (wanted.isEmpty()) {
        if (m_youtubeEnabled)
            wanted << QStringLiteral("youtube");
        if (m_archiveEnabled)
            wanted << QStringLiteral("archive");
        if (m_localMediaEnabled)
            wanted << QStringLiteral("local");
    }

    struct FanoutState {
        int remaining = 0;
        QList<MediaItem> ytItems;
        QList<MediaItem> iaItems;
        QList<MediaItem> localItems;
        QStringList notes;
        SearchCallback cb;
    };
    auto state = std::make_shared<FanoutState>();
    state->cb = std::move(cb);

    auto finishOne = [state]() {
        if (--state->remaining > 0)
            return;
        // Interleave results across sources so multi-source channels feel varied.
        QList<MediaItem> merged;
        const int maxLen = qMax(state->ytItems.size(), qMax(state->iaItems.size(), state->localItems.size()));
        for (int i = 0; i < maxLen; ++i) {
            if (i < state->ytItems.size())
                merged.append(state->ytItems.at(i));
            if (i < state->iaItems.size())
                merged.append(state->iaItems.at(i));
            if (i < state->localItems.size())
                merged.append(state->localItems.at(i));
        }
        state->cb(merged, state->notes.join(QStringLiteral(" · ")));
    };

    const bool useYt = wanted.contains(QStringLiteral("youtube")) && m_youtubeEnabled;
    const bool useIa = wanted.contains(QStringLiteral("archive")) && m_archiveEnabled;
    const bool useLocal = wanted.contains(QStringLiteral("local")) && m_localMediaEnabled;

    if (useLocal)
        state->localItems = scanLocalFolder(m_localMediaDir, trimmed, limitPerSource);

    const QString ytDlpBin = useYt ? QStandardPaths::findExecutable(QStringLiteral("yt-dlp")) : QString();
    if (!ytDlpBin.isEmpty())
        ++state->remaining;
    if (useIa)
        ++state->remaining;

    if (state->remaining == 0) {
        state->cb(state->localItems, state->localItems.isEmpty() ? QStringLiteral("No connectors available") : QStringLiteral("Local library"));
        return;
    }

    // 1. YouTube search via yt-dlp (zero API key, async QProcess with 15s kill timeout + `--` injection guard)
    if (!ytDlpBin.isEmpty()) {
        auto *proc = new QProcess(this);
        auto *killTimer = new QTimer(proc);
        killTimer->setSingleShot(true);
        killTimer->setInterval(15000);
        connect(killTimer, &QTimer::timeout, proc, [proc] {
            if (proc->state() != QProcess::NotRunning)
                proc->kill();
        });
        const bool isHttpUrl = trimmed.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)
                               || trimmed.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive);
        const QString searchExpr = isHttpUrl
                                       ? trimmed
                                       : QStringLiteral("ytsearch%1:%2").arg(qBound(1, limitPerSource, 12)).arg(trimmed);
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [proc, killTimer, state, finishOne](int code, QProcess::ExitStatus status) {
                    killTimer->stop();
                    const QByteArray out = proc->readAllStandardOutput();
                    proc->deleteLater();
                    if (status == QProcess::NormalExit && code == 0) {
                        state->ytItems = parseYtDlpFlatJsonLines(out);
                        if (!state->ytItems.isEmpty())
                            state->notes << QStringLiteral("YouTube (%1)").arg(state->ytItems.size());
                    }
                    finishOne();
                });
        connect(proc, &QProcess::errorOccurred, this, [proc, killTimer, finishOne](QProcess::ProcessError) {
            killTimer->stop();
            proc->deleteLater();
            finishOne();
        });
        killTimer->start();
        proc->start(ytDlpBin,
                    {QStringLiteral("--dump-json"), QStringLiteral("--flat-playlist"),
                     QStringLiteral("--no-warnings"), QStringLiteral("--ignore-errors"),
                     QStringLiteral("--playlist-end"), QString::number(qBound(1, limitPerSource, 12)),
                     QStringLiteral("--"), searchExpr});
    }

    // 2. Internet Archive open cinema JSON API (async QNetworkAccessManager)
    if (useIa) {
        QUrl url(QStringLiteral("https://archive.org/advancedsearch.php"));
        QUrlQuery q;
        QString safeQ = trimmed;
        safeQ.replace(QLatin1Char('"'), QLatin1Char(' '));
        q.addQueryItem(QStringLiteral("q"), QStringLiteral("(%1) AND mediatype:(movies)").arg(safeQ));
        q.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("identifier"));
        q.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("title"));
        q.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("creator"));
        q.addQueryItem(QStringLiteral("fl[]"), QStringLiteral("runtime"));
        q.addQueryItem(QStringLiteral("rows"), QString::number(qBound(1, limitPerSource, 10)));
        q.addQueryItem(QStringLiteral("output"), QStringLiteral("json"));
        url.setQuery(q);

        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("OmarchyTV-Desktop/0.2.0"));
        req.setTransferTimeout(8000);
        QNetworkReply *reply = m_network.get(req);
        connect(reply, &QNetworkReply::finished, this, [reply, state, finishOne] {
            const QByteArray body = reply->readAll();
            const bool ok = (reply->error() == QNetworkReply::NoError);
            reply->deleteLater();
            if (ok) {
                state->iaItems = parseArchiveSearchJson(body);
                if (!state->iaItems.isEmpty())
                    state->notes << QStringLiteral("Archive.org (%1)").arg(state->iaItems.size());
            }
            finishOne();
        });
    }
}

void ConnectorManager::resolvePlayableUrlAsync(const MediaItem &item, ResolveCallback cb) {
    if (!item.playableUrl.isEmpty()
        && (item.playableUrl.startsWith(QStringLiteral("file://"))
            || item.connector == QStringLiteral("iptv")
            || item.connector == QStringLiteral("local"))) {
        cb(true, QUrl(item.playableUrl), {});
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (auto it = m_urlCache.constFind(item.sourceUri); it != m_urlCache.constEnd() && it->expiresAtMs > now) {
        cb(true, it->url, {});
        return;
    }

    // YouTube just-in-time single-stream resolution via yt-dlp (video+audio muxed for QtMultimedia)
    if (item.connector == QStringLiteral("youtube") || item.sourceUri.contains(QStringLiteral("youtube.com"))
        || item.sourceUri.contains(QStringLiteral("youtu.be"))) {
        if (!item.sourceUri.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)
            && !item.sourceUri.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)) {
            cb(false, {}, QStringLiteral("Invalid YouTube source URI"));
            return;
        }
        const QString ytDlpBin = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
        if (ytDlpBin.isEmpty()) {
            cb(false, {}, QStringLiteral("yt-dlp not installed"));
            return;
        }
        auto *proc = new QProcess(this);
        auto *killTimer = new QTimer(proc);
        killTimer->setSingleShot(true);
        killTimer->setInterval(15000);
        connect(killTimer, &QTimer::timeout, proc, [proc] {
            if (proc->state() != QProcess::NotRunning)
                proc->kill();
        });
        const QString fmt = QStringLiteral("best[ext=mp4][height<=%1]/best[height<=%1]/best").arg(m_maxResolution);
        const QString key = item.sourceUri;
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, proc, killTimer, key, cb](int code, QProcess::ExitStatus status) {
                    killTimer->stop();
                    const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
                    const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                    proc->deleteLater();
                    const QString firstLine = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts).value(0).trimmed();
                    if (status == QProcess::NormalExit && code == 0 && firstLine.startsWith(QStringLiteral("http"))) {
                        const QUrl resolved(firstLine);
                        m_urlCache.insert(key, {resolved, QDateTime::currentMSecsSinceEpoch() + 25 * 60 * 1000});
                        cb(true, resolved, {});
                    } else {
                        cb(false, {}, err.isEmpty() ? QStringLiteral("Could not resolve YouTube stream") : err.left(180));
                    }
                });
        connect(proc, &QProcess::errorOccurred, this, [proc, killTimer, cb](QProcess::ProcessError) {
            killTimer->stop();
            proc->deleteLater();
            cb(false, {}, QStringLiteral("yt-dlp process failed"));
        });
        killTimer->start();
        proc->start(ytDlpBin, {QStringLiteral("-g"), QStringLiteral("--no-warnings"),
                               QStringLiteral("-f"), fmt, QStringLiteral("--"), item.sourceUri});
        return;
    }

    // Internet Archive metadata -> direct MP4 resolution
    if (item.connector == QStringLiteral("archive") || item.sourceUri.contains(QStringLiteral("archive.org/details/"))) {
        const QString marker = QStringLiteral("/details/");
        const qsizetype idx = item.sourceUri.indexOf(marker);
        const QString ident = idx >= 0 ? item.sourceUri.mid(idx + marker.size()).section(QLatin1Char('/'), 0, 0) : item.id.mid(3);
        QNetworkRequest req{QUrl(QStringLiteral("https://archive.org/metadata/") + ident)};
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("OmarchyTV-Desktop/0.2.0"));
        req.setTransferTimeout(8000);
        QNetworkReply *reply = m_network.get(req);
        const QString key = item.sourceUri;
        connect(reply, &QNetworkReply::finished, this, [this, reply, ident, key, cb] {
            const QByteArray body = reply->readAll();
            const bool ok = (reply->error() == QNetworkReply::NoError);
            reply->deleteLater();
            if (!ok) {
                cb(false, {}, QStringLiteral("Could not fetch Internet Archive metadata"));
                return;
            }
            const QString mp4 = pickArchiveMp4FromMetadata(ident, body);
            if (mp4.isEmpty()) {
                cb(false, {}, QStringLiteral("No playable MP4 found in Archive item"));
                return;
            }
            const QUrl resolved(mp4);
            m_urlCache.insert(key, {resolved, QDateTime::currentMSecsSinceEpoch() + 60 * 60 * 1000});
            cb(true, resolved, {});
        });
        return;
    }

    if (!item.sourceUri.isEmpty())
        cb(true, QUrl(item.sourceUri), {});
    else
        cb(false, {}, QStringLiteral("Item has no stream URL"));
}

void ConnectorManager::probeStreamAsync(const QString &url, ProbeCallback cb) {
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("OmarchyTV-Desktop/0.2.0"));
    req.setTransferTimeout(5000);
    QNetworkReply *reply = m_network.head(req);
    connect(reply, &QNetworkReply::finished, this, [reply, cb] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString ct = reply->header(QNetworkRequest::ContentTypeHeader).toString();
        const bool ok = (reply->error() == QNetworkReply::NoError && status >= 200 && status < 400);
        reply->deleteLater();
        cb(ok, status, ct);
    });
}
