#include "backend.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

constexpr const char *kDefaultOrigin = "https://www.musicvideochannel.ai";
constexpr const char *kSessionPath = "/api/omarchy/v1/session";
constexpr const char *kUserAgent = "OmarchyTV-Desktop/0.1.0";
constexpr int kRequestTimeoutMs = 8000;
constexpr qint64 kRebootstrapCooldownMs = 60000;

bool isLoopbackHttp(const QString &url) {
    static const QRegularExpression re("^http://(127\\.0\\.0\\.1|localhost)(:\\d+)?(/.*)?$",
                                       QRegularExpression::CaseInsensitiveOption);
    return re.match(url).hasMatch();
}

bool isSafeStreamUrl(const QString &url) {
    if (url.isEmpty() || url.contains(' ') || url.contains('\n') || url.contains('\r'))
        return false;
    return url.startsWith("https://", Qt::CaseInsensitive) || isLoopbackHttp(url);
}

QString randomHex32() {
    QByteArray bytes(16, Qt::Uninitialized);
    for (int i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>(QRandomGenerator::system()->generate() & 0xff);
    return QString::fromLatin1(bytes.toHex());
}

} // namespace

Backend::Backend(const QString &configDir, QObject *parent)
    : QObject(parent),
      m_configDir(configDir.isEmpty()
                      ? QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/omarchytv-desktop"
                      : configDir) {
    m_tvId = loadOrCreateTvId();
    loadConfig();
    if (m_mvcOrigin.isEmpty()) {
        const QString envOrigin = qEnvironmentVariable("OMARCHYTV_MVC_ORIGIN").trimmed();
        if (!envOrigin.isEmpty())
            m_mvcOrigin = resolveOrigin(envOrigin);
    }
    rebuildChannels();
    for (const QString &url : m_playlistUrls)
        fetchM3uUrl(url);
}

QString Backend::defaultMvcOrigin() {
    return QString::fromLatin1(kDefaultOrigin);
}

QString Backend::resolveOrigin(const QString &overrideOrigin) {
    QString s = overrideOrigin.trimmed();
    while (s.endsWith('/'))
        s.chop(1);
    if (s.isEmpty() || s.contains(' ') || s.contains('\n') || s.contains('\r'))
        return defaultMvcOrigin();
    if (s.startsWith("https://", Qt::CaseInsensitive) && s.size() > 8)
        return s;
    static const QRegularExpression loopback("^http://(127\\.0\\.0\\.1|localhost)(:\\d+)?$",
                                             QRegularExpression::CaseInsensitiveOption);
    if (loopback.match(s).hasMatch())
        return s;
    return defaultMvcOrigin();
}

SessionResult Backend::parseSessionResponse(const QByteArray &jsonBytes) {
    SessionResult out;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        out.error = QStringLiteral("Invalid session JSON");
        return out;
    }
    const QJsonObject obj = doc.object();
    out.mode = obj.value("mode").toString("hls");
    out.streamUrl = obj.value("streamUrl").toString().trimmed();
    out.webFallbackUrl = obj.value("webFallbackUrl").toString().trimmed();
    const QJsonObject ch = obj.value("channel").toObject();
    out.channelName = ch.value("name").toString().trimmed();
    if (out.channelName.isEmpty())
        out.channelName = QStringLiteral("The AI Music Video Channel");

    if (out.mode == "webapp") {
        if (!isSafeStreamUrl(out.webFallbackUrl)) {
            out.error = QStringLiteral("Invalid web fallback URL");
            return out;
        }
        out.ok = true;
        return out;
    }
    if (!isSafeStreamUrl(out.streamUrl)) {
        out.error = QStringLiteral("Invalid HLS stream URL");
        return out;
    }
    out.ok = true;
    return out;
}

QList<ChannelEntry> Backend::parseM3u(const QString &m3uText) {
    QList<ChannelEntry> out;
    const QStringList lines = m3uText.split(QRegularExpression("\\r?\\n"));
    QString pendingTitle;
    QString pendingGroup;
    static const QRegularExpression groupRe("group-title=\"([^\"]*)\"");
    static const QRegularExpression tvgNameRe("tvg-name=\"([^\"]*)\"");

    for (const QString &raw : lines) {
        if (out.size() >= 2000)
            break;
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith("#EXTINF")) {
            const qsizetype comma = line.indexOf(',');
            const QString attrs = comma >= 0 ? line.left(comma) : line;
            const QString after = comma >= 0 ? line.mid(comma + 1).trimmed() : QString();
            const QRegularExpressionMatch gm = groupRe.match(attrs);
            const QRegularExpressionMatch tm = tvgNameRe.match(attrs);
            pendingGroup = gm.hasMatch() ? gm.captured(1).trimmed() : QStringLiteral("IPTV");
            pendingTitle = !after.isEmpty() ? after : (tm.hasMatch() ? tm.captured(1).trimmed() : QString());
        } else if (!line.startsWith('#')) {
            if (line.startsWith("https://", Qt::CaseInsensitive) || line.startsWith("http://", Qt::CaseInsensitive)) {
                ChannelEntry entry;
                entry.id = QStringLiteral("m3u-%1").arg(out.size());
                entry.title = pendingTitle.isEmpty() ? line : pendingTitle;
                entry.subtitle = QUrl(line).host();
                entry.category = pendingGroup.isEmpty() ? QStringLiteral("IPTV") : pendingGroup;
                entry.badge = QStringLiteral("M3U");
                entry.url = line;
                entry.kind = QStringLiteral("m3u");
                entry.live = true;
                out.append(entry);
            }
            pendingTitle.clear();
            pendingGroup.clear();
        }
    }
    return out;
}

QVariantList Backend::channels() const {
    QVariantList list;
    list.reserve(m_channels.size());
    for (const ChannelEntry &c : m_channels) {
        QVariantMap map;
        map.insert("id", c.id);
        map.insert("title", c.title);
        map.insert("subtitle", c.subtitle);
        map.insert("category", c.category);
        map.insert("badge", c.badge);
        map.insert("url", c.url);
        map.insert("kind", c.kind);
        map.insert("live", c.live);
        list.append(map);
    }
    return list;
}

QString Backend::currentTitle() const {
    return (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
               ? m_channels.at(m_currentIndex).title
               : QString();
}

QString Backend::currentSubtitle() const {
    return (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
               ? m_channels.at(m_currentIndex).subtitle
               : QString();
}

QString Backend::currentCategory() const {
    return (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
               ? m_channels.at(m_currentIndex).category
               : QString();
}

bool Backend::currentLive() const {
    return (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
               ? m_channels.at(m_currentIndex).live
               : false;
}

void Backend::setMusicVideoChannelEnabled(bool enabled) {
    if (m_mvcEnabled == enabled)
        return;
    m_mvcEnabled = enabled;
    saveConfig();
    rebuildChannels();
    emit settingsChanged();
}

void Backend::setMvcOrigin(const QString &origin) {
    const QString cleaned = origin.trimmed().isEmpty() ? QString() : resolveOrigin(origin);
    if (m_mvcOrigin == cleaned)
        return;
    m_mvcOrigin = cleaned;
    saveConfig();
    emit settingsChanged();
}

void Backend::rebuildChannels() {
    const QString previousId = (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
                                   ? m_channels.at(m_currentIndex).id
                                   : QString();
    m_channels.clear();

    if (m_mvcEnabled) {
        ChannelEntry mvc;
        mvc.id = QStringLiteral("mvc-live");
        mvc.title = QStringLiteral("The AI Music Video Channel");
        mvc.subtitle = QStringLiteral("24/7 AI Music Videos · musicvideochannel.ai");
        mvc.category = QStringLiteral("Live Channel");
        mvc.badge = QStringLiteral("LIVE");
        mvc.kind = QStringLiteral("mvc");
        mvc.live = true;
        m_channels.append(mvc);
    }

    for (const ChannelEntry &c : m_m3uChannels)
        m_channels.append(c);

    // Legal Blender open-cinema demo streams (same CC-BY catalog as OmarchyTV Cinemarchy).
    ChannelEntry bbb;
    bbb.id = QStringLiteral("open-bbb");
    bbb.title = QStringLiteral("Big Buck Bunny");
    bbb.subtitle = QStringLiteral("Blender Foundation · CC-BY");
    bbb.category = QStringLiteral("Open Cinema");
    bbb.badge = QStringLiteral("OPEN");
    bbb.url = QStringLiteral("https://archive.org/download/BigBuckBunny_124/Content/big_buck_bunny_720p_surround.mp4");
    bbb.kind = QStringLiteral("open");
    bbb.live = false;
    m_channels.append(bbb);

    ChannelEntry tos;
    tos.id = QStringLiteral("open-tos");
    tos.title = QStringLiteral("Tears of Steel");
    tos.subtitle = QStringLiteral("Blender Foundation · CC-BY");
    tos.category = QStringLiteral("Open Cinema");
    tos.badge = QStringLiteral("OPEN");
    tos.url = QStringLiteral("https://download.blender.org/demo/movies/ToS/tears_of_steel_720p.mov");
    tos.kind = QStringLiteral("open");
    tos.live = false;
    m_channels.append(tos);

    int newIndex = -1;
    if (!previousId.isEmpty()) {
        for (int i = 0; i < m_channels.size(); ++i) {
            if (m_channels.at(i).id == previousId) {
                newIndex = i;
                break;
            }
        }
    }
    if (newIndex != m_currentIndex) {
        m_currentIndex = newIndex;
        emit currentChannelChanged();
    }
    emit channelsChanged();
}

void Backend::tuneChannel(int index) {
    if (index < 0 || index >= m_channels.size())
        return;

    m_currentIndex = index;
    m_playbackRequested = true;
    m_errorText.clear();
    emit currentChannelChanged();

    const ChannelEntry &ch = m_channels.at(index);
    if (ch.kind == "mvc") {
        bootstrapMvcSession(index, false);
        return;
    }

    ++m_requestGen;
    m_loading = false;
    m_statusText = ch.title;
    m_activeStreamUrl = QUrl(ch.url);
    emit statusChanged();
    emit streamChanged();
}

void Backend::nextChannel() {
    if (m_channels.isEmpty())
        return;
    const int next = (m_currentIndex + 1) % m_channels.size();
    tuneChannel(next);
}

void Backend::previousChannel() {
    if (m_channels.isEmpty())
        return;
    const int prev = m_currentIndex <= 0 ? m_channels.size() - 1 : m_currentIndex - 1;
    tuneChannel(prev);
}

void Backend::reloadCurrent() {
    if (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
        tuneChannel(m_currentIndex);
}

void Backend::stopPlayback() {
    ++m_requestGen;
    m_loading = false;
    m_activeStreamUrl = QUrl();
    m_statusText.clear();
    m_errorText.clear();
    emit statusChanged();
    emit streamChanged();
}

void Backend::reportPlaybackError(const QString &detail) {
    if (m_currentIndex >= 0 && m_currentIndex < m_channels.size()
        && m_channels.at(m_currentIndex).kind == "mvc"
        && (!m_hasBootstrapped || m_lastBootstrapTimer.elapsed() >= kRebootstrapCooldownMs)) {
        bootstrapMvcSession(m_currentIndex, true);
        return;
    }
    m_loading = false;
    m_errorText = detail.isEmpty() ? tr("Playback error") : detail;
    emit statusChanged();
}

void Backend::bootstrapMvcSession(int targetIndex, bool isRetry) {
    const int gen = ++m_requestGen;
    m_loading = true;
    m_errorText.clear();
    m_statusText = isRetry ? tr("Refreshing session...") : tr("Connecting to channel...");
    m_hasBootstrapped = true;
    m_lastBootstrapTimer.restart();
    emit statusChanged();
    emit streamChanged();

    const QString origin = resolveOrigin(m_mvcOrigin);
    const QUrl endpoint(origin + QString::fromLatin1(kSessionPath));
    QNetworkRequest req(endpoint);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json; charset=utf-8"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(kRequestTimeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);

    QJsonObject payload;
    payload.insert("tvId", m_tvId);
    payload.insert("platform", QStringLiteral("omarchy-linux"));
    payload.insert("appVersion", QStringLiteral("0.1.0"));

    QNetworkReply *reply = m_network.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, targetIndex] {
        reply->deleteLater();
        if (gen != m_requestGen || targetIndex != m_currentIndex)
            return;

        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || httpStatus < 200 || httpStatus >= 300) {
            m_loading = false;
            m_errorText = httpStatus > 0
                              ? tr("Session refused (HTTP %1)").arg(httpStatus)
                              : tr("Unable to reach channel server");
            emit statusChanged();
            return;
        }

        const SessionResult parsed = parseSessionResponse(body);
        if (!parsed.ok || parsed.streamUrl.isEmpty()) {
            m_loading = false;
            m_errorText = parsed.error.isEmpty() ? tr("Invalid stream session") : parsed.error;
            emit statusChanged();
            return;
        }

        m_loading = false;
        m_errorText.clear();
        m_statusText = parsed.channelName;
        m_activeStreamUrl = QUrl(parsed.streamUrl);
        emit statusChanged();
        emit streamChanged();
    });
}

void Backend::addM3uPlaylist(const QString &urlOrPath) {
    const QString trimmed = urlOrPath.trimmed();
    if (trimmed.isEmpty())
        return;

    if (trimmed.startsWith("http://", Qt::CaseInsensitive) || trimmed.startsWith("https://", Qt::CaseInsensitive)) {
        if (!m_playlistUrls.contains(trimmed)) {
            m_playlistUrls.append(trimmed);
            saveConfig();
        }
        fetchM3uUrl(trimmed);
        return;
    }

    QFile file(trimmed);
    if (!file.open(QIODevice::ReadOnly)) {
        m_errorText = tr("Could not open playlist file");
        emit statusChanged();
        return;
    }
    const QList<ChannelEntry> parsed = parseM3u(QString::fromUtf8(file.read(2 * 1024 * 1024)));
    for (const ChannelEntry &entry : parsed)
        m_m3uChannels.append(entry);
    rebuildChannels();
}

void Backend::fetchM3uUrl(const QString &url) {
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    req.setTransferTimeout(kRequestTimeoutMs);
    QNetworkReply *reply = m_network.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_errorText = tr("Could not load M3U playlist");
            emit statusChanged();
            return;
        }
        const QList<ChannelEntry> parsed = parseM3u(QString::fromUtf8(reply->read(2 * 1024 * 1024)));
        for (const ChannelEntry &entry : parsed)
            m_m3uChannels.append(entry);
        rebuildChannels();
    });
}

void Backend::clearCustomPlaylists() {
    m_playlistUrls.clear();
    m_m3uChannels.clear();
    saveConfig();
    rebuildChannels();
}

QString Backend::loadOrCreateTvId() const {
    QDir().mkpath(m_configDir);
    const QString path = m_configDir + "/device.json";
    QFile in(path);
    if (in.open(QIODevice::ReadOnly)) {
        const QJsonObject obj = QJsonDocument::fromJson(in.readAll()).object();
        const QString existing = obj.value("tvId").toString();
        static const QRegularExpression hexRe("^[0-9a-f]{32}$");
        if (hexRe.match(existing).hasMatch())
            return existing;
    }

    const QString created = randomHex32();
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    if (out.open(QIODevice::WriteOnly)) {
        QJsonObject obj;
        obj.insert("tvId", created);
        out.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        out.commit();
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    return created;
}

void Backend::loadConfig() {
    const QString path = m_configDir + "/config.json";
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly))
        return;
    const QJsonObject obj = QJsonDocument::fromJson(in.readAll()).object();
    if (obj.contains("musicVideoChannelEnabled"))
        m_mvcEnabled = obj.value("musicVideoChannelEnabled").toBool(true);
    if (obj.contains("mvcOrigin"))
        m_mvcOrigin = obj.value("mvcOrigin").toString().trimmed();
    const QJsonArray arr = obj.value("playlists").toArray();
    for (const QJsonValue &v : arr) {
        const QString u = v.toString().trimmed();
        if (!u.isEmpty())
            m_playlistUrls.append(u);
    }
}

void Backend::saveConfig() const {
    QDir().mkpath(m_configDir);
    QSaveFile out(m_configDir + "/config.json");
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly))
        return;
    QJsonObject obj;
    obj.insert("musicVideoChannelEnabled", m_mvcEnabled);
    obj.insert("mvcOrigin", m_mvcOrigin);
    QJsonArray arr;
    for (const QString &u : m_playlistUrls)
        arr.append(u);
    obj.insert("playlists", arr);
    out.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    out.commit();
}
