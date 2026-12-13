import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Direction 1 slim 52px vertical left navigation rail for the Zero-Scroll Broadcast Appliance.
Rectangle {
    id: root

    property string activePane: "epg" // "epg" | "ecosystem" | "lineup"
    property bool inspectorVisible: true
    property bool bezzOpen: false
    property bool ambientHomeActive: false

    signal paneSelected(string pane)
    signal toggleAmbientHomeRequested()
    signal toggleBezzRequested()
    signal openSettingsRequested()

    implicitWidth: Tokens.px(52)
    color: theme.railBg

    // Crisp 1px right hairline border
    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 1
        color: theme.borderPanel
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: 12
        anchors.bottomMargin: 12
        anchors.leftMargin: 5
        anchors.rightMargin: 5
        spacing: 20

        // Top Brand Mark — toggles Living Ambient Stage (Lunar Astronaut / Solunaria Observatory)
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 38
            Layout.preferredHeight: 32
            radius: Tokens.radiusBtn
            color: brandMouse.containsMouse
                   ? theme.surfaceHover
                   : (root.ambientHomeActive ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16) : "transparent")
            border.width: root.ambientHomeActive ? 1 : 0
            border.color: theme.accent

            Behavior on color { ColorAnimation { duration: Tokens.durationFast } }

            Image {
                anchors.centerIn: parent
                width: 32
                height: 16
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                source: "qrc:/brand/aimvc-main-white-logo.png"
                opacity: root.ambientHomeActive || brandMouse.containsMouse ? 1.0 : 0.88
            }

            MouseArea {
                id: brandMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.toggleAmbientHomeRequested()
            }
        }

        // Primary Discovery Pane Navigation (Guide / OCME / Lineup)
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: [
                    { key: "epg", icon: "tv", label: qsTr("Guide") },
                    { key: "ecosystem", icon: "radio", label: qsTr("OCME") },
                    { key: "lineup", icon: "layers", label: qsTr("Lineup") }
                ]

                Rectangle {
                    id: railBtn
                    required property var modelData
                    readonly property bool selected: root.inspectorVisible && !root.bezzOpen
                                                     && root.activePane === modelData.key

                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    radius: Tokens.radiusBtn
                    color: selected
                           ? theme.surfaceHover
                           : (btnHover.containsMouse ? theme.surfaceHover : "transparent")
                    border.width: selected ? 1 : 0
                    border.color: selected ? theme.borderIdle : "transparent"
                    scale: btnHover.pressed ? 0.95 : 1.0

                    Behavior on color { ColorAnimation { duration: Tokens.durationFast } }
                    Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.35 } }

                    // Left active accent indicator tick
                    Rectangle {
                        visible: railBtn.selected
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: 2
                        height: 18
                        radius: 1
                        color: theme.accent
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 3

                        Icon {
                            Layout.alignment: Qt.AlignHCenter
                            name: railBtn.modelData.icon
                            size: 15
                            color: railBtn.selected
                                   ? theme.accentBright
                                   : (btnHover.containsMouse ? theme.inkTitle : theme.inkMeta)
                        }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            textFormat: Text.PlainText
                            text: railBtn.modelData.label
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontMicro
                            font.weight: Font.Medium
                            color: railBtn.selected
                                   ? theme.foreground
                                   : (btnHover.containsMouse ? theme.inkTitle : theme.inkMeta)
                        }
                    }

                    MouseArea {
                        id: btnHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.paneSelected(railBtn.modelData.key)
                    }
                }
            }
        }

        Item { Layout.fillHeight: true }

        // Bottom Group: Bezz AI + Settings + OMARCHY badge
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Rectangle {
                id: bezzRailBtn
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 40
                Layout.preferredHeight: 40
                radius: Tokens.radiusBtn
                color: root.bezzOpen
                       ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.18)
                       : (bezzMouse.containsMouse ? theme.surfaceHover : "transparent")
                border.width: root.bezzOpen ? 1 : 0
                border.color: theme.accent
                scale: bezzMouse.pressed ? 0.95 : 1.0

                Behavior on color { ColorAnimation { duration: Tokens.durationFast } }
                Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.35 } }

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 3

                    Icon {
                        Layout.alignment: Qt.AlignHCenter
                        name: "sparkles"
                        size: 15
                        color: root.bezzOpen ? theme.accentBright
                                             : (bezzMouse.containsMouse ? theme.foreground : theme.inkMeta)
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        textFormat: Text.PlainText
                        text: "Bezz"
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontMicro
                        font.weight: Font.Medium
                        color: root.bezzOpen ? theme.foreground
                                             : (bezzMouse.containsMouse ? theme.inkTitle : theme.inkMeta)
                    }
                }

                MouseArea {
                    id: bezzMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleBezzRequested()
                }
            }

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 34
                Layout.preferredHeight: 28
                radius: Tokens.radiusBtn
                color: cfgMouse.containsMouse ? theme.surfaceHover : "transparent"

                Icon {
                    anchors.centerIn: parent
                    name: "settings"
                    size: 14
                    color: cfgMouse.containsMouse ? theme.inkTitle : theme.inkMeta
                }

                MouseArea {
                    id: cfgMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.openSettingsRequested()
                }
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 4
                textFormat: Text.PlainText
                text: "OMARCHY"
                font.family: Tokens.monoFamily
                font.pixelSize: Math.max(7, Tokens.px(8))
                font.weight: Font.Medium
                font.letterSpacing: 0.6
                color: theme.inkMeta
            }
        }
    }
}
