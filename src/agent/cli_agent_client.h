#pragma once

#include "omarchy_kit/agent_mesh/headless_cli_client.hpp"
#include "platform/app_identity.h"

class HeadlessCliClient : public OmarchyKit::AgentMesh::HeadlessCliClient {
    Q_OBJECT

public:
    explicit HeadlessCliClient(const AppIdentity &identity = {}, QObject *parent = nullptr)
        : OmarchyKit::AgentMesh::HeadlessCliClient(
              identity.toKitIdentity(),
              identity.mcpServerName,
              identity.toolPrefix,
              parent
          ) {}

    static CommandSpec buildCommandSpec(const QString &harnessId, const QString &modelId,
                                        const QString &mcpConfigPath, const QString &systemContext,
                                        const QString &userMessage, const AppIdentity &identity = {}) {
        return OmarchyKit::AgentMesh::HeadlessCliClient::buildCommandSpec(
            harnessId,
            modelId,
            mcpConfigPath,
            systemContext,
            userMessage,
            identity.toKitIdentity(),
            identity.mcpServerName,
            identity.toolPrefix);
    }
};
