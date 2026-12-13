#include "agent/omarchy_host_probe.h"

#include <QStandardPaths>

QVariantMap OmarchyHostInfo::toVariantMap() const {
    QVariantMap out = OmarchyKit::AgentMesh::OmarchyHostInfo::toVariantMap();
    out.insert(QStringLiteral("ytDlpAvailable"), ytDlpAvailable);
    return out;
}

OmarchyHostInfo OmarchyHostProbe::probe(const AppIdentity &identity, bool mockMode) {
    const bool effectiveMock = mockMode || identity.readEnvVar(identity.envMockVar) == QLatin1String("1");
    const auto base = OmarchyKit::AgentMesh::OmarchyHostProbe::probe(
        identity.toKitIdentity(),
        identity.legacyAppIds,
        identity.mcpServerName,
        effectiveMock);

    OmarchyHostInfo info;
    static_cast<OmarchyKit::AgentMesh::OmarchyHostInfo &>(info) = base;
    if (effectiveMock) {
        info.ytDlpAvailable = true;
        info.ytDlpPath = QStringLiteral("/usr/bin/yt-dlp");
    } else {
        info.ytDlpPath = QStandardPaths::findExecutable(QStringLiteral("yt-dlp"));
        info.ytDlpAvailable = !info.ytDlpPath.isEmpty();
    }
    return info;
}

QPair<bool, QString> OmarchyHostProbe::registerMcpServer(const QString &selfExecutablePath, const AppIdentity &identity,
                                                         bool mockMode) {
    const bool effectiveMock = mockMode || identity.readEnvVar(identity.envMockVar) == QLatin1String("1");
    return OmarchyKit::AgentMesh::OmarchyHostProbe::registerMcpServer(
        selfExecutablePath,
        identity.toKitIdentity(),
        identity.mcpServerName,
        effectiveMock);
}

QPair<bool, QString> OmarchyHostProbe::unregisterMcpServer(const AppIdentity &identity, bool mockMode) {
    const bool effectiveMock = mockMode || identity.readEnvVar(identity.envMockVar) == QLatin1String("1");
    return OmarchyKit::AgentMesh::OmarchyHostProbe::unregisterMcpServer(
        identity.toKitIdentity(),
        identity.mcpServerName,
        effectiveMock);
}

bool OmarchyHostProbe::detectLegacyEnabledRegistration(const QString &listOutput, const AppIdentity &identity,
                                                       const QString &selfExecutablePath,
                                                       QString *legacyServerNameOut) {
    return OmarchyKit::AgentMesh::OmarchyHostProbe::detectLegacyEnabledRegistration(
        listOutput,
        identity.mcpServerName,
        identity.legacyAppIds,
        selfExecutablePath,
        legacyServerNameOut);
}
