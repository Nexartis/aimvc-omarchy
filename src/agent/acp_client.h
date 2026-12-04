#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <functional>

// Native C++20 Agent Client Protocol (ACP) stdio client for Omarchy OS agents
// (`agy acp`), mirroring dj-squircle-studio's OmarchyAcpBridge with zero API-key
// pasting and strict `session/request_permission` scoping to `bezz_*` / `omarchytv` MCP tools.
class AcpClient : public QObject {
    Q_OBJECT
public:
    explicit AcpClient(QObject *parent = nullptr);
    ~AcpClient() override;

    bool isConnected() const { return m_connected; }
    QString agentName() const { return m_agentName; }
    QString agentVersion() const { return m_agentVersion; }
    QString tierName() const { return m_tierName; }
    QString modelId() const { return m_modelId; }

    void connectAsync(const QString &workspaceDir, const QString &selfExePath, const QString &liveOrigin,
                      const QString &bearerToken, bool mcpAlreadyRegistered, bool mockMode = false);
    void disconnectClient();
    void sendPrompt(const QString &systemContext, const QString &userMessage);

    // Pure security helper exposed for unit testing.
    static bool isPermittedToolCall(const QJsonObject &toolCall);

signals:
    void connectedChanged();
    void chunkReceived(const QString &delta);
    void toolCallStarted(const QString &toolTitle);
    void promptCompleted(const QString &fullText);
    void promptFailed(const QString &error);

private:
    using RpcCallback = std::function<void(bool ok, const QJsonValue &result, const QString &error)>;

    void sendRpc(const QString &method, const QJsonObject &params, RpcCallback cb, int timeoutMs = 20000);
    void writeJsonLine(const QJsonObject &obj);
    void handleStdout();
    void handleMessage(const QJsonObject &msg);
    void handleSessionUpdate(const QJsonObject &params);
    void handlePermissionRequest(int id, const QJsonObject &params);

    QProcess *m_proc = nullptr;
    QByteArray m_readBuf;
    int m_nextId = 1;
    QHash<int, RpcCallback> m_pending;
    bool m_connected = false;
    bool m_mockMode = false;
    QString m_sessionId;
    QString m_agentName;
    QString m_agentVersion;
    QString m_tierName;
    QString m_modelId;
    QString m_accumulatedText;
};
