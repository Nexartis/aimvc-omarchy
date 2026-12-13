#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <functional>

#include "platform/app_identity.h"

// Native C++17 Agent Client Protocol (ACP) stdio client for Omarchy OS agents
// (`agy acp`). Reuses the operator's authenticated OS agent subscription with
// zero API-key pasting and strict structured tool-call permission scoping.
class AcpClient : public QObject {
    Q_OBJECT
public:
    explicit AcpClient(const AppIdentity &identity = {}, QObject *parent = nullptr);
    ~AcpClient() override;

    bool isConnected() const { return m_connected; }
    QString activeHarness() const { return m_activeHarness; }
    QString agentName() const { return m_agentName; }
    QString agentVersion() const { return m_agentVersion; }
    QString tierName() const { return m_tierName; }
    QString modelId() const { return m_modelId; }
    QVariantList availableModels() const { return m_availableModels; }

    void connectAsync(const QString &harness, const QString &workspaceDir, const QString &selfExePath,
                      const QString &liveOrigin, const QString &bearerToken, bool mcpAlreadyRegistered,
                      const QString &preferredModel = {}, bool mockMode = false);
    void setModel(const QString &modelId);
    void disconnectClient();
    void sendPrompt(const QString &systemContext, const QString &userMessage);

    // Pure security boundary helper exposed for unit tests.
    static bool isPermittedToolCall(const QJsonObject &toolCall,
                                    const QString &toolPrefix = QStringLiteral("bezz_"),
                                    const QString &mcpServerName = QStringLiteral("omarchy-rocks"));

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
    void handlePermissionRequest(const QJsonValue &id, const QJsonObject &params);

    AppIdentity m_identity;
    QProcess *m_proc = nullptr;
    QByteArray m_readBuf;
    int m_nextId = 1;
    QHash<int, RpcCallback> m_pending;
    bool m_connected = false;
    bool m_mockMode = false;
    QString m_sessionId;
    QString m_activeHarness;
    QString m_agentName;
    QString m_agentVersion;
    QString m_tierName;
    QString m_modelId;
    QVariantList m_availableModels;
    QString m_accumulatedText;
};
