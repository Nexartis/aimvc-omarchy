#pragma once

#include "omarchy_kit/platform_gui/desktop_window_controller.hpp"

class DesktopWindowController : public OmarchyKit::PlatformGui::DesktopWindowController {
    Q_OBJECT

public:
    explicit DesktopWindowController(QObject *parent = nullptr)
        : OmarchyKit::PlatformGui::DesktopWindowController(
              {QStringLiteral("omarchy-rocks"), QStringLiteral("aimvc")},
              parent
          ) {}
};
