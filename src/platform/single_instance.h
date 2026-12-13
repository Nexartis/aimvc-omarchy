#pragma once

#include "omarchy_kit/core/single_instance.hpp"
#include "platform/app_identity.h"

class SingleInstance : public OmarchyKit::Core::SingleInstance {
    Q_OBJECT

public:
    explicit SingleInstance(const QString &serverName = {}, QObject *parent = nullptr)
        : OmarchyKit::Core::SingleInstance(
              serverName.trimmed().isEmpty() ? AppIdentity{}.ipcServerName : serverName,
              parent
          ) {}

    bool tryNotifyExisting(const QString &command = QStringLiteral("activate")) {
        return OmarchyKit::Core::SingleInstance::tryNotifyExisting(command, 250);
    }

    bool listen() {
        return OmarchyKit::Core::SingleInstance::listen(nullptr);
    }
};
