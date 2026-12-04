#include "agent/omarchy_host_probe.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

namespace {

struct CmdResult {
    bool ok = false;
    QString stdoutText;
    QString stderrText;
};

CmdResult runQuick(const QString &program, const QStringList &args, int timeoutMs = 2000) {
    CmdResult out;
    QProcess proc;
    proc.start(program, args);
    if (!proc.waitForStarted(qMin(timeoutMs, 1000)))
        return out;
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(500);
        return out;
    }
    out.ok = (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0);
    out.stdoutText = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    out.stderrText = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    return out;
}

} // namespace

QVariantMap OmarchyHostInfo::toVariantMap() const {
    return {
        {QStringLiteral("isOmarchy"), isOmarchy},
        {QStringLiteral("defaultAgent"), defaultAgent},
        {QStringLiteral("installedAgents"), installedAgents},
        {QStringLiteral("acpCapableAgents"), acpCapableAgents},
        {QStringLiteral("dictationBackend"), dictationBackend},
        {QStringLiteral("localModels"), localModels},
        {QStringLiteral("mcpCliAvailable"), mcpCliAvailable},
        {QStringLiteral("mcpRegistered"), mcpRegistered},
        {QStringLiteral("ytDlpAvailable"), ytDlpAvailable},
    };
}

OmarchyHostInfo OmarchyHostProbe::probe(bool mockMode) {
    OmarchyHostInfo info;
    if (mockMode || qEnvironmentVariable("OMARCHYTV_MOCK_OMARCHY") == QStringLiteral("1")) {
        info.isOmarchy = true;
        info.defaultAgent = QStringLiteral("agy");
        info.installedAgents = {QStringLiteral("agy"), QStringLiteral("local")};
        info.acpCapableAgents = {QStringLiteral("agy")};
        info.dictationBackend = QStringLiteral("superwhisper");
        info.mcpCliAvailable = true;
        info.mcpRegistered = false;
        info.ytDlpAvailable = true;
        info.ytDlpPath = QStringLiteral("/usr/bin/yt-dlp");
        return info;
    }

    const QString defaultAgentBin = QStandardPaths::findExecutable(QStringLiteral("omarchy-default-agent"));
    info.isOmarchy = QFileInfo::exists(QStringLiteral("/usr/share/omarchy")) || !defaultAgentBin.isEmpty();

    if (!defaultAgentBin.isEmpty()) {
        const auto res = runQuick(defaultAgentBin, {}, 1500);
        if (res.ok && !res.stdoutText.isEmpty())
            info.defaultAgent = res.stdoutText;
    }

    static const QStringList kHarnesses{
        QStringLiteral("agy"),    QStringLiteral("claude"),   QStringLiteral("codex"),
        QStringLiteral("opencode"), QStringLiteral("pi"),     QStringLiteral("local"),
    };
    static const QStringList kAcpHarnesses{QStringLiteral("agy"), QStringLiteral("opencode")};

    for (const QString &h : kHarnesses) {
        bool installed = false;
        if (!defaultAgentBin.isEmpty()) {
            installed = runQuick(defaultAgentBin, {QStringLiteral("--installed"), h}, 1000).ok;
        } else {
            installed = !QStandardPaths::findExecutable(h).isEmpty();
        }
        if (installed) {
            info.installedAgents.append(h);
            if (kAcpHarnesses.contains(h))
                info.acpCapableAgents.append(h);
        }
    }
    if (info.defaultAgent.isEmpty() && !info.installedAgents.isEmpty())
        info.defaultAgent = info.installedAgents.first();

    const QString dictBin = QStandardPaths::findExecutable(QStringLiteral("omarchy-default-dictation"));
    if (!dictBin.isEmpty()) {
        const auto res = runQuick(dictBin, {}, 1200);
        if (res.ok && !res.stdoutText.isEmpty())
            info.dictationBackend = res.stdoutText;
    }

    const QString localAiBin = QStandardPaths::findExecutable(QStringLiteral("omarchy-local-ai"));
    if (!localAiBin.isEmpty()) {
        const auto res = runQuick(localAiBin, {QStringLiteral("status"), QStringLiteral("--json")}, 1500);
        if (res.ok && res.stdoutText.startsWith(QLatin1Char('{'))) {
            const QJsonObject obj = QJsonDocument::fromJson(res.stdoutText.toUtf8()).object();
            const QJsonObject models = obj.value(QStringLiteral("models")).toObject();
            info.localModels = models.keys();
        }
    }

    const QString agyBin = QStandardPaths::findExecutable(QStringLiteral("agy"));
    info.mcpCliAvailable = !agyBin.isEmpty();
    if (info.mcpCliAvailable) {
        const auto listRes = runQuick(agyBin, {QStringLiteral("mcp"), QStringLiteral("list")}, 2000);
        if (listRes.ok && listRes.stdoutText.contains(QString::fromLatin1(kMcpServerName)))
            info.mcpRegistered = true;
    }

    info.ytDlpPath = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
    info.ytDlpAvailable = !info.ytDlpPath.isEmpty();

    return info;
}

QPair<bool, QString> OmarchyHostProbe::registerMcpServer(const QString &selfExecutablePath, bool mockMode) {
    if (mockMode || qEnvironmentVariable("OMARCHYTV_MOCK_OMARCHY") == QStringLiteral("1"))
        return {true, QStringLiteral("Registered mock MCP server in agy")};

    const QString agyBin = QStandardPaths::findExecutable(QStringLiteral("agy"));
    if (agyBin.isEmpty())
        return {false, QStringLiteral("agy CLI not found on PATH")};

    const QString exe = selfExecutablePath.isEmpty() ? QStringLiteral("omarchytv") : selfExecutablePath;
    const auto addRes = runQuick(agyBin,
                                 {QStringLiteral("mcp"), QStringLiteral("add"),
                                  QString::fromLatin1(kMcpServerName), exe, QStringLiteral("--mcp-bridge")},
                                 4000);
    if (!addRes.ok)
        return {false, addRes.stderrText.isEmpty() ? QStringLiteral("agy mcp add failed") : addRes.stderrText};

    runQuick(agyBin, {QStringLiteral("mcp"), QStringLiteral("enable"), QString::fromLatin1(kMcpServerName)}, 3000);
    return {true, QStringLiteral("Registered & enabled %1 (%2 --mcp-bridge)").arg(QString::fromLatin1(kMcpServerName), exe)};
}

QPair<bool, QString> OmarchyHostProbe::unregisterMcpServer(bool mockMode) {
    if (mockMode || qEnvironmentVariable("OMARCHYTV_MOCK_OMARCHY") == QStringLiteral("1"))
        return {true, QStringLiteral("Removed mock MCP server from agy")};

    const QString agyBin = QStandardPaths::findExecutable(QStringLiteral("agy"));
    if (agyBin.isEmpty())
        return {true, QStringLiteral("agy CLI not installed")};

    const auto res = runQuick(agyBin, {QStringLiteral("mcp"), QStringLiteral("remove"), QString::fromLatin1(kMcpServerName)}, 4000);
    return {res.ok, res.ok ? QStringLiteral("Removed omarchytv from agy MCP") : res.stderrText};
}
