#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>

#include "platform/app_identity.h"

// Async headless CLI transport for Omarchy OS harnesses that do not speak ACP
// (`claude`, `codex`, `pi`), giving operators who prefer those agents zero-key
// Co-Drive support with scoped MCP config and strict timeout guards.
class HeadlessCliClient : public QObject {
    Q_OBJECT
public:
    struct CommandSpec {
        QString program;
        QStringList args;
        bool valid = false;
    };

    explicit HeadlessCliClient(const AppIdentity &identity = {}, QObject *parent = nullptr);
    ~HeadlessCliClient() override;

    bool isBusy() const { return m_proc != nullptr; }
    void cancel();
    void runPrompt(const QString &harnessId, const QString &modelId, const QString &workspaceDir,
                   const QString &selfExePath, const QString &liveOrigin, const QString &bearerToken,
                   const QString &systemContext, const QString &userMessage);

    // Pure command-builder helper exposed for unit tests.
    static CommandSpec buildCommandSpec(const QString &harnessId, const QString &modelId,
                                        const QString &mcpConfigPath, const QString &systemContext,
                                        const QString &userMessage, const AppIdentity &identity = {});

signals:
    void completed(const QString &fullText);
    void failed(const QString &error);

private:
    QString writeTempMcpConfig(const QString &workspaceDir, const QString &selfExePath,
                               const QString &liveOrigin, const QString &bearerToken) const;

    AppIdentity m_identity;
    QProcess *m_proc = nullptr;
    QTimer m_timeout;
};
