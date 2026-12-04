#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// Probes the Omarchy Linux host for its active OS agent (`omarchy-default-agent`),
// installed CLI harnesses, dictation backend (`superwhisper`), local models
// (`omarchy-local-ai`), MCP registration (`agy mcp list`), and media connectors (`yt-dlp`).
struct OmarchyHostInfo {
    bool isOmarchy = false;
    QString defaultAgent;
    QStringList installedAgents;
    QStringList acpCapableAgents;
    QString dictationBackend;
    QStringList localModels;
    bool mcpCliAvailable = false;
    bool mcpRegistered = false;
    bool ytDlpAvailable = false;
    QString ytDlpPath;

    QVariantMap toVariantMap() const;
};

class OmarchyHostProbe {
public:
    static constexpr const char *kMcpServerName = "omarchytv";

    static OmarchyHostInfo probe(bool mockMode = false);
    static QPair<bool, QString> registerMcpServer(const QString &selfExecutablePath, bool mockMode = false);
    static QPair<bool, QString> unregisterMcpServer(bool mockMode = false);
};
