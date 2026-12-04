#include "backend.h"

#include <QDateTime>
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
constexpr const char *kUserAgent = "OmarchyTV-Desktop/0.2.0";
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

QString slugifyId(const QString &title) {
    QString slug = title.toLower().trimmed();
    static const QRegularExpression nonAlnum(QStringLiteral("[^a-z0-9]+"));
    slug.replace(nonAlnum, QStringLiteral("-"));
    while (slug.startsWith(QLatin1Char('-')))
        slug.remove(0, 1);
    while (slug.endsWith(QLatin1Char('-')))
        slug.chop(1);
    if (slug.isEmpty())
        slug = QStringLiteral("channel");
    return QStringLiteral("smart-") + slug.left(36);
}

} // namespace

Backend::Backend(const QString &configDir, QObject *parent)
    : QObject(parent),
      m_configDir(configDir.isEmpty()
                      ? QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/omarchytv-desktop"
                      : configDir) {
    m_filterModel.setSourceModel(&m_channelModel);
    m_tvId = loadOrCreateTvId();
    loadConfig();
    loadSmartChannels();
    loadWatchHistory();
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
    QString pendingLogo;
    static const QRegularExpression groupRe("group-title=\"([^\"]*)\"");
    static const QRegularExpression tvgNameRe("tvg-name=\"([^\"]*)\"");
    static const QRegularExpression tvgLogoRe("tvg-logo=\"([^\"]*)\"");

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
            const QRegularExpressionMatch lm = tvgLogoRe.match(attrs);
            pendingGroup = gm.hasMatch() ? gm.captured(1).trimmed() : QStringLiteral("IPTV");
            pendingTitle = !after.isEmpty() ? after : (tm.hasMatch() ? tm.captured(1).trimmed() : QString());
            pendingLogo = lm.hasMatch() ? lm.captured(1).trimmed() : QString();
        } else if (!line.startsWith('#')) {
            if (line.startsWith("https://", Qt::CaseInsensitive) || line.startsWith("http://", Qt::CaseInsensitive)) {
                ChannelEntry entry;
                entry.id = QStringLiteral("m3u-%1").arg(out.size());
                entry.title = pendingTitle.isEmpty() ? line : pendingTitle;
                entry.subtitle = QUrl(line).host();
                entry.category = pendingGroup.isEmpty() ? QStringLiteral("IPTV") : pendingGroup;
                entry.badge = QStringLiteral("M3U");
                entry.logoUrl = pendingLogo;
                entry.url = line;
                entry.kind = QStringLiteral("m3u");
                entry.live = true;
                out.append(entry);
            }
            pendingTitle.clear();
            pendingGroup.clear();
            pendingLogo.clear();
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
        map.insert("logoUrl", c.logoUrl);
        map.insert("url", c.url);
        map.insert("kind", c.kind);
        map.insert("live", c.live);
        map.insert("favorite", c.favorite);
        list.append(map);
    }
    return list;
}

QString Backend::currentChannelId() const {
    return (m_currentIndex >= 0 && m_currentIndex < m_channels.size()) ? m_channels.at(m_currentIndex).id : QString();
}

QString Backend::currentTitle() const {
    if (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
        return m_channels.at(m_currentIndex).title;
    return m_adHocTitle;
}

QString Backend::currentSubtitle() const {
    if (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
        return m_channels.at(m_currentIndex).subtitle;
    return m_adHocSubtitle;
}

QString Backend::currentCategory() const {
    if (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
        return m_channels.at(m_currentIndex).category;
    return m_adHocTitle.isEmpty() ? QString() : QStringLiteral("Bezz Pick");
}

QString Backend::currentBadge() const {
    if (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
        return m_channels.at(m_currentIndex).badge;
    return m_adHocTitle.isEmpty() ? QString() : QStringLiteral("BEZZ");
}

bool Backend::currentLive() const {
    return (m_currentIndex >= 0 && m_currentIndex < m_channels.size()) ? m_channels.at(m_currentIndex).live : false;
}

bool Backend::currentFavorite() const {
    const QString id = currentChannelId();
    return !id.isEmpty() && m_favorites.contains(id);
}

bool Backend::currentIsSmart() const {
    return (m_currentIndex >= 0 && m_currentIndex < m_channels.size())
           && m_channels.at(m_currentIndex).kind == QStringLiteral("smart");
}

QString Backend::currentSmartTrackTitle() const {
    const QString id = currentChannelId();
    for (const SmartChannel &sc : m_smartChannels) {
        if (sc.id == id && !sc.items.isEmpty()) {
            const int idx = qBound(0, sc.cursor, static_cast<int>(sc.items.size()) - 1);
            return sc.items.at(idx).title;
        }
    }
    return QString();
}

QString Backend::currentSmartTrackPosition() const {
    const QString id = currentChannelId();
    for (const SmartChannel &sc : m_smartChannels) {
        if (sc.id == id && !sc.items.isEmpty()) {
            const int idx = qBound(0, sc.cursor, static_cast<int>(sc.items.size()) - 1);
            return QStringLiteral("%1/%2").arg(idx + 1).arg(sc.items.size());
        }
    }
    return QString();
}

void Backend::setPlaying(bool playing) {
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit playbackStateChanged();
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
    showToast(cleaned.isEmpty() ? tr("Using default channel server") : tr("Server override saved"));
}

void Backend::setAmbientMode(bool enabled) {
    if (m_ambientMode == enabled)
        return;
    m_ambientMode = enabled;
    saveConfig();
    emit settingsChanged();
    showToast(enabled ? tr("Ambient glow on") : tr("Ambient glow off"));
}

void Backend::setAutoHideHud(bool enabled) {
    if (m_autoHideHud == enabled)
        return;
    m_autoHideHud = enabled;
    saveConfig();
    emit settingsChanged();
}

void Backend::setVolume(double volume) {
    const double clamped = qBound(0.0, volume, 1.0);
    if (qFuzzyCompare(m_volume + 1.0, clamped + 1.0))
        return;
    m_volume = clamped;
    saveConfig();
    emit audioChanged();
}

void Backend::setMuted(bool muted) {
    if (m_muted == muted)
        return;
    m_muted = muted;
    emit audioChanged();
}

QString Backend::saveSmartChannel(SmartChannel channel) {
    if (channel.id.trimmed().isEmpty())
        channel.id = slugifyId(channel.title);
    if (channel.updatedAt.isEmpty())
        channel.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    if (channel.subtitle.isEmpty())
        channel.subtitle = tr("Smart channel by Bezz · %Ln items", "", static_cast<int>(channel.items.size()));

    bool replaced = false;
    for (int i = 0; i < m_smartChannels.size(); ++i) {
        if (m_smartChannels[i].id == channel.id) {
            m_smartChannels[i] = channel;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        m_smartChannels.prepend(channel);

    saveSmartChannels();
    rebuildChannels();
    emit smartTrackChanged();
    showToast(tr("Saved smart channel: %1").arg(channel.title), QStringLiteral("success"));
    return channel.id;
}

bool Backend::removeSmartChannel(const QString &channelId) {
    for (int i = 0; i < m_smartChannels.size(); ++i) {
        if (m_smartChannels[i].id == channelId) {
            m_smartChannels.removeAt(i);
            saveSmartChannels();
            rebuildChannels();
            showToast(tr("Removed smart channel"));
            return true;
        }
    }
    return false;
}

void Backend::appendItemsToSmartChannel(const QString &channelId, const QList<MediaItem> &items) {
    for (SmartChannel &sc : m_smartChannels) {
        if (sc.id == channelId) {
            for (const MediaItem &item : items)
                sc.items.append(item);
            sc.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            saveSmartChannels();
            rebuildChannels();
            emit smartTrackChanged();
            return;
        }
    }
}

void Backend::playAdHocMediaItem(const MediaItem &item) {
    const int gen = ++m_requestGen;
    m_currentIndex = -1;
    m_adHocTitle = item.title;
    m_adHocSubtitle = item.creator;
    m_playbackRequested = true;
    m_errorText.clear();
    emit currentChannelChanged();
    emit smartTrackChanged();
    resolveAndPlayItem(item, gen, QStringLiteral("Bezz · ") + item.connector.toUpper());
}

void Backend::rebuildChannels() {
    const QString previousId = currentChannelId();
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
        mvc.favorite = m_favorites.contains(mvc.id);
        m_channels.append(mvc);
    }

    for (const SmartChannel &sc : m_smartChannels) {
        ChannelEntry entry;
        entry.id = sc.id;
        entry.title = sc.title;
        entry.subtitle = sc.subtitle.isEmpty()
                             ? QStringLiteral("Bezz Smart Channel · %1 items").arg(sc.items.size())
                             : sc.subtitle;
        entry.category = QStringLiteral("Smart Channel");
        entry.badge = QStringLiteral("BEZZ");
        entry.kind = QStringLiteral("smart");
        entry.live = false;
        entry.favorite = m_favorites.contains(sc.id);
        m_channels.append(entry);
    }

    for (ChannelEntry c : m_m3uChannels) {
        c.favorite = m_favorites.contains(c.id);
        m_channels.append(c);
    }

    ChannelEntry bbb;
    bbb.id = QStringLiteral("open-bbb");
    bbb.title = QStringLiteral("Big Buck Bunny");
    bbb.subtitle = QStringLiteral("Blender Foundation · CC-BY");
    bbb.category = QStringLiteral("Open Cinema");
    bbb.badge = QStringLiteral("OPEN");
    bbb.url = QStringLiteral("https://archive.org/download/BigBuckBunny_124/Content/big_buck_bunny_720p_surround.mp4");
    bbb.kind = QStringLiteral("open");
    bbb.live = false;
    bbb.favorite = m_favorites.contains(bbb.id);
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
    tos.favorite = m_favorites.contains(tos.id);
    m_channels.append(tos);

    m_channelModel.setChannels(m_channels);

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

void Backend::tuneChannel(int index, bool fromAgent) {
    if (index < 0 || index >= m_channels.size())
        return;

    if (!fromAgent)
        emit operatorManualAction();

    m_currentIndex = index;
    m_adHocTitle.clear();
    m_adHocSubtitle.clear();
    m_playbackRequested = true;
    m_errorText.clear();
    m_videoResolution.clear();
    m_videoCodec.clear();
    m_audioCodec.clear();
    m_bufferProgress = 0.0;
    emit currentChannelChanged();
    emit smartTrackChanged();
    emit telemetryChanged();

    const ChannelEntry &ch = m_channels.at(index);
    if (ch.kind == QStringLiteral("mvc")) {
        bootstrapMvcSession(index, false);
        return;
    }
    if (ch.kind == QStringLiteral("smart")) {
        tuneSmartChannelIndex(index);
        return;
    }

    ++m_requestGen;
    m_loading = false;
    m_statusText = ch.title;
    m_sessionOriginActive = QUrl(ch.url).host();
    m_sessionMode = ch.kind == QStringLiteral("m3u") ? QStringLiteral("M3U / HLS") : QStringLiteral("Direct MP4/MOV");
    m_activeStreamUrl = QUrl(ch.url);
    emit statusChanged();
    emit telemetryChanged();
    emit streamChanged();
}

bool Backend::tuneChannelById(const QString &channelId, bool fromAgent) {
    const QString target = channelId.trimmed();
    for (int i = 0; i < m_channels.size(); ++i) {
        if (m_channels.at(i).id == target) {
            tuneChannel(i, fromAgent);
            return true;
        }
    }
    return false;
}

void Backend::tuneSmartChannelIndex(int targetIndex) {
    const QString id = m_channels.at(targetIndex).id;
    for (SmartChannel &sc : m_smartChannels) {
        if (sc.id != id)
            continue;
        if (sc.items.isEmpty()) {
            m_loading = false;
            m_errorText = tr("Smart channel has no playable items yet");
            emit statusChanged();
            return;
        }
        sc.cursor = qBound(0, sc.cursor, static_cast<int>(sc.items.size()) - 1);
        const MediaItem item = sc.items.at(sc.cursor);
        const int gen = ++m_requestGen;
        emit smartTrackChanged();
        resolveAndPlayItem(item, gen, QStringLiteral("Bezz Smart · ") + item.connector.toUpper());
        prefetchNextSmartItem(sc);
        return;
    }
}

void Backend::resolveAndPlayItem(const MediaItem &item, int gen, const QString &sessionLabel) {
    m_loading = true;
    m_errorText.clear();
    m_statusText = tr("Resolving %1...").arg(item.title);
    m_sessionOriginActive = QUrl(item.sourceUri).host();
    m_sessionMode = sessionLabel;
    emit statusChanged();
    emit telemetryChanged();
    emit streamChanged();

    m_connectors.resolvePlayableUrlAsync(item, [this, gen, item](bool ok, const QUrl &url, const QString &err) {
        if (gen != m_requestGen)
            return;
        if (!ok || !url.isValid()) {
            m_loading = false;
            m_errorText = err.isEmpty() ? tr("Could not resolve media stream") : err;
            emit statusChanged();
            return;
        }
        m_loading = false;
        m_errorText.clear();
        m_statusText = item.title;
        m_activeStreamUrl = url;
        recordWatchHistory(item.id);
        emit statusChanged();
        emit streamChanged();
    });
}

void Backend::prefetchNextSmartItem(const SmartChannel &sc) {
    if (sc.items.size() < 2)
        return;
    const int nextIdx = (sc.cursor + 1) % static_cast<int>(sc.items.size());
    m_connectors.resolvePlayableUrlAsync(sc.items.at(nextIdx), [](bool, const QUrl &, const QString &) {});
}

void Backend::skipSmartTrack() {
    if (!currentIsSmart())
        return;
    const QString id = currentChannelId();
    for (SmartChannel &sc : m_smartChannels) {
        if (sc.id == id && !sc.items.isEmpty()) {
            sc.cursor = (sc.cursor + 1) % static_cast<int>(sc.items.size());
            saveSmartChannels();
            tuneSmartChannelIndex(m_currentIndex);
            showToast(tr("Up next: %1").arg(sc.items.at(sc.cursor).title));
            return;
        }
    }
}

void Backend::previousSmartTrack() {
    if (!currentIsSmart())
        return;
    const QString id = currentChannelId();
    for (SmartChannel &sc : m_smartChannels) {
        if (sc.id == id && !sc.items.isEmpty()) {
            sc.cursor = sc.cursor <= 0 ? static_cast<int>(sc.items.size()) - 1 : sc.cursor - 1;
            saveSmartChannels();
            tuneSmartChannelIndex(m_currentIndex);
            return;
        }
    }
}

void Backend::handleMediaEnded() {
    if (currentIsSmart())
        skipSmartTrack();
}

void Backend::toggleFavorite(const QString &channelId) {
    const QString id = channelId.trimmed();
    if (id.isEmpty())
        return;
    bool added = false;
    if (m_favorites.contains(id)) {
        m_favorites.remove(id);
    } else {
        m_favorites.insert(id);
        added = true;
    }
    for (ChannelEntry &c : m_channels) {
        if (c.id == id)
            c.favorite = added;
    }
    m_channelModel.setFavorites(m_favorites);
    saveConfig();
    emit favoritesChanged();
    emit channelsChanged();
    if (id == currentChannelId())
        emit currentChannelChanged();
    showToast(added ? tr("Added to favorites") : tr("Removed from favorites"));
}

bool Backend::isFavorite(const QString &channelId) const {
    return m_favorites.contains(channelId);
}

void Backend::nextChannel() {
    if (m_channels.isEmpty())
        return;
    const int next = (m_currentIndex + 1) % static_cast<int>(m_channels.size());
    tuneChannel(next);
}

void Backend::previousChannel() {
    if (m_channels.isEmpty())
        return;
    const int prev = m_currentIndex <= 0 ? static_cast<int>(m_channels.size()) - 1 : m_currentIndex - 1;
    tuneChannel(prev);
}

void Backend::reloadCurrent() {
    if (m_currentIndex >= 0 && m_currentIndex < m_channels.size()) {
        showToast(tr("Reloading stream..."));
        tuneChannel(m_currentIndex);
    }
}

void Backend::stopPlayback() {
    ++m_requestGen;
    m_loading = false;
    m_playing = false;
    m_activeStreamUrl = QUrl();
    m_statusText.clear();
    m_errorText.clear();
    emit playbackStateChanged();
    emit statusChanged();
    emit streamChanged();
}

void Backend::reportPlaybackError(const QString &detail) {
    if (m_currentIndex >= 0 && m_currentIndex < m_channels.size()
        && m_channels.at(m_currentIndex).kind == QStringLiteral("mvc")
        && (!m_hasBootstrapped || m_lastBootstrapTimer.elapsed() >= kRebootstrapCooldownMs)) {
        bootstrapMvcSession(m_currentIndex, true);
        return;
    }
    m_loading = false;
    m_playing = false;
    m_errorText = detail.isEmpty() ? tr("Playback error") : detail;
    emit playbackStateChanged();
    emit statusChanged();
}

void Backend::updateMediaTelemetry(const QString &resolution, const QString &videoCodec,
                                   const QString &audioCodec, double bufferProgress) {
    bool changed = false;
    if (!resolution.isEmpty() && m_videoResolution != resolution) {
        m_videoResolution = resolution;
        changed = true;
    }
    if (!videoCodec.isEmpty() && m_videoCodec != videoCodec) {
        m_videoCodec = videoCodec;
        changed = true;
    }
    if (!audioCodec.isEmpty() && m_audioCodec != audioCodec) {
        m_audioCodec = audioCodec;
        changed = true;
    }
    const double clampedBuf = qBound(0.0, bufferProgress, 1.0);
    if (qAbs(m_bufferProgress - clampedBuf) > 0.01) {
        m_bufferProgress = clampedBuf;
        changed = true;
    }
    if (changed)
        emit telemetryChanged();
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
    m_sessionOriginActive = origin;
    m_sessionMode = QStringLiteral("Partner Door · omarchy-linux");
    emit telemetryChanged();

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
    payload.insert("appVersion", QStringLiteral("0.2.0"));

    QNetworkReply *reply = m_network.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, targetIndex] {
        reply->deleteLater();
        if (gen != m_requestGen || targetIndex != m_currentIndex)
            return;

        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || httpStatus < 200 || httpStatus >= 300) {
            m_loading = false;
            m_errorText = httpStatus > 0 ? tr("Session refused (HTTP %1)").arg(httpStatus)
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
        showToast(tr("Loading M3U playlist..."));
        fetchM3uUrl(trimmed);
        return;
    }

    QFile file(trimmed);
    if (!file.open(QIODevice::ReadOnly)) {
        m_errorText = tr("Could not open playlist file");
        emit statusChanged();
        showToast(m_errorText, QStringLiteral("error"));
        return;
    }
    const QList<ChannelEntry> parsed = parseM3u(QString::fromUtf8(file.read(2 * 1024 * 1024)));
    for (const ChannelEntry &entry : parsed)
        m_m3uChannels.append(entry);
    rebuildChannels();
    showToast(tr("Added %Ln channels", "", static_cast<int>(parsed.size())), QStringLiteral("success"));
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
            showToast(m_errorText, QStringLiteral("error"));
            return;
        }
        const QList<ChannelEntry> parsed = parseM3u(QString::fromUtf8(reply->read(2 * 1024 * 1024)));
        for (const ChannelEntry &entry : parsed)
            m_m3uChannels.append(entry);
        rebuildChannels();
        if (!parsed.isEmpty())
            showToast(tr("Added %Ln channels", "", static_cast<int>(parsed.size())), QStringLiteral("success"));
    });
}

void Backend::clearCustomPlaylists() {
    m_playlistUrls.clear();
    m_m3uChannels.clear();
    saveConfig();
    rebuildChannels();
    showToast(tr("Cleared custom M3U playlists"));
}

void Backend::showToast(const QString &message, const QString &kind) {
    if (message.trimmed().isEmpty())
        return;
    m_toastText = message.trimmed();
    m_toastKind = kind;
    ++m_toastSeq;
    emit toastChanged();
}

void Backend::handleIpcCommand(const QString &command) {
    const QString trimmed = command.trimmed();
    if (trimmed.startsWith(QStringLiteral("tune:"))) {
        const QString id = trimmed.mid(5).trimmed();
        if (id == QStringLiteral("mvc") || id == QStringLiteral("music-video-channel"))
            tuneChannelById(QStringLiteral("mvc-live"));
        else
            tuneChannelById(id);
    }
    emit raiseWindowRequested();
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
    if (obj.contains("ambientMode"))
        m_ambientMode = obj.value("ambientMode").toBool(true);
    if (obj.contains("autoHideHud"))
        m_autoHideHud = obj.value("autoHideHud").toBool(true);
    if (obj.contains("volume"))
        m_volume = qBound(0.0, obj.value("volume").toDouble(0.85), 1.0);
    if (obj.contains("youtubeConnectorEnabled"))
        m_connectors.setYoutubeEnabled(obj.value("youtubeConnectorEnabled").toBool(true));
    if (obj.contains("archiveConnectorEnabled"))
        m_connectors.setArchiveEnabled(obj.value("archiveConnectorEnabled").toBool(true));
    if (obj.contains("localMediaEnabled"))
        m_connectors.setLocalMediaEnabled(obj.value("localMediaEnabled").toBool(false));
    if (obj.contains("localMediaDir")) {
        const QString d = obj.value("localMediaDir").toString().trimmed();
        if (!d.isEmpty())
            m_connectors.setLocalMediaDir(d);
    }
    const QJsonArray arr = obj.value("playlists").toArray();
    for (const QJsonValue &v : arr) {
        const QString u = v.toString().trimmed();
        if (!u.isEmpty())
            m_playlistUrls.append(u);
    }
    const QJsonArray favs = obj.value("favorites").toArray();
    for (const QJsonValue &v : favs) {
        const QString id = v.toString().trimmed();
        if (!id.isEmpty())
            m_favorites.insert(id);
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
    obj.insert("ambientMode", m_ambientMode);
    obj.insert("autoHideHud", m_autoHideHud);
    obj.insert("volume", m_volume);
    obj.insert("youtubeConnectorEnabled", m_connectors.youtubeEnabled());
    obj.insert("archiveConnectorEnabled", m_connectors.archiveEnabled());
    obj.insert("localMediaEnabled", m_connectors.localMediaEnabled());
    obj.insert("localMediaDir", m_connectors.localMediaDir());
    QJsonArray arr;
    for (const QString &u : m_playlistUrls)
        arr.append(u);
    obj.insert("playlists", arr);
    QJsonArray favs;
    for (const QString &id : m_favorites)
        favs.append(id);
    obj.insert("favorites", favs);
    out.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    out.commit();
}

void Backend::loadSmartChannels() {
    QFile in(m_configDir + QStringLiteral("/smart-channels.json"));
    if (!in.open(QIODevice::ReadOnly))
        return;
    const QJsonArray arr = QJsonDocument::fromJson(in.readAll()).array();
    for (const QJsonValue &v : arr) {
        const SmartChannel sc = SmartChannel::fromJson(v.toObject());
        if (!sc.id.isEmpty() && !sc.title.isEmpty())
            m_smartChannels.append(sc);
    }
}

void Backend::saveSmartChannels() const {
    QDir().mkpath(m_configDir);
    QSaveFile out(m_configDir + QStringLiteral("/smart-channels.json"));
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly))
        return;
    QJsonArray arr;
    for (const SmartChannel &sc : m_smartChannels)
        arr.append(sc.toJson());
    out.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    out.commit();
}

void Backend::loadWatchHistory() {
    QFile in(m_configDir + QStringLiteral("/watch-history.json"));
    if (!in.open(QIODevice::ReadOnly))
        return;
    for (const QJsonValue &v : QJsonDocument::fromJson(in.readAll()).array()) {
        const QString id = v.toString().trimmed();
        if (!id.isEmpty())
            m_watchHistory.append(id);
    }
}

void Backend::recordWatchHistory(const QString &itemId) {
    if (itemId.trimmed().isEmpty())
        return;
    m_watchHistory.removeAll(itemId);
    m_watchHistory.prepend(itemId);
    while (m_watchHistory.size() > 200)
        m_watchHistory.removeLast();
    QDir().mkpath(m_configDir);
    QSaveFile out(m_configDir + QStringLiteral("/watch-history.json"));
    out.setDirectWriteFallback(false);
    if (out.open(QIODevice::WriteOnly)) {
        QJsonArray arr;
        for (const QString &id : m_watchHistory)
            arr.append(id);
        out.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        out.commit();
    }
}
