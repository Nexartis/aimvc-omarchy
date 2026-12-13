#include "agent/acp_client.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTimer>

AcpClient::AcpClient(const AppIdentity &identity, QObject *parent) : QObject(parent), m_identity(identity) {}

AcpClient::~AcpClient() {
    disconnectClient();
}

namespace {

QJsonObject extractToolArgs(const QJsonObject &toolCall) {
    for (const char *key : {"arguments", "args", "rawInput"}) {
        const QJsonValue v = toolCall.value(QLatin1String(key));
        if (v.isObject() && !v.toObject().isEmpty())
            return v.toObject();
    }
    return {};
}

QString resolveCanonicalOrAncestorPath(const QString &rawPath) {
    const QFileInfo fi(rawPath);
    if (!fi.isAbsolute())
        return {};
    if (fi.exists())
        return fi.canonicalFilePath();
    if (fi.isSymLink())
        return {};
    QString cur = QDir::cleanPath(fi.absoluteFilePath());
    QStringList tailParts;
    while (!cur.isEmpty() && cur != QStringLiteral("/") && !QFileInfo::exists(cur)) {
        const QFileInfo curFi(cur);
        if (curFi.isSymLink())
            return {};
        tailParts.prepend(curFi.fileName());
        const QString parent = curFi.path();
        if (parent == cur)
            break;
        cur = parent;
    }
    const QString canonAncestor = QFileInfo(cur).canonicalFilePath();
    if (canonAncestor.isEmpty())
        return {};
    if (tailParts.isEmpty())
        return canonAncestor;
    return QDir::cleanPath(canonAncestor + QLatin1Char('/') + tailParts.join(QLatin1Char('/')));
}

QStringList allowedMcpServerRoots(const QString &server) {
    if (server.isEmpty() || server.contains(QLatin1Char('/')) || server.contains(QStringLiteral("..")))
        return {};
    QStringList candidates;
    const QString home = QDir::homePath();
    if (!home.isEmpty()) {
        candidates << (home + QStringLiteral("/.gemini/antigravity-cli/mcp/") + server)
                   << (home + QStringLiteral("/.gemini/antigravity/mcp/") + server)
                   << (home + QStringLiteral("/.gemini/config/mcp/") + server);
    }
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (!cfg.isEmpty()) {
        candidates << (cfg + QStringLiteral("/mcp/") + server)
                   << (cfg + QStringLiteral("/opencode/mcp/") + server);
    }
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (!data.isEmpty()) {
        candidates << (data + QStringLiteral("/mcp/") + server)
                   << (data + QStringLiteral("/opencode/mcp/") + server);
    }
    QStringList resolvedRoots;
    for (const QString &cand : candidates) {
        const QString r = resolveCanonicalOrAncestorPath(cand);
        if (!r.isEmpty() && r != QStringLiteral("/"))
            resolvedRoots.append(r.endsWith(QLatin1Char('/')) ? r : (r + QLatin1Char('/')));
    }
    return resolvedRoots;
}

} // namespace

bool AcpClient::isPermittedToolCall(const QJsonObject &toolCall, const QString &toolPrefix,
                                    const QString &mcpServerName) {
    const QString name = toolCall.value(QStringLiteral("name")).toString().trimmed().toLower();
    const QString title = toolCall.value(QStringLiteral("title")).toString().trimmed().toLower();
    const QString effectiveName = !name.isEmpty() ? name : title;
    const QString prefix = toolPrefix.toLower();
    const QString server = mcpServerName.trimmed().toLower();
    QStringList allowedServers;
    if (!server.isEmpty()) {
        allowedServers.append(server);
        if (server == QStringLiteral("omarchy-rocks"))
            allowedServers.append(QStringLiteral("aimvc"));
    }

    // Never permit shell execution, arbitrary file writes, or unknown unnamed calls —
    // even if their arguments mention our server or tool prefix!
    static const QStringList kDeniedTools{
        QStringLiteral("run_command"), QStringLiteral("bash"),       QStringLiteral("shell"),
        QStringLiteral("exec"),        QStringLiteral("terminal"),   QStringLiteral("write_file"),
        QStringLiteral("edit_file"),   QStringLiteral("delete_file"), QStringLiteral("patch_file"),
    };
    if (effectiveName.isEmpty() || kDeniedTools.contains(effectiveName))
        return false;

    auto isAllowedInnerTool = [&](const QString &inner) -> bool {
        if (inner.isEmpty() || kDeniedTools.contains(inner))
            return false;
        if (!prefix.isEmpty()) {
            if (!inner.startsWith(prefix))
                return false;
            const QString tail = inner.mid(prefix.size());
            if (tail.isEmpty() || kDeniedTools.contains(tail))
                return false;
        }
        return true;
    };

    // 1. Direct MCP tool matching this app's prefix or server-namespaced MCP prefixes
    //    (Claude/OpenCode use `mcp__<server>__<prefix>*`; Antigravity ACP inline servers use `mcp_<server>_<prefix>*`).
    if (!prefix.isEmpty() && effectiveName.startsWith(prefix))
        return isAllowedInnerTool(effectiveName);
    for (const QString &srv : allowedServers) {
        const QStringList namespaces{
            QStringLiteral("mcp__") + srv + QStringLiteral("__"),
            QStringLiteral("mcp_") + srv + QLatin1Char('_'),
            srv + QStringLiteral("__"),
            srv + QLatin1Char('_'),
        };
        for (const QString &ns : namespaces) {
            if (effectiveName.startsWith(ns))
                return isAllowedInnerTool(effectiveName.mid(ns.size()));
        }
    }

    const QJsonObject args = extractToolArgs(toolCall);

    // 2. Generic `call_mcp_tool` wrapper strictly scoped to this app's MCP server & toolPrefix.
    if (effectiveName == QStringLiteral("call_mcp_tool")) {
        const QString srv = args.value(QStringLiteral("ServerName"))
                                .toString(args.value(QStringLiteral("serverName")).toString())
                                .trimmed()
                                .toLower();
        const QString innerTool = args.value(QStringLiteral("ToolName"))
                                      .toString(args.value(QStringLiteral("toolName")).toString())
                                      .trimmed()
                                      .toLower();
        return !srv.isEmpty() && allowedServers.contains(srv) && isAllowedInnerTool(innerTool);
    }

    // 3. Read-only MCP schema lookup strictly anchored to canonical app-data / config MCP roots
    //    (rejecting arbitrary `/tmp/mcp/<server>/...` paths and symlink escapes).
    if (effectiveName == QStringLiteral("read_file")) {
        const QString path = args.value(QStringLiteral("Path"))
                                 .toString(args.value(QStringLiteral("path"))
                                               .toString(toolCall.value(QStringLiteral("path")).toString()))
                                 .trimmed();
        if (path.isEmpty() || path.contains(QStringLiteral("..")) || !QFileInfo(path).isAbsolute())
            return false;
        const QString resolvedPath = resolveCanonicalOrAncestorPath(path);
        if (resolvedPath.isEmpty())
            return false;
        const QString lowerResolved = resolvedPath.toLower();
        const bool allowedExt = lowerResolved.endsWith(QStringLiteral(".json"))
                                || lowerResolved.endsWith(QStringLiteral("/instructions.md"));
        if (!allowedExt)
            return false;
        for (const QString &srv : allowedServers) {
            const QStringList roots = allowedMcpServerRoots(srv);
            for (const QString &root : roots) {
                if (lowerResolved.startsWith(root.toLower()))
                    return true;
            }
        }
        return false;
    }

    return false;
}

void AcpClient::connectAsync(const QString &harness, const QString &workspaceDir, const QString &selfExePath,
                             const QString &liveOrigin, const QString &bearerToken, bool mcpAlreadyRegistered,
                             const QString &preferredModel, bool mockMode) {
    const QString targetHarness = harness.trimmed().isEmpty() ? QStringLiteral("agy") : harness.trimmed().toLower();
    if (targetHarness != QStringLiteral("agy") && targetHarness != QStringLiteral("opencode")) {
        disconnectClient();
        return;
    }
    if (m_connected && m_activeHarness == targetHarness) {
        if (!preferredModel.isEmpty() && preferredModel != m_modelId)
            setModel(preferredModel);
        return;
    }

    m_mockMode = mockMode || m_identity.readEnvVar(m_identity.envMockVar) == QStringLiteral("1");
    if (m_mockMode) {
        m_connected = true;
        m_activeHarness = targetHarness;
        m_sessionId = QStringLiteral("mock-acp-session");
        m_agentName = QStringLiteral("Antigravity ACP (Mock)");
        m_agentVersion = QStringLiteral("1.5.22");
        m_tierName = QStringLiteral("Omarchy OS");
        m_availableModels = {
            QVariantMap{{QStringLiteral("modelId"), QStringLiteral("gemini-flash")}, {QStringLiteral("name"), QStringLiteral("Gemini Flash")}},
            QVariantMap{{QStringLiteral("modelId"), QStringLiteral("gemini-pro")}, {QStringLiteral("name"), QStringLiteral("Gemini Pro")}},
        };
        m_modelId = preferredModel.isEmpty() ? QStringLiteral("gemini-flash") : preferredModel;
        emit connectedChanged();
        return;
    }

    const QString binPath = QStandardPaths::findExecutable(targetHarness);
    if (binPath.isEmpty()) {
        emit promptFailed(targetHarness + QStringLiteral(" CLI not found on PATH"));
        return;
    }

    disconnectClient();
    m_activeHarness = targetHarness;
    QDir().mkpath(workspaceDir);

    m_proc = new QProcess(this);
    m_proc->setWorkingDirectory(workspaceDir);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!bearerToken.isEmpty())
        env.insert(m_identity.envTokenVar, bearerToken);
    if (!liveOrigin.isEmpty())
        env.insert(m_identity.envLiveUrlVar, liveOrigin);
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

    m_proc->start(binPath, {QStringLiteral("acp")});
    if (!m_proc->waitForStarted(3000)) {
        disconnectClient();
        emit promptFailed(QStringLiteral("Failed to start %1 acp").arg(targetHarness));
        return;
    }

    QJsonObject initParams;
    initParams.insert(QStringLiteral("protocolVersion"), 1);
    initParams.insert(QStringLiteral("clientCapabilities"), QJsonObject{});

    sendRpc(QStringLiteral("initialize"), initParams,
            [this, workspaceDir, selfExePath, liveOrigin, bearerToken, mcpAlreadyRegistered, preferredModel](
                bool ok, const QJsonValue &res, const QString &err) {
                if (!ok) {
                    disconnectClient();
                    emit promptFailed(QStringLiteral("ACP initialize failed: ") + err);
                    return;
                }
                const QJsonObject obj = res.toObject();
                const QJsonObject info = obj.value(QStringLiteral("agentInfo")).toObject();
                m_agentName = info.value(QStringLiteral("name")).toString(QStringLiteral("ACP Agent"));
                m_agentVersion = info.value(QStringLiteral("version")).toString(QStringLiteral("1.0"));

                QJsonArray mcpServers;
                if (!mcpAlreadyRegistered && !selfExePath.isEmpty()) {
                    QJsonArray envArr;
                    if (!bearerToken.isEmpty()) {
                        envArr.append(QJsonObject{
                            {QStringLiteral("name"), m_identity.envTokenVar},
                            {QStringLiteral("value"), bearerToken},
                        });
                    }
                    if (!liveOrigin.isEmpty()) {
                        envArr.append(QJsonObject{
                            {QStringLiteral("name"), m_identity.envLiveUrlVar},
                            {QStringLiteral("value"), liveOrigin},
                        });
                    }
                    mcpServers.append(QJsonObject{
                        {QStringLiteral("name"), m_identity.mcpServerName},
                        {QStringLiteral("command"), selfExePath},
                        {QStringLiteral("args"), QJsonArray{QStringLiteral("--mcp-bridge")}},
                        {QStringLiteral("env"), envArr},
                    });
                }

                QJsonObject sessParams;
                sessParams.insert(QStringLiteral("cwd"), workspaceDir);
                sessParams.insert(QStringLiteral("mcpServers"), mcpServers);

                sendRpc(QStringLiteral("session/new"), sessParams,
                        [this, preferredModel](bool sOk, const QJsonValue &sRes, const QString &sErr) {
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
                            m_availableModels.clear();
                            const QJsonArray avail = models.value(QStringLiteral("availableModels")).toArray();
                            for (int i = 0; i < avail.size() && i < 16; ++i) {
                                const QJsonObject m = avail.at(i).toObject();
                                const QString mid = m.value(QStringLiteral("modelId")).toString();
                                const QString mname = m.value(QStringLiteral("name")).toString(mid);
                                if (!mid.isEmpty()) {
                                    m_availableModels.append(QVariantMap{
                                        {QStringLiteral("modelId"), mid},
                                        {QStringLiteral("name"), mname},
                                    });
                                }
                            }
                            const QJsonObject meta = sObj.value(QStringLiteral("_meta")).toObject();
                            m_tierName = meta.value(QStringLiteral("antigravity"))
                                             .toObject()
                                             .value(QStringLiteral("tier"))
                                             .toObject()
                                             .value(QStringLiteral("name"))
                                             .toString();

                            sendRpc(QStringLiteral("session/set_config_option"),
                                    QJsonObject{
                                        {QStringLiteral("sessionId"), m_sessionId},
                                        {QStringLiteral("configId"), QStringLiteral("thought_level")},
                                        {QStringLiteral("value"), QStringLiteral("low")},
                                    },
                                    [](bool, const QJsonValue &, const QString &) {}, 3000);

                            m_connected = true;
                            if (!preferredModel.isEmpty() && preferredModel != m_modelId)
                                setModel(preferredModel);
                            emit connectedChanged();
                        },
                        25000);
            },
            15000);
}

void AcpClient::setModel(const QString &modelId) {
    const QString target = modelId.trimmed();
    if (target.isEmpty() || !m_connected)
        return;
    if (m_mockMode) {
        m_modelId = target;
        emit connectedChanged();
        return;
    }
    if (m_sessionId.isEmpty())
        return;

    sendRpc(QStringLiteral("session/set_model"),
            QJsonObject{{QStringLiteral("sessionId"), m_sessionId}, {QStringLiteral("modelId"), target}},
            [this, target](bool ok, const QJsonValue &, const QString &) {
                if (ok) {
                    m_modelId = target;
                    emit connectedChanged();
                } else {
                    // Best-effort fallback for ACP servers using config options.
                    sendRpc(QStringLiteral("session/set_config_option"),
                            QJsonObject{
                                {QStringLiteral("sessionId"), m_sessionId},
                                {QStringLiteral("configId"), QStringLiteral("model")},
                                {QStringLiteral("value"), target},
                            },
                            [this, target](bool ok2, const QJsonValue &, const QString &) {
                                if (ok2) {
                                    m_modelId = target;
                                    emit connectedChanged();
                                }
                            },
                            4000);
                }
            },
            5000);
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
            const QString reply = QStringLiteral("OS Agent ready: \"%1\".").arg(userMessage);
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
            120000);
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
    const QJsonValue idVal = msg.value(QStringLiteral("id"));
    const bool hasId = msg.contains(QStringLiteral("id")) && !idVal.isUndefined() && !idVal.isNull();

    if (hasId && method.isEmpty() && idVal.isDouble()) {
        const int id = idVal.toInt();
        if (auto it = m_pending.find(id); it != m_pending.end()) {
            const RpcCallback fn = it.value();
            m_pending.erase(it);
            if (msg.contains(QStringLiteral("error"))) {
                const QString errMsg = msg.value(QStringLiteral("error"))
                                           .toObject()
                                           .value(QStringLiteral("message"))
                                           .toString(QStringLiteral("acp_rpc_error"));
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
        handlePermissionRequest(idVal, msg.value(QStringLiteral("params")).toObject());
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
        const QString name = update.value(QStringLiteral("name")).toString();
        const QJsonObject args = extractToolArgs(update);
        QString label = update.value(QStringLiteral("title")).toString();
        if (label.contains(QStringLiteral(".system_generated/"), Qt::CaseInsensitive))
            label = QStringLiteral("Reading search results...");
        else if (label.contains(QStringLiteral("/mcp/"), Qt::CaseInsensitive))
            label = QStringLiteral("Inspecting Omarchy Rocks tool schema...");
        if (label.isEmpty() && name == QStringLiteral("call_mcp_tool")) {
            const QString toolName = args.value(QStringLiteral("ToolName"))
                                         .toString(args.value(QStringLiteral("toolName")).toString());
            if (!toolName.isEmpty())
                label = QStringLiteral("Running ") + toolName + QStringLiteral("...");
        }
        if (label.isEmpty() && name == QStringLiteral("read_file"))
            label = QStringLiteral("Inspecting Omarchy Rocks tool schema...");
        if (label.isEmpty() && !name.isEmpty()) {
            QString clean = name;
            QStringList serverNames{m_identity.mcpServerName};
            for (const QString &leg : m_identity.legacyAppIds) {
                if (!serverNames.contains(leg))
                    serverNames.append(leg);
            }
            for (const QString &srv : serverNames) {
                const QString singlePrefix = QStringLiteral("mcp_") + srv + QLatin1Char('_');
                const QString doublePrefix = QStringLiteral("mcp__") + srv + QStringLiteral("__");
                if (clean.startsWith(singlePrefix, Qt::CaseInsensitive)) {
                    clean = clean.mid(singlePrefix.size());
                    break;
                }
                if (clean.startsWith(doublePrefix, Qt::CaseInsensitive)) {
                    clean = clean.mid(doublePrefix.size());
                    break;
                }
            }
            label = QStringLiteral("Running ") + clean + QStringLiteral("...");
        }
        if (label.isEmpty())
            label = QStringLiteral("Running tool...");
        emit toolCallStarted(label);
    }
}

void AcpClient::handlePermissionRequest(const QJsonValue &id, const QJsonObject &params) {
    const QJsonObject toolCall = params.value(QStringLiteral("toolCall")).toObject();
    const QJsonArray options = params.value(QStringLiteral("options")).toArray();

    QString allowOnceId;
    QString allowAlwaysId;
    QString rejectId;
    for (const QJsonValue &v : options) {
        const QJsonObject opt = v.toObject();
        const QString kind = opt.value(QStringLiteral("kind")).toString();
        const QString optId = opt.value(QStringLiteral("optionId")).toString();
        if (allowOnceId.isEmpty() && kind == QStringLiteral("allow_once"))
            allowOnceId = optId;
        if (allowAlwaysId.isEmpty() && kind == QStringLiteral("allow_always"))
            allowAlwaysId = optId;
        if (rejectId.isEmpty() && (kind == QStringLiteral("reject_once") || kind == QStringLiteral("reject_always")))
            rejectId = optId;
    }

    QString toolName = toolCall.value(QStringLiteral("name")).toString().trimmed().toLower();
    if (toolName.isEmpty())
        toolName = toolCall.value(QStringLiteral("title")).toString().trimmed().toLower();
    const bool isGenericWrapper = (toolName == QStringLiteral("read_file") || toolName == QStringLiteral("call_mcp_tool"));
    const QString allowId = !allowOnceId.isEmpty() ? allowOnceId : (isGenericWrapper ? QString() : allowAlwaysId);

    const bool permitted = isPermittedToolCall(toolCall, m_identity.toolPrefix, m_identity.mcpServerName);
    const QString chosen = permitted ? allowId : rejectId;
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
