#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <functional>

// Embedded loopback HTTP MCP server (`127.0.0.1:<port>/mcp`) with 0600 bearer
// token + runtime.json discovery, plus single-binary `--mcp-bridge` stdio mode
// so `agy mcp add omarchytv omarchytv --mcp-bridge` requires zero Node/Python!
class McpLoopbackServer : public QObject {
    Q_OBJECT
public:
    using ToolHandler = std::function<QJsonObject(const QString &toolName, const QJsonObject &arguments)>;

    explicit McpLoopbackServer(const QString &stateDir = {}, const QString &dataDir = {}, QObject *parent = nullptr);
    ~McpLoopbackServer() override;

    void setTools(const QJsonArray &toolSpecs);
    void setToolHandler(ToolHandler handler);

    bool start();
    void stop();

    bool isListening() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }
    QString origin() const;
    QString bearerToken() const { return m_token; }

    // Runs a thin stdin/stdout <-> loopback HTTP MCP bridge (for `omarchytv --mcp-bridge`).
    static int runStdioBridge();

private:
    QString loadOrCreateToken() const;
    void writeRuntimeJson() const;
    void removeRuntimeJson() const;
    void handleConnection(class QTcpSocket *socket);
    void processHttpRequest(class QTcpSocket *socket, const QByteArray &rawRequest);
    QJsonObject handleJsonRpc(const QJsonObject &req);
    void sendHttpJson(class QTcpSocket *socket, int statusCode, const QByteArray &statusText, const QByteArray &body);

    QString m_stateDir;
    QString m_dataDir;
    QString m_token;
    QTcpServer m_server;
    QJsonArray m_tools;
    ToolHandler m_handler;
};
