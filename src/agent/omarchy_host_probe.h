#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "platform/app_identity.h"

struct HarnessDescriptor {
    QString id;        // "agy", "opencode", "claude", "codex", "pi", "local"
    QString label;     // "Antigravity (Gemini)", "Claude Code", etc.
    QString transport; // "acp", "cli", "local"
    bool installed = false;
    bool mcpSupported = false;

    QVariantMap toVariantMap() const;
};

// Probes the Omarchy Linux host for its active OS agent (`~/.config/omarchy/defaults/agent`),
// installed CLI harnesses, dictation backend (`superwhisper`), local models
// (`omarchy-local-ai`), MCP registration, and media connectors (`yt-dlp`).
struct OmarchyHostInfo {
    bool isOmarchy = false;
    QString defaultAgent;
    QString defaultLocalModel;
    QStringList installedAgents;
    QStringList acpCapableAgents;
    QList<HarnessDescriptor> harnesses;
    QString dictationBackend;
    QStringList localModels;
    bool mcpCliAvailable = false;
    bool mcpRegistered = false;
    bool legacyMcpRegistered = false;
    QString legacyMcpServerName;
    bool ytDlpAvailable = false;
    QString ytDlpPath;

    QVariantMap toVariantMap() const;
};

class OmarchyHostProbe {
public:
    static OmarchyHostInfo probe(const AppIdentity &identity = {}, bool mockMode = false);
    static QString readDefaultAgentFile(const QString &path = {});
    static QString harnessDisplayName(const QString &harnessId);
    static QString harnessTransport(const QString &harnessId);
    static QPair<bool, QString> registerMcpServer(const QString &selfExecutablePath,
                                                  const AppIdentity &identity = {}, bool mockMode = false);
    static QPair<bool, QString> unregisterMcpServer(const AppIdentity &identity = {}, bool mockMode = false);
    static QPair<bool, QString> unregisterStaleMcpServer(const QString &serverName, bool mockMode = false,
                                                         bool allowCanonicalSelfMatch = false);
    static bool shouldRemoveStaleRegistration(const QString &registeredCommand, const QString &selfExecutablePath,
                                              bool allowCanonicalSelfMatch = false,
                                              const QString &transportType = {});
    static bool detectLegacyEnabledRegistration(const QString &listOutput, const AppIdentity &identity,
                                                const QString &selfExecutablePath,
                                                QString *legacyServerNameOut = nullptr);
    static bool parseAgyMcpListEntry(const QString &listOutput, const QString &serverName,
                                     bool *enabledOut = nullptr, QString *commandOut = nullptr,
                                     QString *typeOut = nullptr);
};

// Watches ~/.config/omarchy/defaults/agent (and local-model) live with ancestor
// watching + 80ms debounce — identical to Theme and Translator — so switching
// the OS default agent updates any running Omarchy app automatically.
class OmarchyAgentWatcher : public QObject {
    Q_OBJECT
public:
    explicit OmarchyAgentWatcher(const QString &defaultsDir = {}, QObject *parent = nullptr);

    QString defaultAgent() const { return m_defaultAgent; }
    QString defaultLocalModel() const { return m_defaultLocalModel; }

signals:
    void changed();

private:
    void reload();

    QString m_defaultsDir;
    QString m_defaultAgent;
    QString m_defaultLocalModel;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
