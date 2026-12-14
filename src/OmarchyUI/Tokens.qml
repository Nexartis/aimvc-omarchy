pragma Singleton
import QtQuick

// Fluid, viewport- and zoom-aware design tokens for AIMVC (OmarchyTV).
// Powered by bundled SIL OFL Poppins (display & UI) + JetBrains Mono (telemetry/timecode/domains).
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

    // Direction 1 Broadcast Appliance radii
    readonly property int radiusPanel: 8
    readonly property int radiusRow: 6
    readonly property int radiusBtn: 4
    readonly property int radiusBadge: 3

    // Fluid typography scale (px)
    readonly property int fontMicro: px(9)
    readonly property int fontMeta: px(10)
    readonly property int fontCaption: px(11)
    readonly property int fontBodySmall: px(12)
    readonly property int fontBody: px(13)
    readonly property int fontSubtitle: px(14)
    readonly property int fontTitle: px(16)
    readonly property int fontHeading: px(20)
    readonly property int fontHeadline: px(24)
    readonly property int fontDisplay: px(36)

    // Bundled brand typography (loaded via QFontDatabase::addApplicationFont at startup)
    readonly property string sansFamily: "Poppins"
    readonly property string monoFamily: "JetBrains Mono"

    // Fixed OCME / Neo-Surface origin & broadcast status swatches
    readonly property color cubiColor: "#14b8a6"
    readonly property color aimvColor: "#a855f7"
    readonly property color showrunnerColor: "#3b82f6"
    readonly property color ocmeColor: "#d97706"
    readonly property color ocmeInk: "#f59e0b"
    readonly property color skyColor: "#38bdf8"
    readonly property color liveGreen: "#10b981"
    readonly property color mvsPurple: "#8b5cf6"
    readonly property color mvsCyan: "#06b6d4"

    // Restrained cinema motion durations (ms) — harmonized Auris <-> AIMVC kinetic contract
    property bool reducedMotion: false

    function animMs(baseMs) {
        return reducedMotion ? 0 : baseMs
    }

    readonly property int durationMicro: 110
    readonly property int durationFast: 160
    readonly property int durationNormal: 220
    readonly property int durationSlow: 340
    readonly property int chromeTransitionMs: animMs(240)
    readonly property int hudFadeMs: animMs(220)
    readonly property int channelDwellMs: 950
    readonly property int switcherExitGraceMs: 260
    readonly property int minimalIdleHideMs: 2400

    // Canonical CornerFlowController timings & geometry (Auris <-> AIMVC parity)
    readonly property int tapResolveMs: 220
    readonly property int dwellPrimaryMs: 520
    readonly property int dwellSecondaryMs: 740
    readonly property int flowSettleMs: 460
    readonly property int edgeGap: 14
    readonly property int dragThresholdPx: 5
}
