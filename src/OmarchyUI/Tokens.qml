pragma Singleton
import QtQuick

// Fluid, viewport- and zoom-aware design tokens for AI Music Video Channel (OmarchyTV).
// Powered by bundled SIL OFL Poppins (display & UI) + JetBrains Mono (telemetry/timecode).
QtObject {
    id: tokens

    // Dynamically driven by Main.qml from window geometry * user zoom (Ctrl++ / Ctrl+- / Ctrl+0).
    property real uiScale: 1.0

    function px(basePx) {
        return Math.max(1, Math.round(basePx * uiScale))
    }

    // Fluid spacing scale (px)
    readonly property int spaceXs: px(4)
    readonly property int spaceSm: px(8)
    readonly property int spaceMd: px(12)
    readonly property int spaceLg: px(16)
    readonly property int spaceXl: px(24)
    readonly property int space2xl: px(32)

    // Fluid typography scale (px)
    readonly property int fontCaption: px(11)
    readonly property int fontBodySmall: px(12)
    readonly property int fontBody: px(13)
    readonly property int fontSubtitle: px(14)
    readonly property int fontTitle: px(16)
    readonly property int fontHeading: px(20)
    readonly property int fontDisplay: px(36)

    // Bundled brand typography (loaded via QFontDatabase::addApplicationFont at startup)
    readonly property string sansFamily: "Poppins"
    readonly property string monoFamily: "JetBrains Mono"

    // Restrained cinema motion durations (ms)
    readonly property int durationMicro: 110
    readonly property int durationFast: 160
    readonly property int durationNormal: 220
    readonly property int durationSlow: 340
}
