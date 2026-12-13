#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <functional>

#include "omarchy_kit/agent_mesh/action_gate.hpp"
#include "omarchy_kit/agent_mesh/mcp_server.hpp"
#include "omarchy_kit/agent_mesh/sqlite_store.hpp"
#include "platform/app_identity.h"

// Dual-spec MCP Server adapter (2025-11-25 stateful + 2026-07-28 stateless core,
// 1:N mcp_tasks, MRTR pending-elicitations, ActionGate ExceptionGate).
// Security default: 127.0.0.1 loopback TCP listener is DISABLED unless
// OMARCHY_ROCKS_ENABLE_LOOPBACK_TCP=1 (or AIMVC_ENABLE_LOOPBACK_TCP=1).
class McpLoopbackServer : public QObject {
    Q_OBJECT

public:
    using ToolResponder = std::function<void(const QJsonObject &result)>;
    using AsyncToolHandler =
        std::function<void(const QString &toolName, const QJsonObject &arguments, ToolResponder respond)>;

    explicit McpLoopbackServer(const AppIdentity &identity = {}, const QString &stateDir = {},
                               const QString &dataDir = {}, QObject *parent = nullptr);
    ~McpLoopbackServer() override;

    void setStore(OmarchyKit::AgentMesh::SqliteStore *store);
    void setActionGate(OmarchyKit::AgentMesh::ActionGate *gate);
    void setTools(const QJsonArray &toolSpecs);
    void setAsyncToolHandler(AsyncToolHandler handler);

    OmarchyKit::AgentMesh::McpServer &rawServer() { return m_server; }
    const OmarchyKit::AgentMesh::McpServer &rawServer() const { return m_server; }

    void handleJsonRpcAsync(
        const QJsonObject &request,
        const OmarchyKit::AgentMesh::McpRequestContext &ctx,
        std::function<void(const QJsonObject &resp)> respond,
        std::function<void(const QString &method, const QJsonObject &params)> notify = {}
    );

    bool start();
    void stop();

    bool isListening() const { return m_server.isLoopbackListening(); }
    quint16 port() const { return m_server.loopbackPort(); }
    QString origin() const { return m_server.loopbackOrigin(); }
    QString bearerToken() const { return m_server.bearerToken(); }

    static bool isLoopbackHostHeader(const QByteArray &hostHeader, quint16 expectedPort) {
        return OmarchyKit::AgentMesh::McpServer::isLoopbackHostHeader(hostHeader, expectedPort);
    }

    static int runStdioBridge(const AppIdentity &identity = {});

signals:
    void exceptionGateTriggered(const QString &challengeId, const QString &toolName, const QJsonObject &arguments);
    void elicitationTriggered(const QJsonObject &elicitation);

private:
    AppIdentity m_identity;
    QString m_stateDir;
    QString m_dataDir;
    OmarchyKit::AgentMesh::ActionGate *m_gate = nullptr;
    OmarchyKit::AgentMesh::McpServer m_server;
    AsyncToolHandler m_handler;
};
