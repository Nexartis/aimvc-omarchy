#include "agent/cli_agent_client.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>

#include "platform/fs_util.h"

HeadlessCliClient::HeadlessCliClient(const AppIdentity &identity, QObject *parent)
    : QObject(parent), m_identity(identity) {
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(45000);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        cancel();
        emit failed(QStringLiteral("CLI agent timed out"));
    });
}

HeadlessCliClient::~HeadlessCliClient() {
    cancel();
}

void HeadlessCliClient::cancel() {
    m_timeout.stop();
    if (m_proc) {
        m_proc->disconnect();
        if (m_proc->state() != QProcess::NotRunning) {
            m_proc->terminate();
            if (!m_proc->waitForFinished(600))
                m_proc->kill();
        }
        m_proc->deleteLater();
        m_proc = nullptr;
    }
}

HeadlessCliClient::CommandSpec HeadlessCliClient::buildCommandSpec(const QString &harnessId, const QString &modelId,
                                                                   const QString &mcpConfigPath,
                                                                   const QString &systemContext,
                                                                   const QString &userMessage,
                                                                   const AppIdentity &identity) {
    CommandSpec spec;
    const QString id = harnessId.trimmed().toLower();
    static const QRegularExpression safeModelRe(QStringLiteral(R"(^[A-Za-z0-9][A-Za-z0-9._:/@-]{0,127}$)"));
    const QString safeModel = safeModelRe.match(modelId.trimmed()).hasMatch() ? modelId.trimmed() : QString();
    if (id == QStringLiteral("claude")) {
        spec.program = QStringLiteral("claude");
        spec.args << QStringLiteral("-p") << QStringLiteral("--output-format") << QStringLiteral("text");
        if (!systemContext.isEmpty())
            spec.args << QStringLiteral("--append-system-prompt") << systemContext;
        if (!safeModel.isEmpty())
            spec.args << QStringLiteral("--model") << safeModel;
        if (!mcpConfigPath.isEmpty()) {
            const QString allowedTools = QStringLiteral("mcp__") + identity.mcpServerName
                                         + QStringLiteral("__") + identity.toolPrefix + QLatin1Char('*');
            spec.args << QStringLiteral("--strict-mcp-config")
                      << QStringLiteral("--mcp-config") << mcpConfigPath
                      << QStringLiteral("--allowedTools") << allowedTools;
        }
        spec.args << QStringLiteral("--") << userMessage;
        spec.valid = true;
    } else if (id == QStringLiteral("codex")) {
        spec.program = QStringLiteral("codex");
        spec.args << QStringLiteral("exec") << QStringLiteral("--skip-git-repo-check")
                  << QStringLiteral("--sandbox") << QStringLiteral("read-only");
        if (!safeModel.isEmpty())
            spec.args << QStringLiteral("--model") << safeModel;
        spec.args << QStringLiteral("--") << (systemContext + QStringLiteral("\n\nOperator request: ") + userMessage);
        spec.valid = true;
    } else if (id == QStringLiteral("pi")) {
        spec.program = QStringLiteral("pi");
        spec.args << QStringLiteral("-p");
        if (!systemContext.isEmpty())
            spec.args << QStringLiteral("--system-prompt") << systemContext;
        if (!safeModel.isEmpty())
            spec.args << QStringLiteral("--model") << safeModel;
        spec.args << QStringLiteral("--") << userMessage;
        spec.valid = true;
    }
    return spec;
}

QString HeadlessCliClient::writeTempMcpConfig(const QString &workspaceDir, const QString &selfExePath,
                                              const QString &liveOrigin, const QString &bearerToken) const {
    if (selfExePath.isEmpty())
        return QString();
    QJsonObject env;
    if (!bearerToken.isEmpty())
        env.insert(m_identity.envTokenVar, bearerToken);
    if (!liveOrigin.isEmpty())
        env.insert(m_identity.envLiveUrlVar, liveOrigin);

    QJsonObject server;
    server.insert(QStringLiteral("command"), selfExePath);
    server.insert(QStringLiteral("args"), QJsonArray{QStringLiteral("--mcp-bridge")});
    server.insert(QStringLiteral("env"), env);

    QJsonObject root;
    root.insert(QStringLiteral("mcpServers"), QJsonObject{{m_identity.mcpServerName, server}});

    const QString path = workspaceDir + QStringLiteral("/mcp-config.json");
    if (!omarchy::fs::writeAtomicFile(path, QJsonDocument(root).toJson(QJsonDocument::Compact), /*ownerOnly=*/true))
        return QString();
    return path;
}

void HeadlessCliClient::runPrompt(const QString &harnessId, const QString &modelId, const QString &workspaceDir,
                                  const QString &selfExePath, const QString &liveOrigin, const QString &bearerToken,
                                  const QString &systemContext, const QString &userMessage) {
    cancel();
    QDir().mkpath(workspaceDir);

    const QString normHarness = harnessId.trimmed().toLower();
    const QString mcpCfg = normHarness == QStringLiteral("claude")
                               ? writeTempMcpConfig(workspaceDir, selfExePath, liveOrigin, bearerToken)
                               : QString();
    const CommandSpec spec = buildCommandSpec(harnessId, modelId, mcpCfg, systemContext, userMessage, m_identity);
    if (!spec.valid) {
        emit failed(QStringLiteral("Unsupported CLI harness: ") + harnessId);
        return;
    }

    const QString bin = QStandardPaths::findExecutable(spec.program);
    if (bin.isEmpty()) {
        emit failed(spec.program + QStringLiteral(" CLI not found on PATH"));
        return;
    }

    m_proc = new QProcess(this);
    m_proc->setWorkingDirectory(workspaceDir);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!bearerToken.isEmpty())
        env.insert(m_identity.envTokenVar, bearerToken);
    if (!liveOrigin.isEmpty())
        env.insert(m_identity.envLiveUrlVar, liveOrigin);
    m_proc->setProcessEnvironment(env);

    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status) {
                m_timeout.stop();
                const QString out = m_proc ? QString::fromUtf8(m_proc->readAllStandardOutput()).trimmed() : QString();
                const QString err = m_proc ? QString::fromUtf8(m_proc->readAllStandardError()).trimmed() : QString();
                if (m_proc) {
                    m_proc->deleteLater();
                    m_proc = nullptr;
                }
                if (status == QProcess::NormalExit && code == 0 && !out.isEmpty())
                    emit completed(out);
                else
                    emit failed(err.isEmpty() ? QStringLiteral("CLI agent returned no output") : err.left(180));
            });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        cancel();
        emit failed(QStringLiteral("Failed to launch CLI agent"));
    });

    m_timeout.start();
    m_proc->start(bin, spec.args);
}
