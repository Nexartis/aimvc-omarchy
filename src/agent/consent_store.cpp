#include "agent/consent_store.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

QVariantMap AgentConsentRecord::toVariantMap() const {
    return {
        {QStringLiteral("version"), version},
        {QStringLiteral("decision"), decision},
        {QStringLiteral("defaultMode"), defaultMode},
        {QStringLiteral("preferredHarness"), preferredHarness},
        {QStringLiteral("preferredModel"), preferredModel},
        {QStringLiteral("scopeOsAgentAcp"), scopeOsAgentAcp},
        {QStringLiteral("scopeExternalMcpRegister"), scopeExternalMcpRegister},
        {QStringLiteral("scopeLiveTelemetrySpotlight"), scopeLiveTelemetrySpotlight},
        {QStringLiteral("scopeSafeLocalWrites"), scopeSafeLocalWrites},
        {QStringLiteral("mcpServerName"), mcpServerName},
        {QStringLiteral("mcpRegistered"), mcpRegistered},
        {QStringLiteral("updatedAt"), updatedAt},
    };
}

ConsentStore::ConsentStore(const QString &configDir)
    : m_filePath(configDir + QStringLiteral("/agent-os-consent.json")) {}

AgentConsentRecord ConsentStore::read() const {
    AgentConsentRecord rec;
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly))
        return rec;
    const QJsonObject obj = QJsonDocument::fromJson(file.readAll()).object();
    if (obj.isEmpty())
        return rec;

    rec.version = 1;
    rec.decision = obj.value(QStringLiteral("decision")).toString(QStringLiteral("pending"));
    rec.defaultMode = obj.value(QStringLiteral("defaultMode")).toString(QStringLiteral("codrive"));
    rec.preferredHarness = obj.value(QStringLiteral("preferredHarness")).toString();
    rec.preferredModel = obj.value(QStringLiteral("preferredModel")).toString();
    const QJsonObject scopes = obj.value(QStringLiteral("scopes")).toObject();
    rec.scopeOsAgentAcp = scopes.value(QStringLiteral("os_agent_acp")).toBool(false);
    rec.scopeExternalMcpRegister = scopes.value(QStringLiteral("external_mcp_register")).toBool(false);
    rec.scopeLiveTelemetrySpotlight = scopes.value(QStringLiteral("live_telemetry_spotlight")).toBool(false);
    rec.scopeSafeLocalWrites = scopes.value(QStringLiteral("safe_local_writes")).toBool(false);
    rec.mcpServerName = obj.value(QStringLiteral("mcpServerName")).toString(QStringLiteral("omarchytv"));
    rec.mcpRegistered = obj.value(QStringLiteral("mcpRegistered")).toBool(false);
    rec.updatedAt = obj.value(QStringLiteral("updatedAt")).toString();
    return rec;
}

AgentConsentRecord ConsentStore::write(AgentConsentRecord record) const {
    QDir().mkpath(QFileInfo(m_filePath).absolutePath());
    record.version = 1;
    record.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    QJsonObject scopes;
    scopes.insert(QStringLiteral("os_agent_acp"), record.scopeOsAgentAcp);
    scopes.insert(QStringLiteral("external_mcp_register"), record.scopeExternalMcpRegister);
    scopes.insert(QStringLiteral("live_telemetry_spotlight"), record.scopeLiveTelemetrySpotlight);
    scopes.insert(QStringLiteral("safe_local_writes"), record.scopeSafeLocalWrites);

    QJsonObject root;
    root.insert(QStringLiteral("version"), record.version);
    root.insert(QStringLiteral("decision"), record.decision);
    root.insert(QStringLiteral("defaultMode"), record.defaultMode);
    root.insert(QStringLiteral("preferredHarness"), record.preferredHarness);
    root.insert(QStringLiteral("preferredModel"), record.preferredModel);
    root.insert(QStringLiteral("scopes"), scopes);
    root.insert(QStringLiteral("mcpServerName"), record.mcpServerName);
    root.insert(QStringLiteral("mcpRegistered"), record.mcpRegistered);
    root.insert(QStringLiteral("updatedAt"), record.updatedAt);

    QSaveFile out(m_filePath);
    out.setDirectWriteFallback(false);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        out.commit();
        QFile::setPermissions(m_filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    return record;
}

AgentConsentRecord ConsentStore::grant(const QString &defaultMode, bool scopeAcp, bool scopeMcp, bool scopeTelemetry,
                                       bool scopeSafeWrites, const QString &preferredHarness,
                                       bool mcpRegistered) const {
    AgentConsentRecord rec = read();
    rec.decision = QStringLiteral("granted");
    rec.defaultMode = defaultMode.isEmpty() ? QStringLiteral("codrive") : defaultMode;
    rec.scopeOsAgentAcp = scopeAcp;
    rec.scopeExternalMcpRegister = scopeMcp;
    rec.scopeLiveTelemetrySpotlight = scopeTelemetry;
    rec.scopeSafeLocalWrites = scopeSafeWrites;
    if (!preferredHarness.isEmpty())
        rec.preferredHarness = preferredHarness;
    rec.mcpRegistered = mcpRegistered;
    return write(rec);
}

AgentConsentRecord ConsentStore::setLocalOnly() const {
    AgentConsentRecord rec;
    rec.decision = QStringLiteral("local_only");
    rec.defaultMode = QStringLiteral("observe");
    return write(rec);
}

AgentConsentRecord ConsentStore::revoke() const {
    AgentConsentRecord rec;
    rec.decision = QStringLiteral("revoked");
    rec.defaultMode = QStringLiteral("observe");
    rec.mcpRegistered = false;
    return write(rec);
}
