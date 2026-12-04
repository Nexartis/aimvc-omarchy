pragma Singleton
import QtQuick

// Shared structural design tokens for Omarchy native desktop apps.
// Mirrors Omarchy shell's rhythm (Style.qml): crisp typography scale,
// consistent spacing ladder, and restrained desktop motion curves.
QtObject {
    // Spacing scale (px)
    readonly property int spaceXs: 4
    readonly property int spaceSm: 8
    readonly property int spaceMd: 12
    readonly property int spaceLg: 16
    readonly property int spaceXl: 24
    readonly property int space2xl: 32

    // Typography scale (px)
    readonly property int fontCaption: 11
    readonly property int fontBodySmall: 12
    readonly property int fontBody: 13
    readonly property int fontSubtitle: 14
    readonly property int fontTitle: 16
    readonly property int fontHeading: 20
    readonly property int fontDisplay: 34

    // Font families (every Omarchy machine ships Adwaita Sans + JetBrainsMono Nerd Font)
    readonly property string sansFamily: "Adwaita Sans"
    readonly property string monoFamily: "monospace"

    // Motion durations (ms)
    readonly property int durationMicro: 110
    readonly property int durationFast: 160
    readonly property int durationNormal: 220
    readonly property int durationSlow: 340
}
