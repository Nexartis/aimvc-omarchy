#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QString>
#include <functional>

#include "omarchy_kit/agent_mesh/action_gate.hpp"
#include "omarchy_kit/agent_mesh/mcp_server.hpp"
#include "omarchy_kit/agent_mesh/sqlite_store.hpp"
#include "omarchy_kit/core/peer_provenance.hpp"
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

    // RAII scope binding `_meta["io.omarchy/exceptionGateChallengeId"]` across synchronous MCP dispatch.
    class ScopedApprovedChallengeId {
    public:
        explicit ScopedApprovedChallengeId(const QString &challengeId);
        ~ScopedApprovedChallengeId();
        ScopedApprovedChallengeId(const ScopedApprovedChallengeId &) = delete;
        ScopedApprovedChallengeId &operator=(const ScopedApprovedChallengeId &) = delete;

    private:
        QString m_previous;
    };

    static QString currentApprovedChallengeId();
    static QString extractApprovedChallengeId(const QJsonObject &params);
    static QString computeExceptionGateProposalDigest(
        const QString &challengeId,
        const QString &toolName,
        const QJsonObject &args,
        bool destructive = true
    );
    static OmarchyKit::AgentMesh::GateVerdict checkExceptionGateWithMetaChallenge(
        OmarchyKit::AgentMesh::ActionGate &gate,
        const QString &toolName,
        const QJsonObject &args,
        const OmarchyKit::Core::PeerProvenance &provenance,
        bool destructive = true,
        const QString &approvedChallengeId = {}
    );
    static bool hasRestrictedAttenuationEnv(const AppIdentity &identity);
    static int runVerifiedSocketStdioBridge(QLocalSocket &sock);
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
