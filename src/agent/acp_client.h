#pragma once

#include "omarchy_kit/agent_mesh/acp_client.hpp"
#include "platform/app_identity.h"

class AcpClient : public OmarchyKit::AgentMesh::AcpClient {
    Q_OBJECT

public:
    explicit AcpClient(const AppIdentity &identity = {}, QObject *parent = nullptr)
        : OmarchyKit::AgentMesh::AcpClient(
              identity.toKitIdentity(),
              identity.toolPrefix,
              identity.legacyAppIds,
              parent
          ) {}

    static bool isPermittedToolCall(const QJsonObject &toolCall,
                                    const QString &toolPrefix = QStringLiteral("bezz_"),
                                    const QString &mcpServerName = QStringLiteral("omarchy-rocks"),
                                    const QStringList &legacyServerNames = AppIdentity{}.legacyAppIds) {
        return OmarchyKit::AgentMesh::AcpClient::isPermittedToolCall(
            toolCall,
            toolPrefix,
            mcpServerName,
            legacyServerNames);
    }
};
