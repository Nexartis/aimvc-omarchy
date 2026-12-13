#pragma once

#include "omarchy_kit/agent_mesh/consent_store.hpp"

using AgentConsentRecord = OmarchyKit::AgentMesh::AgentConsentRecord;

class ConsentStore : public OmarchyKit::AgentMesh::ConsentStore {
public:
    explicit ConsentStore(const QString &configDir)
        : OmarchyKit::AgentMesh::ConsentStore(configDir, QStringLiteral("omarchy-rocks")) {}

    AgentConsentRecord grant(const QString &defaultMode, bool scopeAcp, bool scopeMcp, bool scopeTelemetry,
                             bool scopeSafeWrites, const QString &preferredHarness = {},
                             bool mcpRegistered = false, const QString &preferredModel = {},
                             const QString &mcpServerName = QStringLiteral("omarchy-rocks")) const {
        return OmarchyKit::AgentMesh::ConsentStore::grant(
            defaultMode,
            scopeAcp,
            scopeMcp,
            scopeTelemetry,
            scopeSafeWrites,
            preferredHarness,
            mcpRegistered,
            preferredModel,
            mcpServerName);
    }
};
