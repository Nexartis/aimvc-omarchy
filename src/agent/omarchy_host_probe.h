#pragma once

#include <QPair>
#include <QString>
#include <QVariantMap>

#include "omarchy_kit/agent_mesh/omarchy_host_probe.hpp"
#include "platform/app_identity.h"

using HarnessDescriptor = OmarchyKit::AgentMesh::HarnessDescriptor;
using OmarchyAgentWatcher = OmarchyKit::AgentMesh::OmarchyAgentWatcher;

struct OmarchyHostInfo : OmarchyKit::AgentMesh::OmarchyHostInfo {
    bool ytDlpAvailable = false;
    QString ytDlpPath;

    QVariantMap toVariantMap() const;
};

class OmarchyHostProbe : public OmarchyKit::AgentMesh::OmarchyHostProbe {
public:
    static OmarchyHostInfo probe(const AppIdentity &identity = {}, bool mockMode = false);

    static QPair<bool, QString> registerMcpServer(const QString &selfExecutablePath,
                                                  const AppIdentity &identity = {}, bool mockMode = false);
    static QPair<bool, QString> unregisterMcpServer(const AppIdentity &identity = {}, bool mockMode = false);
    static bool detectLegacyEnabledRegistration(const QString &listOutput, const AppIdentity &identity,
                                                const QString &selfExecutablePath,
                                                QString *legacyServerNameOut = nullptr);
};
