#include "agent/omarchy_host_probe.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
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

QString readTrimmedFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll()).trimmed();
}

} // namespace

QVariantMap HarnessDescriptor::toVariantMap() const {
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("label"), label},
        {QStringLiteral("transport"), transport},
        {QStringLiteral("installed"), installed},
        {QStringLiteral("mcpSupported"), mcpSupported},
    };
}

QVariantMap OmarchyHostInfo::toVariantMap() const {
    QVariantList harnessList;
    for (const HarnessDescriptor &h : harnesses)
        harnessList.append(h.toVariantMap());
    return {
        {QStringLiteral("isOmarchy"), isOmarchy},
        {QStringLiteral("defaultAgent"), defaultAgent},
        {QStringLiteral("defaultLocalModel"), defaultLocalModel},
        {QStringLiteral("installedAgents"), installedAgents},
        {QStringLiteral("acpCapableAgents"), acpCapableAgents},
        {QStringLiteral("harnesses"), harnessList},
        {QStringLiteral("dictationBackend"), dictationBackend},
        {QStringLiteral("localModels"), localModels},
        {QStringLiteral("mcpCliAvailable"), mcpCliAvailable},
        {QStringLiteral("mcpRegistered"), mcpRegistered},
        {QStringLiteral("ytDlpAvailable"), ytDlpAvailable},
    };
}

QString OmarchyHostProbe::readDefaultAgentFile(const QString &path) {
    const QString target = path.isEmpty() ? (QDir::homePath() + QStringLiteral("/.config/omarchy/defaults/agent")) : path;
    return readTrimmedFile(target);
}

QString OmarchyHostProbe::harnessDisplayName(const QString &harnessId) {
    const QString id = harnessId.trimmed().toLower();
    if (id == QStringLiteral("agy"))
        return QStringLiteral("Antigravity (Gemini)");
    if (id == QStringLiteral("opencode"))
        return QStringLiteral("OpenCode");
    if (id == QStringLiteral("claude"))
        return QStringLiteral("Claude Code");
    if (id == QStringLiteral("codex"))
        return QStringLiteral("Codex");
    if (id == QStringLiteral("pi"))
        return QStringLiteral("Pi");
    if (id == QStringLiteral("local"))
        return QStringLiteral("Omarchy Local AI");
    if (id == QStringLiteral("curator"))
        return QStringLiteral("Local Curator");
    return harnessId;
}

QString OmarchyHostProbe::harnessTransport(const QString &harnessId) {
    const QString id = harnessId.trimmed().toLower();
    if (id == QStringLiteral("agy") || id == QStringLiteral("opencode"))
        return QStringLiteral("acp");
    if (id == QStringLiteral("claude") || id == QStringLiteral("codex") || id == QStringLiteral("pi"))
        return QStringLiteral("cli");
    if (id == QStringLiteral("local"))
        return QStringLiteral("local");
    return QStringLiteral("curator");
}

OmarchyHostInfo OmarchyHostProbe::probe(const AppIdentity &identity, bool mockMode) {
    OmarchyHostInfo info;
    if (mockMode || qEnvironmentVariable(identity.envMockVar.toUtf8().constData()) == QStringLiteral("1")) {
        info.isOmarchy = true;
        info.defaultAgent = QStringLiteral("agy");
        info.installedAgents = {QStringLiteral("agy"), QStringLiteral("pi")};
        info.acpCapableAgents = {QStringLiteral("agy")};
        info.harnesses = {
            {QStringLiteral("agy"), harnessDisplayName(QStringLiteral("agy")), QStringLiteral("acp"), true, true},
            {QStringLiteral("pi"), harnessDisplayName(QStringLiteral("pi")), QStringLiteral("cli"), true, false},
        };
        info.dictationBackend = QStringLiteral("superwhisper");
        info.mcpCliAvailable = true;
        info.mcpRegistered = false;
        info.ytDlpAvailable = true;
        info.ytDlpPath = QStringLiteral("/usr/bin/yt-dlp");
        return info;
    }

    const QString defaultAgentBin = QStandardPaths::findExecutable(QStringLiteral("omarchy-default-agent"));
    info.isOmarchy = QFileInfo::exists(QStringLiteral("/usr/share/omarchy")) || !defaultAgentBin.isEmpty();

    info.defaultAgent = readDefaultAgentFile();
    if (info.defaultAgent.isEmpty() && !defaultAgentBin.isEmpty()) {
        const auto res = runQuick(defaultAgentBin, {}, 1500);
        if (res.ok && !res.stdoutText.isEmpty())
            info.defaultAgent = res.stdoutText;
    }
    info.defaultLocalModel = readTrimmedFile(QDir::homePath() + QStringLiteral("/.config/omarchy/defaults/local-model"));

    static const QStringList kHarnesses{
        QStringLiteral("agy"),    QStringLiteral("opencode"), QStringLiteral("claude"),
        QStringLiteral("codex"),  QStringLiteral("pi"),       QStringLiteral("local"),
    };

    for (const QString &h : kHarnesses) {
        bool installed = false;
        if (h == QStringLiteral("local")) {
            installed = !QStandardPaths::findExecutable(QStringLiteral("omarchy-local-ai")).isEmpty();
        } else if (!defaultAgentBin.isEmpty()) {
            installed = runQuick(defaultAgentBin, {QStringLiteral("--installed"), h}, 1000).ok;
        } else {
            installed = !QStandardPaths::findExecutable(h).isEmpty();
        }
        const QString transport = harnessTransport(h);
        if (installed) {
            info.installedAgents.append(h);
            if (transport == QStringLiteral("acp"))
                info.acpCapableAgents.append(h);
            info.harnesses.append({
                h,
                harnessDisplayName(h),
                transport,
                true,
                h == QStringLiteral("agy") || h == QStringLiteral("opencode") || h == QStringLiteral("claude"),
            });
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
        if (listRes.ok) {
            bool enabled = false;
            QString cmd;
            if (parseAgyMcpListEntry(listRes.stdoutText, identity.mcpServerName, &enabled, &cmd) && enabled) {
                // Verify an absolute stdio executable still exists on disk so renamed/moved binaries self-heal.
                const bool cmdValid = cmd.isEmpty() || !cmd.startsWith(QLatin1Char('/')) || QFileInfo::exists(cmd);
                info.mcpRegistered = cmdValid;
            }
        }
    }

    info.ytDlpPath = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
    info.ytDlpAvailable = !info.ytDlpPath.isEmpty();

    return info;
}

QPair<bool, QString> OmarchyHostProbe::registerMcpServer(const QString &selfExecutablePath, const AppIdentity &identity,
                                                         bool mockMode) {
    if (mockMode || qEnvironmentVariable(identity.envMockVar.toUtf8().constData()) == QStringLiteral("1"))
        return {true, QStringLiteral("Registered mock MCP server in agy")};

    const QString agyBin = QStandardPaths::findExecutable(QStringLiteral("agy"));
    if (agyBin.isEmpty())
        return {false, QStringLiteral("agy CLI not found on PATH")};

    const QString exe = selfExecutablePath.isEmpty() ? identity.appId : selfExecutablePath;
    const auto addRes = runQuick(agyBin,
                                 {QStringLiteral("mcp"), QStringLiteral("add"), identity.mcpServerName,
                                  QStringLiteral("--"), exe, QStringLiteral("--mcp-bridge")},
                                 4000);
    if (!addRes.ok)
        return {false, addRes.stderrText.isEmpty() ? QStringLiteral("agy mcp add failed") : addRes.stderrText};

    runQuick(agyBin, {QStringLiteral("mcp"), QStringLiteral("enable"), identity.mcpServerName}, 3000);
    return {true, QStringLiteral("Registered & enabled %1 (%2 --mcp-bridge)").arg(identity.mcpServerName, exe)};
}

bool OmarchyHostProbe::parseAgyMcpListEntry(const QString &listOutput, const QString &serverName,
                                            bool *enabledOut, QString *commandOut) {
    if (enabledOut)
        *enabledOut = false;
    if (commandOut)
        commandOut->clear();
    const QString target = serverName.trimmed();
    if (target.isEmpty())
        return false;

    static const QRegularExpression wsRe(QStringLiteral("\\s+"));
    for (const QString &rawLine : listOutput.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QStringLiteral("NAME")))
            continue;
        const QStringList cols = line.split(wsRe, Qt::SkipEmptyParts);
        if (cols.size() < 4)
            continue;
        if (cols.at(0) != target)
            continue;
        if (enabledOut)
            *enabledOut = (cols.at(2).compare(QStringLiteral("enabled"), Qt::CaseInsensitive) == 0);
        if (commandOut)
            *commandOut = cols.at(3);
        return true;
    }
    return false;
}

QPair<bool, QString> OmarchyHostProbe::unregisterStaleMcpServer(const QString &serverName, bool mockMode) {
    const QString name = serverName.trimmed();
    static const QRegularExpression validServerNameRe(QStringLiteral("^[A-Za-z0-9._-]{1,64}$"));
    if (name.isEmpty() || !validServerNameRe.match(name).hasMatch())
        return {false, QStringLiteral("invalid_server_name")};
    if (mockMode)
        return {true, QStringLiteral("Removed stale mock MCP server %1").arg(name)};

    const QString agyBin = QStandardPaths::findExecutable(QStringLiteral("agy"));
    if (agyBin.isEmpty())
        return {false, QStringLiteral("agy CLI not installed")};

    const auto listRes = runQuick(agyBin, {QStringLiteral("mcp"), QStringLiteral("list")}, 2000);
    if (!listRes.ok)
        return {false, QStringLiteral("agy mcp list failed")};

    QString cmd;
    if (!parseAgyMcpListEntry(listRes.stdoutText, name, nullptr, &cmd))
        return {false, QStringLiteral("not_registered")};
    if (cmd.startsWith(QLatin1Char('/')) && QFileInfo::exists(cmd))
        return {false, QStringLiteral("binary_still_exists")};

    const auto res = runQuick(agyBin, {QStringLiteral("mcp"), QStringLiteral("remove"), QStringLiteral("--"), name}, 4000);
    return {res.ok, res.ok ? QStringLiteral("Removed stale MCP server %1").arg(name) : res.stderrText};
}

QPair<bool, QString> OmarchyHostProbe::unregisterMcpServer(const AppIdentity &identity, bool mockMode) {
    if (mockMode || qEnvironmentVariable(identity.envMockVar.toUtf8().constData()) == QStringLiteral("1"))
        return {true, QStringLiteral("Removed mock MCP server from agy")};

    const QString agyBin = QStandardPaths::findExecutable(QStringLiteral("agy"));
    if (agyBin.isEmpty())
        return {true, QStringLiteral("agy CLI not installed")};

    const auto res = runQuick(agyBin, {QStringLiteral("mcp"), QStringLiteral("remove"), identity.mcpServerName}, 4000);
    return {res.ok, res.ok ? QStringLiteral("Removed %1 from agy MCP").arg(identity.mcpServerName) : res.stderrText};
}

OmarchyAgentWatcher::OmarchyAgentWatcher(const QString &defaultsDir, QObject *parent)
    : QObject(parent),
      m_defaultsDir(defaultsDir.isEmpty() ? (QDir::homePath() + QStringLiteral("/.config/omarchy/defaults")) : defaultsDir) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &OmarchyAgentWatcher::reload);
    reload();
}

void OmarchyAgentWatcher::reload() {
    const QStringList paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    QString ancestor = m_defaultsDir;
    while (!QFileInfo::exists(ancestor) && ancestor != QStringLiteral("/"))
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_defaultsDir,
                           m_defaultsDir + QStringLiteral("/agent"),
                           m_defaultsDir + QStringLiteral("/local-model")};
    candidates.removeDuplicates();
    for (const QString &p : candidates) {
        if (QFileInfo::exists(p))
            m_watcher.addPath(p);
    }

    const QString nextAgent = readTrimmedFile(m_defaultsDir + QStringLiteral("/agent"));
    const QString nextLocalModel = readTrimmedFile(m_defaultsDir + QStringLiteral("/local-model"));
    if (nextAgent != m_defaultAgent || nextLocalModel != m_defaultLocalModel) {
        m_defaultAgent = nextAgent;
        m_defaultLocalModel = nextLocalModel;
        emit changed();
    }
}
