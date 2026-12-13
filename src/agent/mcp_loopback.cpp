#include "agent/mcp_loopback.h"

#include "omarchy_kit/core/fs_util.hpp"
#include "platform/fs_util.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <atomic>
#include <iostream>
#include <memory>
#include <optional>
#include <string>

using namespace OmarchyKit::AgentMesh;

namespace {

bool isReadOnlyBezzTool(const QString &name) {
    static const QSet<QString> kReadOnly{
        QStringLiteral("bezz_get_state"),
        QStringLiteral("bezz_list_channels"),
        QStringLiteral("bezz_search_sources"),
        QStringLiteral("bezz_get_playlist"),
        QStringLiteral("bezz_search_community_playlists"),
        QStringLiteral("bezz_monitor_community_feed"),
        QStringLiteral("bezz_list_cast_targets"),
    };
    return kReadOnly.contains(name);
}

bool isOpenWorldBezzTool(const QString &name) {
    static const QSet<QString> kOpenWorld{
        QStringLiteral("bezz_search_sources"),
        QStringLiteral("bezz_expand_playlist"),
        QStringLiteral("bezz_search_community_playlists"),
        QStringLiteral("bezz_import_community_playlist"),
        QStringLiteral("bezz_publish_playlist"),
        QStringLiteral("bezz_rate_community_playlist"),
        QStringLiteral("bezz_comment_community_playlist"),
        QStringLiteral("bezz_monitor_community_feed"),
    };
    return kOpenWorld.contains(name);
}

QJsonObject formatAsyncPayload(const QJsonObject &payload, bool isError) {
    return QJsonObject{
        {QStringLiteral("content"),
         QJsonArray{QJsonObject{
             {QStringLiteral("type"), QStringLiteral("text")},
             {QStringLiteral("text"), QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact))},
         }}},
        {QStringLiteral("isError"), isError},
    };
}

} // namespace

McpLoopbackServer::McpLoopbackServer(const AppIdentity &identity, const QString &stateDir,
                                     const QString &dataDir, QObject *parent)
    : QObject(parent),
      m_identity(identity),
      m_stateDir(stateDir.isEmpty() ? omarchy::fs::xdgStateDir(identity.appId) : stateDir),
      m_dataDir(dataDir.isEmpty() ? omarchy::fs::xdgDataDir(identity.appId) : dataDir),
      m_server(identity.toKitIdentity(), nullptr, nullptr, this) {}

McpLoopbackServer::~McpLoopbackServer() {
    stop();
}

void McpLoopbackServer::setStore(SqliteStore *store) {
    m_server.setStore(store);
}

void McpLoopbackServer::setActionGate(ActionGate *gate) {
    m_gate = gate;
    m_server.setActionGate(gate);
}

void McpLoopbackServer::setAsyncToolHandler(AsyncToolHandler handler) {
    m_handler = std::move(handler);
}

void McpLoopbackServer::handleJsonRpcAsync(
    const QJsonObject &request,
    const McpRequestContext &ctx,
    std::function<void(const QJsonObject &resp)> respond,
    std::function<void(const QString &method, const QJsonObject &params)> notify
) {
    m_server.handleJsonRpcAsync(request, ctx, std::move(respond), std::move(notify));
}

void McpLoopbackServer::setTools(const QJsonArray &toolSpecs) {
    QPointer<McpLoopbackServer> self(this);
    QPointer<McpServer> serverGuard(&m_server);

    for (const QJsonValue &val : toolSpecs) {
        const QJsonObject obj = val.toObject();
        const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
        if (name.isEmpty())
            continue;

        McpToolSpec spec;
        spec.name = name;
        spec.description = obj.value(QStringLiteral("description")).toString();
        spec.inputSchema = obj.value(QStringLiteral("inputSchema")).toObject();
        spec.readOnlyHint = isReadOnlyBezzTool(name);
        spec.openWorldHint = isOpenWorldBezzTool(name);
        spec.destructiveHint = (name == QLatin1String("bezz_remove_channel")
                                || name == QLatin1String("bezz_merge_playlists"));
        spec.gateTier = (name == QLatin1String("bezz_remove_channel"))
                            ? GateTier::ExceptionGate
                            : GateTier::AutoAllow;

        // `bezz_create_smart_channel` is synchronous and uses McpToolOutcome::Kind::InputRequired
        // for MRTR form elicitation when title is omitted.
        if (name == QLatin1String("bezz_create_smart_channel")) {
            m_server.registerTool(spec, [self](const QString &toolName, const QJsonObject &arguments, const McpRequestContext &ctx) -> McpToolOutcome {
                if (!self) {
                    return McpServer::makeCompleted({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("server_destroyed")}}, true);
                }
                QJsonObject effectiveArgs = arguments;
                if (arguments.value(QStringLiteral("title")).toString().trimmed().isEmpty()
                    && !arguments.value(QStringLiteral("items")).toArray().isEmpty()) {
                    QString acceptedTitle;
                    for (const McpInputResponse &resp : ctx.inputResponses) {
                        if (resp.action == QLatin1String("accept")) {
                            acceptedTitle = resp.content.value(QStringLiteral("title")).toString().trimmed();
                            if (!acceptedTitle.isEmpty())
                                break;
                        } else if (resp.action == QLatin1String("decline") || resp.action == QLatin1String("cancel")) {
                            return McpServer::makeCompleted({
                                {QStringLiteral("ok"), false},
                                {QStringLiteral("error"), QStringLiteral("operator_declined_elicitation")},
                            }, true);
                        }
                    }
                    if (acceptedTitle.isEmpty()) {
                        const QJsonObject schema{
                            {QStringLiteral("type"), QStringLiteral("object")},
                            {QStringLiteral("properties"),
                             QJsonObject{
                                 {QStringLiteral("title"),
                                  QJsonObject{
                                      {QStringLiteral("type"), QStringLiteral("string")},
                                      {QStringLiteral("title"), QStringLiteral("Channel Title")},
                                      {QStringLiteral("description"), QStringLiteral("Name for the new Smart Channel")},
                                  }},
                             }},
                            {QStringLiteral("required"), QJsonArray{QStringLiteral("title")}},
                        };
                        McpToolOutcome el = McpServer::makeFormElicitation(
                            QStringLiteral("Provide a title for this Smart Channel"), schema);
                        emit self->elicitationTriggered(el.elicitation.toJson());
                        return el;
                    }
                    effectiveArgs.insert(QStringLiteral("title"), acceptedTitle);
                }
                if (!self->m_handler) {
                    return McpServer::makeCompleted({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no_handler")}}, true);
                }
                std::optional<QJsonObject> syncResult;
                self->m_handler(toolName, effectiveArgs, [&syncResult](const QJsonObject &res) {
                    syncResult = res;
                });
                if (!syncResult.has_value()) {
                    return McpServer::makeCompleted({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("sync_tool_incomplete")}}, true);
                }
                return McpServer::makeCompleted(*syncResult, !syncResult->value(QStringLiteral("ok")).toBool(true));
            });
            continue;
        }

        // All other Bezz tools execute via OmarchyKit::AgentMesh::McpServer::registerAsyncTool
        // so async I/O resolves through continuation callbacks with ZERO nested QEventLoop::exec().
        m_server.registerAsyncTool(
            spec,
            [self, serverGuard, toolName = name](
                const QJsonObject &arguments,
                const McpRequestContext &ctx,
                std::stop_token stopToken,
                std::function<void(const QJsonObject &result)> complete
            ) {
                if (stopToken.stop_requested() || !serverGuard)
                    return;
                if (!self) {
                    complete(formatAsyncPayload({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("server_destroyed")}}, true));
                    return;
                }
                if (toolName == QLatin1String("bezz_merge_playlists") && arguments.value(QStringLiteral("removeSource")).toBool(false)) {
                    if (!self->m_gate) {
                        complete(formatAsyncPayload({
                            {QStringLiteral("ok"), false},
                            {QStringLiteral("error"), QStringLiteral("exception_gate_unavailable")},
                            {QStringLiteral("a2a_task_state"), QStringLiteral("TASK_STATE_AUTH_REQUIRED")},
                        }, true));
                        return;
                    }
                    const GateVerdict spoof = self->m_gate->checkMcpToolCallSpoofGuard(
                        GateTier::ExceptionGate, toolName, arguments, ctx.provenance);
                    if (!spoof.allowed) {
                        const GateChallenge ch = self->m_gate->createChallenge(GateChallengeRequest{
                            GateTier::ExceptionGate,
                            toolName,
                            QStringLiteral("destructive"),
                            QStringLiteral("personal"),
                            QStringLiteral("mcp.tool:") + toolName,
                            QStringLiteral("Trusted UI approval required for destructive merge"),
                            arguments,
                        });
                        emit self->exceptionGateTriggered(ch.challengeId, toolName, arguments);
                        complete(formatAsyncPayload({
                            {QStringLiteral("ok"), false},
                            {QStringLiteral("error"), QStringLiteral("exception_gate_required")},
                            {QStringLiteral("challenge_id"), ch.challengeId},
                            {QStringLiteral("a2a_task_state"), QStringLiteral("TASK_STATE_AUTH_REQUIRED")},
                        }, true));
                        return;
                    }
                }

                if (toolName == QLatin1String("bezz_publish_playlist")
                    && arguments.value(QStringLiteral("elicitUrl")).toBool(false)) {
                    McpToolOutcome el = McpServer::makeUrlElicitation(
                        QStringLiteral("Complete Omarchy Rocks Community Hub sign-in to publish playlists"),
                        QStringLiteral("https://omarchyrocks.com/enroll"));
                    const QJsonObject elJson = el.elicitation.toJson();
                    emit self->elicitationTriggered(elJson);
                    complete(QJsonObject{
                        {QStringLiteral("content"), QJsonArray{}},
                        {QStringLiteral("isError"), false},
                        {QStringLiteral("resultType"), QStringLiteral("input_required")},
                        {QStringLiteral("_meta"),
                         QJsonObject{{QString::fromLatin1(kMcpMetaPendingElicitations), QJsonArray{elJson}}}},
                    });
                    return;
                }

                if (!self->m_handler) {
                    complete(formatAsyncPayload({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no_handler")}}, true));
                    return;
                }

                struct AsyncCallState {
                    std::atomic<bool> settled{false};
                    std::function<void(const QJsonObject &)> complete;
                };
                auto state = std::make_shared<AsyncCallState>();
                state->complete = std::move(complete);
                QPointer<QTimer> timeoutTimer = new QTimer(serverGuard.data());
                timeoutTimer->setSingleShot(true);
                QObject::connect(timeoutTimer, &QTimer::timeout, serverGuard.data(), [state, serverGuard, stopToken, timeoutTimer]() {
                    if (timeoutTimer)
                        timeoutTimer->deleteLater();
                    if (state->settled.exchange(true, std::memory_order_acq_rel))
                        return;
                    if (!serverGuard || stopToken.stop_requested())
                        return;
                    if (state->complete) {
                        state->complete(formatAsyncPayload(
                            {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("tool_timeout")}},
                            true));
                    }
                });
                timeoutTimer->start(15000);

                self->m_handler(toolName, arguments, [state, serverGuard, stopToken, timeoutTimer](const QJsonObject &res) {
                    if (timeoutTimer) {
                        timeoutTimer->stop();
                        timeoutTimer->deleteLater();
                    }
                    if (state->settled.exchange(true, std::memory_order_acq_rel))
                        return;
                    if (!serverGuard || stopToken.stop_requested())
                        return;
                    if (state->complete) {
                        state->complete(formatAsyncPayload(res, !res.value(QStringLiteral("ok")).toBool(true)));
                    }
                });
            });
    }
}

bool McpLoopbackServer::start() {
    // SECURITY DEFAULT: Do not bind 127.0.0.1 TCP loopback unless explicitly opted in.
    if (m_identity.readEnv(QStringLiteral("ENABLE_LOOPBACK_TCP")) != QLatin1String("1"))
        return false;
    return m_server.startLoopbackHttp(m_stateDir, m_dataDir);
}

void McpLoopbackServer::stop() {
    m_server.stopLoopbackHttp();
}

int McpLoopbackServer::runStdioBridge(const AppIdentity &identity) {
    const QString envRt = identity.readEnv(QStringLiteral("RUNTIME_DIR"));
    const QString runtimeDir = envRt.isEmpty() ? OmarchyKit::Core::FsUtil::xdgRuntimeDir(identity.appId) : envRt;
    const QString envSock = identity.readEnv(QStringLiteral("MCP_SOCK"));
    const QString sockPath = envSock.isEmpty() ? (runtimeDir + QStringLiteral("/mcp.sock")) : envSock;

    QLocalSocket sock;
    bool sockExists = false;
    QString sockErr;
    if (omarchy::fs::connectVerifiedLocalSocket(sock, sockPath, 1500, &sockExists, &sockErr)) {
        const QString grantToken = qEnvironmentVariable("OMARCHY_RUNTIME_GRANT").trimmed();
        QString currentSessionId;
        QString currentProtocolVersion = qEnvironmentVariable("MCP_PROTOCOL_VERSION").trimmed();

        std::string line;
        QByteArray readBuf;
        while (std::getline(std::cin, line)) {
            const QByteArray raw = QByteArray::fromStdString(line).trimmed();
            if (raw.isEmpty())
                continue;
            QJsonParseError err {};
            QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
            if (err.error != QJsonParseError::NoError || !doc.isObject())
                continue;

            QJsonObject reqObj = doc.object();
            if (!grantToken.isEmpty() || !currentSessionId.isEmpty() || !currentProtocolVersion.isEmpty()) {
                QJsonObject params = reqObj.value(QStringLiteral("params")).toObject();
                QJsonObject meta = params.value(QStringLiteral("_meta")).toObject();
                if (!grantToken.isEmpty()) {
                    const QJsonDocument gDoc = QJsonDocument::fromJson(grantToken.toUtf8());
                    if (gDoc.isObject())
                        meta.insert(QStringLiteral("omarchy.dev/runtimeGrant"), gDoc.object());
                    else
                        meta.insert(QStringLiteral("omarchy.dev/runtimeGrant"), grantToken);
                }
                if (!currentSessionId.isEmpty() && !meta.contains(QStringLiteral("sessionId")))
                    meta.insert(QStringLiteral("sessionId"), currentSessionId);
                if (!currentProtocolVersion.isEmpty()
                    && !meta.contains(QString::fromLatin1(kMcpMetaProtocolVersion))
                    && !meta.contains(QStringLiteral("Mcp-Protocol-Version"))) {
                    meta.insert(QString::fromLatin1(kMcpMetaProtocolVersion), currentProtocolVersion);
                }
                params.insert(QStringLiteral("_meta"), meta);
                reqObj.insert(QStringLiteral("params"), params);
            }

            const bool isNotification = !reqObj.contains(QStringLiteral("id"));
            sock.write(QJsonDocument(reqObj).toJson(QJsonDocument::Compact) + '\n');
            sock.flush();
            if (isNotification)
                continue;

            while (!readBuf.contains('\n')) {
                if (!sock.waitForReadyRead(20000))
                    break;
                readBuf.append(sock.readAll());
            }
            const qsizetype nl = readBuf.indexOf('\n');
            if (nl >= 0) {
                const QByteArray resp = readBuf.left(nl).trimmed();
                readBuf.remove(0, nl + 1);
                if (!resp.isEmpty()) {
                    const QJsonObject respObj = QJsonDocument::fromJson(resp).object();
                    const QJsonObject resObj = respObj.value(QStringLiteral("result")).toObject();
                    const QString newProto = resObj.value(QStringLiteral("protocolVersion")).toString().trimmed();
                    const QString newSid = resObj.value(QStringLiteral("sessionId")).toString().trimmed();
                    if (!newProto.isEmpty()) {
                        currentProtocolVersion = newProto;
                        if (currentProtocolVersion == QLatin1String(kMcpVersion2026) && newSid.isEmpty())
                            currentSessionId.clear();
                    }
                    if (!newSid.isEmpty())
                        currentSessionId = newSid;
                    std::cout << resp.toStdString() << '\n' << std::flush;
                }
            }
        }
        return 0;
    }
    if (sockExists) {
        std::cerr << "omarchy-rocks --mcp-bridge: failed to verify/connect mcp socket: " << sockErr.toStdString() << '\n';
        return 1;
    }
    if (!qEnvironmentVariable("OMARCHY_RUNTIME_GRANT").trimmed().isEmpty()
        || !qEnvironmentVariable("HERDR_PANE_ID").trimmed().isEmpty()
        || !qEnvironmentVariable("HERDR_SOCKET_PATH").trimmed().isEmpty()) {
        std::cerr << "omarchy-rocks --mcp-bridge: refusing HTTP fallback while OMARCHY_RUNTIME_GRANT or HERDR_* is set without mcp.sock\n";
        return 1;
    }

    return McpServer::runStdioBridge(identity.toKitIdentity());
}
