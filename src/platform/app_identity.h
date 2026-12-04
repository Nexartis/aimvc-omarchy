#pragma once

#include <QString>

// Shared application identity passed to reusable `omarchy_platform` and
// `omarchy_agent_os` modules so future Omarchy desktop apps can adopt them
// verbatim without renaming internal strings.
struct AppIdentity {
    QString appId = QStringLiteral("aimvc");
    QString displayName = QStringLiteral("AI Music Video Channel");
    QString version = QStringLiteral("0.5.0");
    QString configFolder = QStringLiteral("aimvc");
    QString mcpServerName = QStringLiteral("aimvc");
    QString toolPrefix = QStringLiteral("bezz_");
    QString ipcServerName = QStringLiteral("aimvc-ipc");
    QString envTokenVar = QStringLiteral("AIMVC_AGENT_OS_TOKEN");
    QString envLiveUrlVar = QStringLiteral("AIMVC_LIVE_URL");
    QString envMockVar = QStringLiteral("AIMVC_MOCK_OMARCHY");
};
