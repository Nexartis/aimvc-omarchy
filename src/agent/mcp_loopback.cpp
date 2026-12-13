#include "agent/mcp_loopback.h"

#include "omarchy_kit/core/fs_util.hpp"
#include "platform/fs_util.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QSet>
#include <QTimer>

#include <iostream>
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

void McpLoopbackServer::setTools(const QJsonArray &toolSpecs) {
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

        m_server.registerTool(spec, [this](const QString &toolName, const QJsonObject &arguments, const McpRequestContext &ctx) -> McpToolOutcome {
            if (toolName == QLatin1String("bezz_merge_playlists") && arguments.value(QStringLiteral("removeSource")).toBool(false)) {
                if (!m_gate) {
                    return McpServer::makeCompleted({
                        {QStringLiteral("ok"), false},
                        {QStringLiteral("error"), QStringLiteral("exception_gate_unavailable")},
                        {QStringLiteral("a2a_task_state"), QStringLiteral("TASK_STATE_AUTH_REQUIRED")},
                    }, true);
                }
                const GateVerdict spoof = m_gate->checkMcpToolCallSpoofGuard(
                    GateTier::ExceptionGate, toolName, arguments, ctx.provenance);
                if (!spoof.allowed) {
                    const GateChallenge ch = m_gate->createChallenge(GateChallengeRequest{
                        GateTier::ExceptionGate,
                        toolName,
                        QStringLiteral("destructive"),
                        QStringLiteral("personal"),
                        QStringLiteral("mcp.tool:") + toolName,
                        QStringLiteral("Trusted UI approval required for destructive merge"),
                        arguments,
                    });
                    emit exceptionGateTriggered(ch.challengeId, toolName, arguments);
                    return McpServer::makeCompleted({
                        {QStringLiteral("ok"), false},
                        {QStringLiteral("error"), QStringLiteral("exception_gate_required")},
                        {QStringLiteral("challenge_id"), ch.challengeId},
                        {QStringLiteral("a2a_task_state"), QStringLiteral("TASK_STATE_AUTH_REQUIRED")},
                    }, true);
                }
            }

            if (toolName == QLatin1String("bezz_create_smart_channel")
                && arguments.value(QStringLiteral("title")).toString().trimmed().isEmpty()
                && !arguments.value(QStringLiteral("items")).toArray().isEmpty()) {
                QJsonObject mergedArgs = arguments;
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
                    emit elicitationTriggered(el.elicitation.toJson());
                    return el;
                }
                mergedArgs.insert(QStringLiteral("title"), acceptedTitle);
                if (m_handler) {
                    std::optional<QJsonObject> resultOut;
                    QEventLoop loop;
                    QTimer timer;
                    timer.setSingleShot(true);
                    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
                    timer.start(15000);
                    m_handler(toolName, mergedArgs, [&resultOut, &loop](const QJsonObject &res) {
                        resultOut = res;
                        loop.quit();
                    });
                    if (!resultOut.has_value())
                        loop.exec();
                    if (!resultOut.has_value())
                        return McpServer::makeCompleted({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("tool_timeout")}}, true);
                    return McpServer::makeCompleted(*resultOut, !resultOut->value(QStringLiteral("ok")).toBool(true));
                }
            }

            if (toolName == QLatin1String("bezz_publish_playlist")
                && arguments.value(QStringLiteral("elicitUrl")).toBool(false)) {
                McpToolOutcome el = McpServer::makeUrlElicitation(
                    QStringLiteral("Complete Omarchy Rocks Community Hub sign-in to publish playlists"),
                    QStringLiteral("https://omarchyrocks.com/enroll"));
                emit elicitationTriggered(el.elicitation.toJson());
                return el;
            }

            if (!m_handler) {
                return McpServer::makeCompleted({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no_handler")}}, true);
            }

            std::optional<QJsonObject> resultOut;
            QEventLoop loop;
            QTimer timer;
            timer.setSingleShot(true);
            QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
            timer.start(15000);
            m_handler(toolName, arguments, [&resultOut, &loop](const QJsonObject &res) {
                resultOut = res;
                if (loop.isRunning())
                    loop.quit();
            });
            if (!resultOut.has_value())
                loop.exec();
            if (!resultOut.has_value())
                return McpServer::makeCompleted({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("tool_timeout")}}, true);
            return McpServer::makeCompleted(*resultOut, !resultOut->value(QStringLiteral("ok")).toBool(true));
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
    const QString runtimeDir = OmarchyKit::Core::FsUtil::xdgRuntimeDir(identity.appId);
    const QString envSock = identity.readEnv(QStringLiteral("MCP_SOCK"));
    const QString sockPath = envSock.isEmpty() ? (runtimeDir + QStringLiteral("/mcp.sock")) : envSock;

    if (QFileInfo::exists(sockPath)) {
        QLocalSocket sock;
        sock.connectToServer(sockPath);
        if (sock.waitForConnected(1500)) {
            const QString herdrPane = qEnvironmentVariable("HERDR_PANE_ID").trimmed();
            const QString herdrSock = qEnvironmentVariable("HERDR_SOCKET_PATH").trimmed();
            const QString grantToken = qEnvironmentVariable("OMARCHY_RUNTIME_GRANT").trimmed();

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
                if (!herdrPane.isEmpty() || !herdrSock.isEmpty() || !grantToken.isEmpty()) {
                    QJsonObject params = reqObj.value(QStringLiteral("params")).toObject();
                    QJsonObject meta = params.value(QStringLiteral("_meta")).toObject();
                    if (!herdrPane.isEmpty() || !herdrSock.isEmpty()) {
                        meta.insert(QStringLiteral("omarchy.dev/herdr"), QJsonObject{
                            {QStringLiteral("pane_id"), herdrPane},
                            {QStringLiteral("socket_path"), herdrSock},
                        });
                    }
                    if (!grantToken.isEmpty()) {
                        const QJsonDocument gDoc = QJsonDocument::fromJson(grantToken.toUtf8());
                        if (gDoc.isObject())
                            meta.insert(QStringLiteral("omarchy.dev/runtimeGrant"), gDoc.object());
                        else
                            meta.insert(QStringLiteral("omarchy.dev/runtimeGrant"), grantToken);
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
                    if (!resp.isEmpty())
                        std::cout << resp.toStdString() << '\n' << std::flush;
                }
            }
            return 0;
        }
    }

    return McpServer::runStdioBridge(identity.toKitIdentity());
}
