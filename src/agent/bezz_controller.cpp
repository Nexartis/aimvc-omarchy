#include "agent/bezz_controller.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QRegularExpression>

#include "backend.h"
#include "platform/fs_util.h"

namespace {

QString defaultDataDir() {
    return omarchy::fs::xdgDataDir(QStringLiteral("omarchytv"));
}

QString extractSearchQuery(const QString &rawPrompt) {
    QString s = rawPrompt.trimmed();
    static const QRegularExpression prefixRe(
        QStringLiteral(R"(^(?:hey\s+bezz[,\s]*|bezz[,\s]*|please\s+|can you\s+)?(?:build(?:\s+me)?|create|make|curate|find(?:\s+me)?|search(?:\s+for)?|watch|play|queue(?:\s+up)?|give me)\s+(?:a\s+|an\s+|some\s+|me\s+)?(?:smart\s+channel\s+(?:of|about|for|with)\s+|channel\s+(?:of|about|for|with)\s+|playlist\s+(?:of|about|for|with)\s+|videos?\s+(?:of|about|for|on)\s+)?)"
                       ),
        QRegularExpression::CaseInsensitiveOption);
    s.remove(prefixRe);
    static const QRegularExpression suffixRe(
        QStringLiteral(R"(\s+(?:smart\s+channel|channel|playlist|from youtube|on youtube|from archive\.org|on internet archive)$)"),
        QRegularExpression::CaseInsensitiveOption);
    s.remove(suffixRe);
    s = s.trimmed();
    return s.isEmpty() ? rawPrompt.trimmed() : s;
}

QStringList detectRequestedConnectors(const QString &prompt) {
    const QString low = prompt.toLower();
    QStringList out;
    if (low.contains(QStringLiteral("youtube")) || low.contains(QStringLiteral("yt")))
        out << QStringLiteral("youtube");
    if (low.contains(QStringLiteral("archive")) || low.contains(QStringLiteral("public domain"))
        || low.contains(QStringLiteral("classic")) || low.contains(QStringLiteral("retro")))
        out << QStringLiteral("archive");
    if (low.contains(QStringLiteral("local")) || low.contains(QStringLiteral("my videos")))
        out << QStringLiteral("local");
    return out; // empty => all enabled connectors
}

} // namespace

BezzController::BezzController(Backend *backend, const QString &stateDir, const QString &dataDir, bool mockHost,
                               bool startServer, QObject *parent)
    : QObject(parent),
      m_backend(backend),
      m_dataDir(dataDir.isEmpty() ? defaultDataDir() : dataDir),
      m_mockHost(mockHost),
      m_consentStore(backend ? backend->configDir() : QDir::tempPath()),
      m_mcp(AppIdentity{}, stateDir, m_dataDir) {
    m_consent = m_consentStore.read();
    m_drivingMode = m_consent.defaultMode.isEmpty() ? QStringLiteral("codrive") : m_consent.defaultMode;
    m_hostInfo = OmarchyHostProbe::probe(m_mockHost);

    m_mcp.setTools(mcpToolSpecs());
    m_mcp.setAsyncToolHandler(
        [this](const QString &name, const QJsonObject &args, McpLoopbackServer::ToolResponder respond) {
            invokeMcpToolAsync(name, args, std::move(respond));
        });
    if (startServer)
        m_mcp.start();

    connect(&m_acp, &AcpClient::connectedChanged, this, &BezzController::statusChanged);
    connect(&m_acp, &AcpClient::chunkReceived, this, [this](const QString &delta) {
        m_streamingText += delta;
        emit chatChanged();
    });
    connect(&m_acp, &AcpClient::toolCallStarted, this, [this](const QString &toolTitle) {
        m_activeToolLabel = toolTitle;
        emit chatChanged();
    });
    connect(&m_acp, &AcpClient::promptCompleted, this, [this](const QString &fullText) {
        m_busy = false;
        const QString text = fullText.isEmpty() ? m_streamingText.trimmed() : fullText;
        m_streamingText.clear();
        m_activeToolLabel.clear();
        if (!text.isEmpty())
            appendChat(QStringLiteral("bezz"), text);
        emit chatChanged();
    });
    connect(&m_acp, &AcpClient::promptFailed, this, [this](const QString &error) {
        m_busy = false;
        m_streamingText.clear();
        m_activeToolLabel.clear();
        appendChat(QStringLiteral("system"), tr("OS agent unavailable (%1). Switched to local curator.").arg(error));
        emit chatChanged();
    });

    if (m_backend) {
        connect(m_backend, &Backend::operatorManualAction, this, [this] {
            if (m_agentActedRecently && !m_wheelHeld) {
                m_wheelHeld = true;
                m_agentActedRecently = false;
                emit modeChanged();
            }
        });
    }

    appendChat(QStringLiteral("bezz"),
               tr("Hi, I'm Bezz — your OmarchyTV curator. Ask me to find shows, mix YouTube + Internet Archive into a custom smart channel, or see what's live."));

    // Auto-connect ACP if operator previously granted os_agent_acp scope.
    if (m_consent.isGranted() && m_consent.scopeOsAgentAcp && !m_mockHost) {
        m_acp.connectAsync(m_dataDir + QStringLiteral("/agent-workspace"), QCoreApplication::applicationFilePath(),
                           m_mcp.origin(), m_mcp.bearerToken(), m_hostInfo.mcpRegistered, m_mockHost);
    }
}

QString BezzController::deriveSmartChannelTitle(const QString &prompt) {
    QString q = extractSearchQuery(prompt);
    if (q.isEmpty())
        return QStringLiteral("Bezz Mix");
    QStringList words = q.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    for (QString &w : words) {
        if (!w.isEmpty())
            w[0] = w[0].toUpper();
    }
    QString title = words.mid(0, 5).join(QLatin1Char(' '));
    if (title.size() > 38)
        title = title.left(38).trimmed();
    return title;
}

bool BezzController::youtubeEnabled() const {
    return m_backend && m_backend->connectors()->youtubeEnabled();
}

bool BezzController::archiveEnabled() const {
    return m_backend && m_backend->connectors()->archiveEnabled();
}

bool BezzController::localMediaEnabled() const {
    return m_backend && m_backend->connectors()->localMediaEnabled();
}

void BezzController::setYoutubeEnabled(bool on) {
    if (!m_backend || m_backend->connectors()->youtubeEnabled() == on)
        return;
    m_backend->connectors()->setYoutubeEnabled(on);
    m_backend->persistSettings();
    emit connectorsChanged();
}

void BezzController::setArchiveEnabled(bool on) {
    if (!m_backend || m_backend->connectors()->archiveEnabled() == on)
        return;
    m_backend->connectors()->setArchiveEnabled(on);
    m_backend->persistSettings();
    emit connectorsChanged();
}

void BezzController::setLocalMediaEnabled(bool on) {
    if (!m_backend || m_backend->connectors()->localMediaEnabled() == on)
        return;
    m_backend->connectors()->setLocalMediaEnabled(on);
    m_backend->persistSettings();
    emit connectorsChanged();
}

void BezzController::setDrivingMode(const QString &mode) {
    const QString m = mode.trimmed().toLower();
    if (m != QStringLiteral("observe") && m != QStringLiteral("codrive") && m != QStringLiteral("autopilot"))
        return;
    if (m_drivingMode == m)
        return;
    m_drivingMode = m;
    emit modeChanged();
}

void BezzController::refreshHost() {
    m_hostInfo = OmarchyHostProbe::probe(m_mockHost);
    emit hostChanged();
}

void BezzController::grantOsAgent(const QString &defaultMode, bool scopeAcp, bool scopeMcp,
                                  bool scopeTelemetry, bool scopeSafeWrites) {
    bool mcpReg = m_hostInfo.mcpRegistered;
    if (scopeMcp && m_hostInfo.mcpCliAvailable) {
        const auto reg = OmarchyHostProbe::registerMcpServer(QCoreApplication::applicationFilePath(), m_mockHost);
        mcpReg = reg.first;
    }

    m_consent = m_consentStore.grant(defaultMode, scopeAcp, scopeMcp, scopeTelemetry, scopeSafeWrites,
                                     m_hostInfo.defaultAgent, mcpReg);
    m_drivingMode = m_consent.defaultMode;
    m_hostInfo.mcpRegistered = mcpReg;

    if (scopeAcp) {
        m_acp.connectAsync(m_dataDir + QStringLiteral("/agent-workspace"), QCoreApplication::applicationFilePath(),
                           m_mcp.origin(), m_mcp.bearerToken(), mcpReg, m_mockHost);
    }

    emit consentChanged();
    emit hostChanged();
    emit modeChanged();
    emit statusChanged();
    if (m_backend)
        m_backend->showToast(tr("Bezz connected to Omarchy OS Agent"), QStringLiteral("success"));
}

void BezzController::setLocalOnly() {
    m_acp.disconnectClient();
    m_consent = m_consentStore.setLocalOnly();
    m_drivingMode = QStringLiteral("codrive");
    emit consentChanged();
    emit modeChanged();
    emit statusChanged();
    if (m_backend)
        m_backend->showToast(tr("Bezz set to local curator mode"));
}

void BezzController::revokeOsAgent() {
    m_acp.disconnectClient();
    if (m_hostInfo.mcpRegistered)
        OmarchyHostProbe::unregisterMcpServer(m_mockHost);
    m_hostInfo.mcpRegistered = false;
    m_consent = m_consentStore.revoke();
    m_drivingMode = QStringLiteral("observe");
    emit consentChanged();
    emit hostChanged();
    emit modeChanged();
    emit statusChanged();
    if (m_backend)
        m_backend->showToast(tr("OS agent permissions revoked"));
}

void BezzController::takeWheel() {
    if (!m_wheelHeld) {
        m_wheelHeld = true;
        emit modeChanged();
        if (m_backend)
            m_backend->showToast(tr("You have the wheel — Bezz paused"));
    }
}

void BezzController::resumeAgent() {
    if (m_wheelHeld) {
        m_wheelHeld = false;
        emit modeChanged();
        if (m_backend)
            m_backend->showToast(tr("Bezz Co-Drive resumed"));
    }
}

void BezzController::clearChat() {
    m_chatEntries.clear();
    appendChat(QStringLiteral("bezz"), tr("Fresh slate. Tell me what mood or topic you want on your TV."));
}

void BezzController::sendMessage(const QString &text) {
    const QString prompt = text.trimmed();
    if (prompt.isEmpty() || m_busy)
        return;

    m_wheelHeld = false;
    emit modeChanged();
    appendChat(QStringLiteral("operator"), prompt);

    // If OS Agent ACP is granted & connected, co-drive via ACP; otherwise run
    // the built-in deterministic local curator immediately with zero friction!
    if (m_consent.isGranted() && m_consent.scopeOsAgentAcp && m_acp.isConnected()) {
        dispatchAcpTurn(prompt);
    } else {
        runLocalCurator(prompt);
    }
}

void BezzController::dispatchAcpTurn(const QString &prompt) {
    m_busy = true;
    m_streamingText.clear();
    m_activeToolLabel = tr("Thinking with Omarchy OS Agent...");
    emit chatChanged();
    m_acp.sendPrompt(buildSystemContext(), prompt);
}

QString BezzController::buildSystemContext() const {
    QStringList lines;
    lines << QStringLiteral("You are Bezz, the native OmarchyTV AI curator & smart channel builder.");
    lines << QStringLiteral("Use the `omarchytv` MCP tools (`bezz_get_state`, `bezz_search_sources`, `bezz_create_smart_channel`, `bezz_tune_channel`, `bezz_playback_control`) to answer the operator concisely.");
    lines << QStringLiteral("Current driving mode: ") + m_drivingMode;
    if (m_backend) {
        lines << QStringLiteral("Active channel: ") + (m_backend->currentTitle().isEmpty() ? QStringLiteral("None") : m_backend->currentTitle());
        lines << QStringLiteral("Total channels in guide: ") + QString::number(m_backend->totalChannelCount());
    }
    return lines.join(QLatin1Char('\n'));
}

void BezzController::runLocalCurator(const QString &prompt) {
    if (!m_backend)
        return;

    const QString low = prompt.toLower();

    // Quick local intent 1: "what's live" / "music video"
    if (low.contains(QStringLiteral("what's live")) || low.contains(QStringLiteral("whats live"))
        || low.contains(QStringLiteral("live right now")) || low.contains(QStringLiteral("music video channel"))) {
        QVariantList liveItems;
        for (const QVariant &v : m_backend->channels()) {
            const QVariantMap ch = v.toMap();
            if (ch.value(QStringLiteral("live")).toBool() || ch.value(QStringLiteral("kind")).toString() == QStringLiteral("smart")) {
                liveItems.append(QVariantMap{
                    {QStringLiteral("id"), ch.value(QStringLiteral("id"))},
                    {QStringLiteral("connector"), ch.value(QStringLiteral("badge")).toString().toLower()},
                    {QStringLiteral("title"), ch.value(QStringLiteral("title"))},
                    {QStringLiteral("creator"), ch.value(QStringLiteral("subtitle"))},
                    {QStringLiteral("durationLabel"), ch.value(QStringLiteral("live")).toBool() ? QStringLiteral("LIVE") : QStringLiteral("SMART")},
                    {QStringLiteral("channelId"), ch.value(QStringLiteral("id"))},
                });
            }
        }
        appendChat(QStringLiteral("bezz"),
                   tr("Here's what's live in your local OmarchyTV lineup right now:"),
                   QVariantMap{
                       {QStringLiteral("kind"), QStringLiteral("channel_picks")},
                       {QStringLiteral("title"), tr("Live & Smart Channels")},
                       {QStringLiteral("items"), liveItems},
                   });
        return;
    }

    // Quick local intent 2: Search connectors & build a playable Smart Channel card!
    QString query = extractSearchQuery(prompt);
    if (low.contains(QStringLiteral("surprise me")))
        query = QStringLiteral("synthwave visual concert documentary 4k");

    const QStringList requestedConnectors = detectRequestedConnectors(prompt);
    const bool wantsBuildChannel = low.contains(QStringLiteral("channel"))
                                   || low.contains(QStringLiteral("playlist"))
                                   || low.contains(QStringLiteral("build"))
                                   || low.contains(QStringLiteral("marathon"))
                                   || low.contains(QStringLiteral("surprise"));

    m_busy = true;
    m_activeToolLabel = tr("Searching connectors for \"%1\"...").arg(query);
    emit chatChanged();

    m_backend->connectors()->searchAsync(
        query, requestedConnectors, 5,
        [this, prompt, query, wantsBuildChannel, requestedConnectors](const QList<MediaItem> &items, const QString &note) {
            m_busy = false;
            m_activeToolLabel.clear();

            if (items.isEmpty()) {
                appendChat(QStringLiteral("bezz"),
                           tr("I couldn't find playable results for \"%1\" right now. Try a broader topic or check your connector toggles in Settings.").arg(query));
                emit chatChanged();
                return;
            }

            // Filter out recently watched items if we have plenty of fresh results.
            const QStringList recent = m_backend->watchHistory().mid(0, 20);
            QList<MediaItem> curated;
            for (const MediaItem &item : items) {
                if (!recent.contains(item.id) || items.size() <= 4)
                    curated.append(item);
            }

            QVariantList cardItems;
            for (const MediaItem &m : curated)
                cardItems.append(m.toVariantMap());

            const QString chTitle = deriveSmartChannelTitle(prompt);

            if (wantsBuildChannel && m_drivingMode == QStringLiteral("autopilot") && !m_wheelHeld) {
                SmartChannel sc;
                sc.title = chTitle;
                sc.query = query;
                sc.connectors = requestedConnectors;
                sc.items = curated;
                const QString id = m_backend->saveSmartChannel(sc);
                m_agentActedRecently = true;
                m_backend->tuneChannelById(id, true);
                appendChat(QStringLiteral("bezz"),
                           tr("Built and tuned your new smart channel \"%1\" (%2 items from %3).")
                               .arg(chTitle)
                               .arg(curated.size())
                               .arg(note.isEmpty() ? QStringLiteral("open sources") : note),
                           QVariantMap{
                               {QStringLiteral("kind"), QStringLiteral("smart_channel")},
                               {QStringLiteral("title"), chTitle},
                               {QStringLiteral("query"), query},
                               {QStringLiteral("sourceNote"), note},
                               {QStringLiteral("savedChannelId"), id},
                               {QStringLiteral("items"), cardItems},
                           });
            } else {
                appendChat(QStringLiteral("bezz"),
                           tr("Found %1 playable picks for \"%2\" (%3). Play any track directly or save this lineup as a 24/7 Smart Channel:")
                               .arg(curated.size())
                               .arg(query)
                               .arg(note.isEmpty() ? QStringLiteral("open sources") : note),
                           QVariantMap{
                               {QStringLiteral("kind"), QStringLiteral("smart_channel")},
                               {QStringLiteral("title"), chTitle},
                               {QStringLiteral("query"), query},
                               {QStringLiteral("sourceNote"), note},
                               {QStringLiteral("items"), cardItems},
                           });
            }
            emit chatChanged();
        });
}

void BezzController::playCardItem(const QVariantMap &itemMap) {
    if (!m_backend)
        return;
    const QString chId = itemMap.value(QStringLiteral("channelId")).toString();
    if (!chId.isEmpty()) {
        m_backend->tuneChannelById(chId, false);
        return;
    }
    MediaItem m;
    m.id = itemMap.value(QStringLiteral("id")).toString();
    m.connector = itemMap.value(QStringLiteral("connector"), QStringLiteral("youtube")).toString();
    m.title = itemMap.value(QStringLiteral("title")).toString();
    m.creator = itemMap.value(QStringLiteral("creator")).toString();
    m.durationSec = itemMap.value(QStringLiteral("durationSec")).toInt();
    m.thumbnailUrl = itemMap.value(QStringLiteral("thumbnailUrl")).toString();
    m.sourceUri = itemMap.value(QStringLiteral("sourceUri")).toString();
    m.playableUrl = itemMap.value(QStringLiteral("playableUrl")).toString();
    m.live = itemMap.value(QStringLiteral("live")).toBool();
    m_backend->playAdHocMediaItem(m);
}

void BezzController::saveSmartChannelFromCard(int chatSeq, const QString &title, const QString &query,
                                              const QVariantList &items, bool tuneImmediately) {
    if (!m_backend || items.isEmpty())
        return;
    SmartChannel sc;
    sc.title = title.trimmed().isEmpty() ? deriveSmartChannelTitle(query) : title.trimmed();
    sc.query = query.trimmed();
    QSet<QString> conns;
    for (const QVariant &v : items) {
        const QVariantMap map = v.toMap();
        MediaItem m;
        m.id = map.value(QStringLiteral("id")).toString();
        m.connector = map.value(QStringLiteral("connector"), QStringLiteral("youtube")).toString();
        m.title = map.value(QStringLiteral("title")).toString();
        m.creator = map.value(QStringLiteral("creator")).toString();
        m.durationSec = map.value(QStringLiteral("durationSec")).toInt();
        m.thumbnailUrl = map.value(QStringLiteral("thumbnailUrl")).toString();
        m.sourceUri = map.value(QStringLiteral("sourceUri")).toString();
        m.playableUrl = map.value(QStringLiteral("playableUrl")).toString();
        m.live = map.value(QStringLiteral("live")).toBool();
        sc.items.append(m);
        conns.insert(m.connector);
    }
    sc.connectors = conns.values();
    const QString id = m_backend->saveSmartChannel(sc);

    // Update the originating chat card's savedChannelId so the UI flips to "Tune In".
    for (int i = 0; i < m_chatEntries.size(); ++i) {
        QVariantMap entry = m_chatEntries.at(i).toMap();
        if (entry.value(QStringLiteral("seq")).toInt() == chatSeq) {
            QVariantMap card = entry.value(QStringLiteral("card")).toMap();
            card.insert(QStringLiteral("savedChannelId"), id);
            entry.insert(QStringLiteral("card"), card);
            m_chatEntries[i] = entry;
            emit chatChanged();
            break;
        }
    }

    if (tuneImmediately)
        m_backend->tuneChannelById(id, false);
}

void BezzController::tuneChannelId(const QString &channelId) {
    if (m_backend)
        m_backend->tuneChannelById(channelId, false);
}

void BezzController::removeSmartChannel(const QString &channelId) {
    if (m_backend)
        m_backend->removeSmartChannel(channelId);
}

bool BezzController::allowSafeWrite() const {
    if (m_wheelHeld)
        return false;
    return m_drivingMode == QStringLiteral("codrive") || m_drivingMode == QStringLiteral("autopilot");
}

QJsonArray BezzController::mcpToolSpecs() {
    auto spec = [](const QString &name, const QString &desc, const QJsonObject &props, const QJsonArray &req = {}) {
        return QJsonObject{
            {QStringLiteral("name"), name},
            {QStringLiteral("description"), desc},
            {QStringLiteral("inputSchema"),
             QJsonObject{
                 {QStringLiteral("type"), QStringLiteral("object")},
                 {QStringLiteral("properties"), props},
                 {QStringLiteral("required"), req},
             }},
        };
    };

    return QJsonArray{
        spec(QStringLiteral("bezz_get_state"),
             QStringLiteral("Get active OmarchyTV channel, playback status, connectors, driving mode, and watch history."),
             {}),
        spec(QStringLiteral("bezz_list_channels"),
             QStringLiteral("List all channels in the local OmarchyTV guide (live, smart, open cinema, M3U)."),
             {}),
        spec(QStringLiteral("bezz_search_sources"),
             QStringLiteral("Search enabled content connectors (youtube via yt-dlp, archive.org, local) for playable media."),
             {{QStringLiteral("query"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
              {QStringLiteral("connectors"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")}}},
              {QStringLiteral("limit"), QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}}},
             {QStringLiteral("query")}),
        spec(QStringLiteral("bezz_tune_channel"),
             QStringLiteral("Tune the local OmarchyTV player to a channel ID (e.g. mvc-live or smart-*)."),
             {{QStringLiteral("channelId"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}},
             {QStringLiteral("channelId")}),
        spec(QStringLiteral("bezz_create_smart_channel"),
             QStringLiteral("Create or update a persistent local Smart Channel from curated MediaItems."),
             {{QStringLiteral("title"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
              {QStringLiteral("query"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
              {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")}}},
              {QStringLiteral("tune"), QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")}}}},
             {QStringLiteral("title"), QStringLiteral("items")}),
        spec(QStringLiteral("bezz_playback_control"),
             QStringLiteral("Control local playback: play, pause, play_pause, next_channel, prev_channel, skip_track, mute, unmute."),
             {{QStringLiteral("action"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}},
             {QStringLiteral("action")}),
        spec(QStringLiteral("bezz_remove_channel"),
             QStringLiteral("Remove a saved Smart Channel by ID (requires autopilot or explicit confirm flag)."),
             {{QStringLiteral("channelId"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
              {QStringLiteral("confirmed"), QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")}}}},
             {QStringLiteral("channelId")}),
    };
}

void BezzController::invokeMcpToolAsync(const QString &toolName, const QJsonObject &args,
                                        McpLoopbackServer::ToolResponder respond) {
    if (!m_backend) {
        respond({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("backend_unavailable")}});
        return;
    }

    if (toolName == QStringLiteral("bezz_search_sources")) {
        const QString query = args.value(QStringLiteral("query")).toString().trimmed();
        if (query.isEmpty()) {
            respond({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("missing_query")}});
            return;
        }
        QStringList conns;
        for (const QJsonValue &v : args.value(QStringLiteral("connectors")).toArray())
            conns.append(v.toString());
        const int limit = qBound(1, args.value(QStringLiteral("limit")).toInt(5), 10);

        m_backend->connectors()->searchAsync(
            query, conns, limit, [respond = std::move(respond)](const QList<MediaItem> &found, const QString &note) {
                QJsonArray arr;
                for (const MediaItem &m : found)
                    arr.append(m.toJson());
                respond({{QStringLiteral("ok"), true}, {QStringLiteral("note"), note}, {QStringLiteral("items"), arr}});
            });
        return;
    }

    respond(invokeMcpTool(toolName, args));
}

QJsonObject BezzController::invokeMcpTool(const QString &toolName, const QJsonObject &args) {
    if (!m_backend)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("backend_unavailable")}};

    if (toolName == QStringLiteral("bezz_get_state")) {
        return {
            {QStringLiteral("ok"), true},
            {QStringLiteral("drivingMode"), m_drivingMode},
            {QStringLiteral("wheelHeld"), m_wheelHeld},
            {QStringLiteral("currentChannelId"), m_backend->currentChannelId()},
            {QStringLiteral("currentTitle"), m_backend->currentTitle()},
            {QStringLiteral("playing"), m_backend->playing()},
            {QStringLiteral("totalChannels"), m_backend->totalChannelCount()},
            {QStringLiteral("smartChannels"), m_backend->smartChannelCount()},
            {QStringLiteral("connectors"), QJsonObject::fromVariantMap(m_backend->connectors()->statusMap())},
        };
    }

    if (toolName == QStringLiteral("bezz_list_channels")) {
        QJsonArray arr;
        for (const QVariant &v : m_backend->channels())
            arr.append(QJsonObject::fromVariantMap(v.toMap()));
        return {{QStringLiteral("ok"), true}, {QStringLiteral("channels"), arr}};
    }

    if (toolName == QStringLiteral("bezz_tune_channel")) {
        if (!allowSafeWrite())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("authority_refused_observe_or_wheel_held")}};
        const QString id = args.value(QStringLiteral("channelId")).toString();
        m_agentActedRecently = true;
        const bool ok = m_backend->tuneChannelById(id, true);
        return {{QStringLiteral("ok"), ok}, {QStringLiteral("channelId"), id}};
    }

    if (toolName == QStringLiteral("bezz_create_smart_channel")) {
        if (!allowSafeWrite())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("authority_refused_observe_or_wheel_held")}};
        SmartChannel sc;
        sc.title = args.value(QStringLiteral("title")).toString().trimmed();
        sc.query = args.value(QStringLiteral("query")).toString().trimmed();
        for (const QJsonValue &v : args.value(QStringLiteral("items")).toArray())
            sc.items.append(MediaItem::fromJson(v.toObject()));
        if (sc.title.isEmpty() || sc.items.isEmpty())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("title_and_items_required")}};
        const QString id = m_backend->saveSmartChannel(sc);
        m_agentActedRecently = true;
        if (args.value(QStringLiteral("tune")).toBool(false))
            m_backend->tuneChannelById(id, true);
        return {{QStringLiteral("ok"), true}, {QStringLiteral("channelId"), id}, {QStringLiteral("itemCount"), static_cast<int>(sc.items.size())}};
    }

    if (toolName == QStringLiteral("bezz_playback_control")) {
        if (!allowSafeWrite())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("authority_refused_observe_or_wheel_held")}};
        const QString act = args.value(QStringLiteral("action")).toString().toLower();
        m_agentActedRecently = true;
        if (act == QStringLiteral("play"))
            emit m_backend->externalPlayRequested();
        else if (act == QStringLiteral("pause"))
            emit m_backend->externalPauseRequested();
        else if (act == QStringLiteral("play_pause"))
            emit m_backend->externalPlayPauseRequested();
        else if (act == QStringLiteral("next_channel"))
            m_backend->nextChannel();
        else if (act == QStringLiteral("prev_channel"))
            m_backend->previousChannel();
        else if (act == QStringLiteral("skip_track"))
            m_backend->skipSmartTrack();
        else if (act == QStringLiteral("mute"))
            m_backend->setMuted(true);
        else if (act == QStringLiteral("unmute"))
            m_backend->setMuted(false);
        else
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unknown_action")}};
        return {{QStringLiteral("ok"), true}, {QStringLiteral("action"), act}};
    }

    if (toolName == QStringLiteral("bezz_remove_channel")) {
        const bool confirmed = args.value(QStringLiteral("confirmed")).toBool(false);
        if (m_drivingMode != QStringLiteral("autopilot") && !confirmed)
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("operator_confirmation_required")}};
        const QString id = args.value(QStringLiteral("channelId")).toString();
        const bool removed = m_backend->removeSmartChannel(id);
        return {{QStringLiteral("ok"), removed}, {QStringLiteral("channelId"), id}};
    }

    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unknown_tool: ") + toolName}};
}

void BezzController::appendChat(const QString &sender, const QString &text, const QVariantMap &card) {
    QVariantMap entry;
    entry.insert(QStringLiteral("seq"), m_nextChatSeq++);
    entry.insert(QStringLiteral("sender"), sender);
    entry.insert(QStringLiteral("text"), text);
    entry.insert(QStringLiteral("card"), card);
    entry.insert(QStringLiteral("at"), QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")));
    m_chatEntries.append(entry);
    while (m_chatEntries.size() > 60)
        m_chatEntries.removeFirst();
    emit chatChanged();
}
