#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <functional>

#include "platform/app_identity.h"

// Embedded async loopback HTTP MCP server (`127.0.0.1:<port>/mcp`) hardened
// with constant-time 0600 bearer auth, loopback Host validation (anti DNS-
// rebinding), browser Origin rejection, and idle socket timeouts — plus a
// zero-dependency single-binary `--mcp-bridge` stdio mode.
class McpLoopbackServer : public QObject {
    Q_OBJECT
public:
    using ToolResponder = std::function<void(const QJsonObject &result)>;
    using AsyncToolHandler =
        std::function<void(const QString &toolName, const QJsonObject &arguments, ToolResponder respond)>;

    explicit McpLoopbackServer(const AppIdentity &identity = {}, const QString &stateDir = {},
                               const QString &dataDir = {}, QObject *parent = nullptr);
    ~McpLoopbackServer() override;

    void setTools(const QJsonArray &toolSpecs);
    void setAsyncToolHandler(AsyncToolHandler handler);

    bool start();
    void stop();

    bool isListening() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }
    QString origin() const;
    QString bearerToken() const { return m_token; }

    // Pure security helper exposed for unit tests.
    static bool isLoopbackHostHeader(const QByteArray &hostHeader, quint16 expectedPort);

    // Runs a thin stdin/stdout <-> loopback HTTP MCP bridge (`<app> --mcp-bridge`).
    static int runStdioBridge(const AppIdentity &identity = {});

private:
    QString loadOrCreateToken() const;
    void writeRuntimeJson() const;
    void removeRuntimeJson() const;
    void handleConnection(class QTcpSocket *socket);
    void processHttpRequest(class QTcpSocket *socket, const QByteArray &rawRequest);
    void dispatchJsonRpc(class QTcpSocket *socket, const QJsonObject &req);
    void sendHttpJson(class QTcpSocket *socket, int statusCode, const QByteArray &statusText, const QByteArray &body);

    AppIdentity m_identity;
    QString m_stateDir;
    QString m_dataDir;
    QString m_token;
    QTcpServer m_server;
    QJsonArray m_tools;
    AsyncToolHandler m_handler;
};
