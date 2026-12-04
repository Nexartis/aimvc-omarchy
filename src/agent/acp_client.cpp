#include "agent/acp_client.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTimer>

AcpClient::AcpClient(QObject *parent) : QObject(parent) {}

AcpClient::~AcpClient() {
    disconnectClient();
}

bool AcpClient::isPermittedToolCall(const QJsonObject &toolCall) {
    const QString blob = QString::fromUtf8(QJsonDocument(toolCall).toJson(QJsonDocument::Compact)).toLower();
    const QString name = toolCall.value(QStringLiteral("name")).toString().toLower();
    const QString kind = toolCall.value(QStringLiteral("kind")).toString().toLower();

    // Only allow OmarchyTV's own MCP tools (which pass through Bezz's authority
    // gates) and read-only MCP schema lookups; deny arbitrary shell/file writes.
    if (blob.contains(QStringLiteral("bezz_")) || blob.contains(QStringLiteral("omarchytv")))
        return true;
    if ((name == QStringLiteral("read_file") || kind == QStringLiteral("read"))
        && blob.contains(QStringLiteral("/mcp/omarchytv/")))
        return true;
    return false;
}

void AcpClient::connectAsync(const QString &workspaceDir, const QString &selfExePath, const QString &liveOrigin,
                             const QString &bearerToken, bool mcpAlreadyRegistered, bool mockMode) {
    if (m_connected)
        return;

    m_mockMode = mockMode || qEnvironmentVariable("OMARCHYTV_MOCK_OMARCHY") == QStringLiteral("1");
    if (m_mockMode) {
        m_connected = true;
        m_sessionId = QStringLiteral("mock-acp-session");
        m_agentName = QStringLiteral("Antigravity ACP (Mock)");
        m_agentVersion = QStringLiteral("1.5.22");
        m_tierName = QStringLiteral("Omarchy OS");
        m_modelId = QStringLiteral("gemini-flash");
        emit connectedChanged();
        return;
    }

    const QString agyBin = QStandardPaths::findExecutable(QStringLiteral("agy"));
    if (agyBin.isEmpty()) {
        emit promptFailed(QStringLiteral("agy CLI not found on PATH"));
        return;
    }

    disconnectClient();
    QDir().mkpath(workspaceDir);

    m_proc = new QProcess(this);
    m_proc->setWorkingDirectory(workspaceDir);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!bearerToken.isEmpty())
        env.insert(QStringLiteral("OMARCHYTV_AGENT_OS_TOKEN"), bearerToken);
    if (!liveOrigin.isEmpty())
        env.insert(QStringLiteral("OMARCHYTV_LIVE_URL"), liveOrigin);
    m_proc->setProcessEnvironment(env);

    connect(m_proc, &QProcess::readyReadStandardOutput, this, &AcpClient::handleStdout);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this] {
        const auto callbacks = m_pending;
        m_pending.clear();
        for (const auto &cb : callbacks)
            cb(false, {}, QStringLiteral("acp_process_exited"));
        if (m_connected) {
            m_connected = false;
            m_sessionId.clear();
            emit connectedChanged();
        }
    });

    m_proc->start(agyBin, {QStringLiteral("acp")});
    if (!m_proc->waitForStarted(3000)) {
        disconnectClient();
        emit promptFailed(QStringLiteral("Failed to start agy acp"));
        return;
    }

    // Step 1: ACP initialize
    QJsonObject initParams;
    initParams.insert(QStringLiteral("protocolVersion"), 1);
    initParams.insert(QStringLiteral("clientCapabilities"), QJsonObject{});

    sendRpc(QStringLiteral("initialize"), initParams,
            [this, workspaceDir, selfExePath, liveOrigin, bearerToken, mcpAlreadyRegistered](
                bool ok, const QJsonValue &res, const QString &err) {
                if (!ok) {
                    disconnectClient();
                    emit promptFailed(QStringLiteral("ACP initialize failed: ") + err);
                    return;
                }
                const QJsonObject obj = res.toObject();
                const QJsonObject info = obj.value(QStringLiteral("agentInfo")).toObject();
                m_agentName = info.value(QStringLiteral("name")).toString(QStringLiteral("Antigravity ACP"));
                m_agentVersion = info.value(QStringLiteral("version")).toString(QStringLiteral("1.0"));

                // Step 2: session/new with scoped cwd & loopback MCP bridge if not already globally registered.
                QJsonArray mcpServers;
                if (!mcpAlreadyRegistered && !selfExePath.isEmpty()) {
                    QJsonArray envArr;
                    if (!bearerToken.isEmpty()) {
                        envArr.append(QJsonObject{
                            {QStringLiteral("name"), QStringLiteral("OMARCHYTV_AGENT_OS_TOKEN")},
                            {QStringLiteral("value"), bearerToken},
                        });
                    }
                    if (!liveOrigin.isEmpty()) {
                        envArr.append(QJsonObject{
                            {QStringLiteral("name"), QStringLiteral("OMARCHYTV_LIVE_URL")},
                            {QStringLiteral("value"), liveOrigin},
                        });
                    }
                    mcpServers.append(QJsonObject{
                        {QStringLiteral("name"), QStringLiteral("omarchytv")},
                        {QStringLiteral("command"), selfExePath},
                        {QStringLiteral("args"), QJsonArray{QStringLiteral("--mcp-bridge")}},
                        {QStringLiteral("env"), envArr},
                    });
                }

                QJsonObject sessParams;
                sessParams.insert(QStringLiteral("cwd"), workspaceDir);
                sessParams.insert(QStringLiteral("mcpServers"), mcpServers);

                sendRpc(QStringLiteral("session/new"), sessParams,
                        [this](bool sOk, const QJsonValue &sRes, const QString &sErr) {
                            if (!sOk) {
                                disconnectClient();
                                emit promptFailed(QStringLiteral("ACP session/new failed: ") + sErr);
                                return;
                            }
                            const QJsonObject sObj = sRes.toObject();
                            m_sessionId = sObj.value(QStringLiteral("sessionId")).toString();
                            if (m_sessionId.isEmpty()) {
                                disconnectClient();
                                emit promptFailed(QStringLiteral("ACP session missing sessionId"));
                                return;
                            }
                            const QJsonObject models = sObj.value(QStringLiteral("models")).toObject();
                            m_modelId = models.value(QStringLiteral("currentModelId")).toString();
                            const QJsonObject meta = sObj.value(QStringLiteral("_meta")).toObject();
                            m_tierName = meta.value(QStringLiteral("antigravity"))
                                             .toObject()
                                             .value(QStringLiteral("tier"))
                                             .toObject()
                                             .value(QStringLiteral("name"))
                                             .toString();

                            // Best-effort low reasoning effort for snappy TV curator turns.
                            sendRpc(QStringLiteral("session/set_config_option"),
                                    QJsonObject{
                                        {QStringLiteral("sessionId"), m_sessionId},
                                        {QStringLiteral("configId"), QStringLiteral("thought_level")},
                                        {QStringLiteral("value"), QStringLiteral("low")},
                                    },
                                    [](bool, const QJsonValue &, const QString &) {}, 3000);

                            m_connected = true;
                            emit connectedChanged();
                        },
                        25000);
            },
            15000);
}

void AcpClient::disconnectClient() {
    m_pending.clear();
    m_readBuf.clear();
    m_sessionId.clear();
    if (m_proc) {
        m_proc->disconnect();
        if (m_proc->state() != QProcess::NotRunning) {
            m_proc->terminate();
            if (!m_proc->waitForFinished(800))
                m_proc->kill();
        }
        m_proc->deleteLater();
        m_proc = nullptr;
    }
    if (m_connected) {
        m_connected = false;
        emit connectedChanged();
    }
}

void AcpClient::sendPrompt(const QString &systemContext, const QString &userMessage) {
    if (m_mockMode && m_connected) {
        QTimer::singleShot(40, this, [this, userMessage] {
            const QString reply = QStringLiteral("Bezz (OS Agent): Ready to curate \"%1\".").arg(userMessage);
            emit chunkReceived(reply);
            emit promptCompleted(reply);
        });
        return;
    }
    if (!m_connected || m_sessionId.isEmpty() || !m_proc) {
        emit promptFailed(QStringLiteral("ACP session is not connected"));
        return;
    }

    m_accumulatedText.clear();
    const QString fullPrompt = systemContext + QStringLiteral("\n\nOperator request: ") + userMessage;
    QJsonArray content;
    content.append(QJsonObject{
        {QStringLiteral("type"), QStringLiteral("text")},
        {QStringLiteral("text"), fullPrompt},
    });

    QJsonObject params;
    params.insert(QStringLiteral("sessionId"), m_sessionId);
    params.insert(QStringLiteral("prompt"), content);

    sendRpc(QStringLiteral("session/prompt"), params,
            [this](bool ok, const QJsonValue &, const QString &err) {
                if (!ok)
                    emit promptFailed(err);
                else
                    emit promptCompleted(m_accumulatedText.trimmed());
            },
            60000);
}

void AcpClient::sendRpc(const QString &method, const QJsonObject &params, RpcCallback cb, int timeoutMs) {
    if (!m_proc) {
        cb(false, {}, QStringLiteral("acp_not_started"));
        return;
    }
    const int id = m_nextId++;
    m_pending.insert(id, cb);
    QTimer::singleShot(timeoutMs, this, [this, id, method] {
        if (auto it = m_pending.find(id); it != m_pending.end()) {
            const RpcCallback fn = it.value();
            m_pending.erase(it);
            fn(false, {}, QStringLiteral("acp_timeout:") + method);
        }
    });
    writeJsonLine(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params},
    });
}

void AcpClient::writeJsonLine(const QJsonObject &obj) {
    if (!m_proc)
        return;
    m_proc->write(QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n');
}

void AcpClient::handleStdout() {
    if (!m_proc)
        return;
    m_readBuf.append(m_proc->readAllStandardOutput());
    while (true) {
        const qsizetype nl = m_readBuf.indexOf('\n');
        if (nl < 0)
            break;
        const QByteArray line = m_readBuf.left(nl).trimmed();
        m_readBuf.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
        if (err.error == QJsonParseError::NoError && doc.isObject())
            handleMessage(doc.object());
    }
}

void AcpClient::handleMessage(const QJsonObject &msg) {
    const QString method = msg.value(QStringLiteral("method")).toString();
    const bool hasId = msg.contains(QStringLiteral("id")) && msg.value(QStringLiteral("id")).isDouble();
    const int id = hasId ? msg.value(QStringLiteral("id")).toInt() : -1;

    if (hasId && method.isEmpty()) {
        if (auto it = m_pending.find(id); it != m_pending.end()) {
            const RpcCallback fn = it.value();
            m_pending.erase(it);
            if (msg.contains(QStringLiteral("error"))) {
                const QString errMsg = msg.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(QStringLiteral("acp_rpc_error"));
                fn(false, {}, errMsg);
            } else {
                fn(true, msg.value(QStringLiteral("result")), {});
            }
        }
        return;
    }

    if (method == QStringLiteral("session/update"))
        handleSessionUpdate(msg.value(QStringLiteral("params")).toObject());
    else if (method == QStringLiteral("session/request_permission") && hasId)
        handlePermissionRequest(id, msg.value(QStringLiteral("params")).toObject());
}

void AcpClient::handleSessionUpdate(const QJsonObject &params) {
    const QJsonObject update = params.contains(QStringLiteral("update"))
                                   ? params.value(QStringLiteral("update")).toObject()
                                   : params;
    const QString kind = update.value(QStringLiteral("sessionUpdate"))
                             .toString(update.value(QStringLiteral("type")).toString());

    if (kind == QStringLiteral("agent_message_chunk") || kind == QStringLiteral("text")) {
        QString text = update.value(QStringLiteral("content")).toObject().value(QStringLiteral("text")).toString();
        if (text.isEmpty())
            text = update.value(QStringLiteral("text")).toString();
        if (!text.isEmpty()) {
            m_accumulatedText += text;
            emit chunkReceived(text);
        }
    } else if (kind == QStringLiteral("tool_call")) {
        const QString title = update.value(QStringLiteral("title"))
                                  .toString(update.value(QStringLiteral("toolCallId")).toString(QStringLiteral("bezz_tool")));
        emit toolCallStarted(title);
    }
}

void AcpClient::handlePermissionRequest(int id, const QJsonObject &params) {
    const QJsonObject toolCall = params.value(QStringLiteral("toolCall")).toObject();
    const QJsonArray options = params.value(QStringLiteral("options")).toArray();

    QString allowId;
    QString rejectId;
    for (const QJsonValue &v : options) {
        const QJsonObject opt = v.toObject();
        const QString kind = opt.value(QStringLiteral("kind")).toString();
        const QString optId = opt.value(QStringLiteral("optionId")).toString();
        if (allowId.isEmpty() && (kind == QStringLiteral("allow_once") || kind == QStringLiteral("allow_always")))
            allowId = optId;
        if (rejectId.isEmpty() && (kind == QStringLiteral("reject_once") || kind == QStringLiteral("reject_always")))
            rejectId = optId;
    }

    const QString chosen = isPermittedToolCall(toolCall) ? allowId : rejectId;
    QJsonObject outcome;
    if (!chosen.isEmpty()) {
        outcome.insert(QStringLiteral("outcome"), QStringLiteral("selected"));
        outcome.insert(QStringLiteral("optionId"), chosen);
    } else {
        outcome.insert(QStringLiteral("outcome"), QStringLiteral("cancelled"));
    }

    writeJsonLine(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("result"), QJsonObject{{QStringLiteral("outcome"), outcome}}},
    });
}
