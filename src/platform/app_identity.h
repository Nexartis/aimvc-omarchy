#pragma once

#include <QString>

// Shared application identity passed to reusable `omarchy_platform` and
// `omarchy_agent_os` modules so future Omarchy desktop apps can adopt them
// verbatim without renaming internal strings.
struct AppIdentity {
    QString appId = QStringLiteral("omarchytv");
    QString displayName = QStringLiteral("OmarchyTV");
    QString version = QStringLiteral("0.2.0");
    QString configFolder = QStringLiteral("omarchytv-desktop");
    QString mcpServerName = QStringLiteral("omarchytv");
    QString toolPrefix = QStringLiteral("bezz_");
    QString ipcServerName = QStringLiteral("omarchytv-desktop-ipc");
    QString envTokenVar = QStringLiteral("OMARCHYTV_AGENT_OS_TOKEN");
    QString envLiveUrlVar = QStringLiteral("OMARCHYTV_LIVE_URL");
    QString envMockVar = QStringLiteral("OMARCHYTV_MOCK_OMARCHY");
};
