#pragma once

#include <QString>
#include <QVariantMap>

// Scoped OS-Agent Permission Grant persistence (0600 JSON), matching
// dj-squircle-studio's AgentOsConsentRecord contract 1-for-1.
struct AgentConsentRecord {
    int version = 1;
    QString decision = QStringLiteral("pending");    // "pending", "granted", "local_only", "revoked"
    QString defaultMode = QStringLiteral("codrive"); // "observe", "codrive", "autopilot"
    QString preferredHarness;
    QString preferredModel;
    bool scopeOsAgentAcp = false;
    bool scopeExternalMcpRegister = false;
    bool scopeLiveTelemetrySpotlight = false;
    bool scopeSafeLocalWrites = false;
    QString mcpServerName = QStringLiteral("omarchy-rocks");
    bool mcpRegistered = false;
    QString updatedAt;

    bool isGranted() const { return decision == QStringLiteral("granted"); }
    bool isDecided() const { return decision != QStringLiteral("pending"); }
    QVariantMap toVariantMap() const;
};

class ConsentStore {
public:
    explicit ConsentStore(const QString &configDir);

    QString filePath() const { return m_filePath; }
    AgentConsentRecord read() const;
    AgentConsentRecord write(AgentConsentRecord record) const;
    AgentConsentRecord grant(const QString &defaultMode, bool scopeAcp, bool scopeMcp, bool scopeTelemetry,
                             bool scopeSafeWrites, const QString &preferredHarness = {},
                             bool mcpRegistered = false, const QString &preferredModel = {},
                             const QString &mcpServerName = QStringLiteral("omarchy-rocks")) const;
    AgentConsentRecord setLocalOnly() const;
    AgentConsentRecord revoke() const;

private:
    QString m_filePath;
};
