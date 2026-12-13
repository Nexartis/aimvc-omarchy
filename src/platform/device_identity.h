#pragma once

#include "omarchy_kit/crypto/device_identity.hpp"
#include "platform/app_identity.h"
#include "platform/fs_util.h"

class DeviceIdentity : public OmarchyKit::Crypto::DeviceIdentity {
public:
    explicit DeviceIdentity(const QString &storageDir = {}, bool enableMlDsa65 = false)
        : OmarchyKit::Crypto::DeviceIdentity(
              storageDir.trimmed().isEmpty() ? omarchy::fs::xdgDataDir(AppIdentity{}.appId) : storageDir,
              enableMlDsa65
          ) {}
};
