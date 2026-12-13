#pragma once

#include "omarchy_kit/platform_gui/idle_inhibitor.hpp"

class IdleInhibitor : public OmarchyKit::PlatformGui::IdleInhibitor {
    Q_OBJECT

public:
    explicit IdleInhibitor(
        const QString &appName = QStringLiteral("Omarchy Rocks"),
        const QString &reason = QStringLiteral("Watching live video"),
        QObject *parent = nullptr
    )
        : OmarchyKit::PlatformGui::IdleInhibitor(appName, reason, parent) {}
};
