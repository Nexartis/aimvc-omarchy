import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Direction 1 compact broadcast top bar: AIMVC mark, live OCME network telemetry,
// 3-theme pill switcher (Lunar / Solunaria / MVS), and Bezz AI command trigger.
Item {
    id: root

    property bool bezzOpen: false
    signal openCommandPaletteRequested()
    signal toggleBezzRequested()
    signal skinSelected(string skinId)

    implicitHeight: Tokens.px(34)

    readonly property int liveChannels: backend.ocmeNetworkStats.liveChannels !== undefined
                                        ? backend.ocmeNetworkStats.liveChannels : 0
    readonly property int totalChannels: backend.ocmeNetworkStats.totalChannels !== undefined
                                         ? backend.ocmeNetworkStats.totalChannels : 0

    RowLayout {
        anchors.fill: parent
        spacing: 12

        // Left: AIMVC Brand Mark + Live OCME Network Pulse
        RowLayout {
            spacing: 12

            Image {
                Layout.preferredHeight: Tokens.px(18)
                Layout.preferredWidth: Tokens.px(74)
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                source: "qrc:/brand/aimvc-main-white-logo.png"
            }

            Rectangle {
                implicitWidth: 1
                implicitHeight: 14
                color: theme.borderIdle
            }

            RowLayout {
                spacing: 7

                Rectangle {
                    implicitWidth: 6
                    implicitHeight: 6
                    radius: 3
                    color: root.liveChannels > 0 ? Tokens.liveGreen : theme.inkMeta

                    SequentialAnimation on opacity {
                        running: root.visible && root.liveChannels > 0
                        loops: Animation.Infinite
                        NumberAnimation { from: 1.0; to: 0.38; duration: 950; easing.type: Easing.InOutSine }
                        NumberAnimation { from: 0.38; to: 1.0; duration: 950; easing.type: Easing.InOutSine }
                    }
                }

                Text {
                    textFormat: Text.PlainText
                    text: root.totalChannels > 0
                          ? qsTr("OCME BROADCAST · %1/%2 LIVE").arg(root.liveChannels).arg(root.totalChannels)
                          : qsTr("OCME BROADCAST · SYNCING")
                    font.family: Tokens.monoFamily
                    font.pixelSize: Tokens.fontMeta
                    font.weight: Font.Medium
                    font.letterSpacing: 0.6
                    color: theme.mutedText
                }
            }
        }

        Item { Layout.fillWidth: true }

        // Right: 3-Theme Pill Switcher (Lunar / Solunaria / MVS) + Bezz AI Trigger
        RowLayout {
            spacing: 8

            Rectangle {
                visible: root.width >= 480
                implicitHeight: Tokens.px(30)
                implicitWidth: themeSwitchRow.implicitWidth + 8
                radius: Tokens.radiusBtn
                color: theme.panelBg
                border.width: 1
                border.color: theme.borderPanel

                RowLayout {
                    id: themeSwitchRow
                    anchors.centerIn: parent
                    spacing: 4

                    Text {
                        visible: root.width >= 680
                        textFormat: Text.PlainText
                        text: qsTr("THEME")
                        font.family: Tokens.monoFamily
                        font.pixelSize: Tokens.fontMicro
                        font.letterSpacing: 0.6
                        color: theme.inkMeta
                        Layout.leftMargin: 4
                        Layout.rightMargin: 2
                    }

                    Repeater {
                        model: [
                            { id: "aimvc-lunar", label: "Lunar", swatch: "#818cf8" },
                            { id: "solunaria", label: "Solunaria", swatch: "#d4a84b" },
                            { id: "musicvideoshow", label: "MVS", swatch: "#8b5cf6" }
                        ]

                        Rectangle {
                            id: themePill
                            required property var modelData
                            readonly property bool active: skin.activeSkinId === modelData.id

                            implicitHeight: Tokens.px(22)
                            implicitWidth: pillContent.implicitWidth + (root.width < 600 ? 10 : 14)
                            radius: Tokens.radiusBadge
                            color: active
                                   ? theme.surfaceHover
                                   : (pillMouse.containsMouse ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.05) : "transparent")
                            border.width: 1
                            border.color: active ? theme.borderIdle : "transparent"
                            scale: pillMouse.pressed ? 0.96 : 1.0

                            Behavior on color { ColorAnimation { duration: Tokens.durationFast } }
                            Behavior on border.color { ColorAnimation { duration: Tokens.durationFast } }
                            Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.35 } }

                            RowLayout {
                                id: pillContent
                                anchors.centerIn: parent
                                spacing: 5

                                Rectangle {
                                    implicitWidth: 7
                                    implicitHeight: 7
                                    radius: 3.5
                                    color: themePill.modelData.swatch
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    text: themePill.modelData.label
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: Tokens.fontMeta + 0.5
                                    font.weight: Font.Medium
                                    color: themePill.active
                                           ? theme.foreground
                                           : (pillMouse.containsMouse ? theme.inkTitle : theme.inkMeta)
                                }
                            }

                            MouseArea {
                                id: pillMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.skinSelected(themePill.modelData.id)
                            }
                        }
                    }
                }
            }

            // Bezz AI Command Trigger
            Rectangle {
                implicitHeight: Tokens.px(30)
                implicitWidth: bezzBtnRow.implicitWidth + 16
                radius: Tokens.radiusBtn
                color: root.bezzOpen
                       ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.22)
                       : (bezzBtnMouse.containsMouse ? theme.surfaceHover : theme.panelBg)
                border.width: 1
                border.color: root.bezzOpen ? theme.accent
                                            : (bezzBtnMouse.containsMouse ? theme.borderIdle : theme.borderPanel)
                scale: bezzBtnMouse.pressed ? 0.97 : 1.0

                Behavior on color { ColorAnimation { duration: Tokens.durationFast } }
                Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.35 } }

                RowLayout {
                    id: bezzBtnRow
                    anchors.centerIn: parent
                    spacing: 6

                    Icon {
                        name: "sparkles"
                        size: 13
                        color: theme.accentBright
                    }

                    Text {
                        textFormat: Text.PlainText
                        text: "Bezz AI"
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        font.weight: Font.Medium
                        color: theme.foreground
                    }

                    Rectangle {
                        visible: root.width >= 600
                        implicitHeight: 16
                        implicitWidth: kbdTxt.implicitWidth + 8
                        radius: Tokens.radiusBadge
                        color: theme.chassis
                        border.width: 1
                        border.color: theme.borderPanel

                        Text {
                            id: kbdTxt
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: "Ctrl+K"
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontMicro
                            color: theme.inkMeta
                        }
                    }
                }

                MouseArea {
                    id: bezzBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.openCommandPaletteRequested()
                }
            }
        }
    }
}
