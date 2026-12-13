import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Direction 1 elevated bottom control deck:
// - Recessed CH 01–CH 07 tactile keypad (with 180ms hover pre-warming)
// - Center transport group (Prev / circular accent-deep Play-Pause / Next)
// - Right tool buttons (Volume, Ambient Home Stage, Cast, Stats, Fullscreen)
Rectangle {
    id: root

    property bool isPlaying: false
    property bool ambientHomeActive: false
    property bool statsOpen: false

    signal togglePlayPauseRequested()
    signal toggleAmbientHomeRequested()
    signal openCastRequested()
    signal toggleStatsRequested()
    signal toggleFullscreenRequested()

    implicitHeight: Tokens.px(54)
    radius: Tokens.radiusPanel
    color: theme.panelBg
    border.width: 1
    border.color: theme.borderPanel

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 14

        // Left: Recessed OCME Channel Keypad (CH 01..CH 07)
        Rectangle {
            id: keypadTray
            Layout.alignment: Qt.AlignVCenter
            implicitHeight: Tokens.px(32)
            implicitWidth: Math.min(keypadRow.implicitWidth + 6, root.width * 0.58)
            radius: Tokens.radiusRow
            color: theme.chassis
            border.width: 1
            border.color: theme.borderPanel
            clip: true

            Row {
                id: keypadRow
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 3
                spacing: 2

                Repeater {
                    model: backend.ocmeChannels

                    Rectangle {
                        id: chTab
                        required property var modelData
                        readonly property bool active: backend.currentChannelId === modelData.id
                        readonly property bool isStandby: !modelData.playable || modelData.channelMode === "test"

                        width: Math.max(Tokens.px(root.width < 620 ? 36 : 42), chTabText.implicitWidth + (root.width < 620 ? 8 : 12))
                        height: Tokens.px(26)
                        radius: Tokens.radiusBadge
                        color: active
                               ? theme.accent
                               : (tabMouse.containsMouse && !isStandby ? theme.surfaceHover : "transparent")
                        opacity: isStandby && !active ? 0.50 : 1.0
                        scale: tabMouse.pressed ? 0.95 : 1.0

                        Behavior on color { ColorAnimation { duration: Tokens.durationFast } }
                        Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.35 } }

                        Timer {
                            id: hoverWarmTimer
                            interval: 180
                            repeat: false
                            onTriggered: {
                                if (!chTab.isStandby && !chTab.active)
                                    backend.warmChannel(chTab.modelData.id)
                            }
                        }

                        Text {
                            id: chTabText
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: chTab.modelData.displayNumber || ("CH " + (chTab.modelData.channelNumber || ""))
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontMeta + 0.5
                            font.weight: chTab.active ? Font.DemiBold : Font.Medium
                            color: chTab.active
                                   ? "#ffffff"
                                   : (tabMouse.containsMouse ? theme.foreground : theme.inkMeta)
                        }

                        MouseArea {
                            id: tabMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onEntered: hoverWarmTimer.restart()
                            onExited: hoverWarmTimer.stop()
                            onClicked: {
                                if (chTab.isStandby)
                                    backend.showToast(qsTr("%1 is currently on standby").arg(chTab.modelData.title), "info")
                                else
                                    backend.tuneChannelById(chTab.modelData.id)
                            }
                        }
                    }
                }
            }
        }

        Item { Layout.fillWidth: true }

        // Center: Transport Controls (Prev / Circular Play-Pause / Next)
        RowLayout {
            spacing: 8

            Rectangle {
                implicitWidth: Tokens.px(30)
                implicitHeight: Tokens.px(30)
                radius: Tokens.radiusBtn
                color: prevMouse.containsMouse ? theme.surfaceHover : "transparent"
                border.width: 1
                border.color: prevMouse.containsMouse ? theme.borderIdle : theme.borderPanel
                scale: prevMouse.pressed ? 0.94 : 1.0
                Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.35 } }

                Icon {
                    anchors.centerIn: parent
                    name: "skip-back"
                    size: 13
                    color: prevMouse.containsMouse ? theme.foreground : theme.secondaryText
                }
                MouseArea {
                    id: prevMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.currentIsSmart ? backend.previousSmartTrack() : backend.previousChannel()
                }
            }

            Rectangle {
                implicitWidth: Tokens.px(34)
                implicitHeight: Tokens.px(34)
                radius: implicitWidth * 0.5
                color: playMouse.containsMouse ? theme.accent : theme.accentDeep
                scale: playMouse.pressed ? 0.92 : 1.0
                Behavior on color { ColorAnimation { duration: Tokens.durationFast } }
                Behavior on scale { SpringAnimation { spring: 5.0; damping: 0.32 } }

                Icon {
                    anchors.centerIn: parent
                    name: root.isPlaying ? "pause" : "play"
                    size: 14
                    color: "#ffffff"
                }
                MouseArea {
                    id: playMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.togglePlayPauseRequested()
                }
            }

            Rectangle {
                implicitWidth: Tokens.px(30)
                implicitHeight: Tokens.px(30)
                radius: Tokens.radiusBtn
                color: nextMouse.containsMouse ? theme.surfaceHover : "transparent"
                border.width: 1
                border.color: nextMouse.containsMouse ? theme.borderIdle : theme.borderPanel
                scale: nextMouse.pressed ? 0.94 : 1.0
                Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.35 } }

                Icon {
                    anchors.centerIn: parent
                    name: "skip-forward"
                    size: 13
                    color: nextMouse.containsMouse ? theme.foreground : theme.secondaryText
                }
                MouseArea {
                    id: nextMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.currentIsSmart ? backend.skipSmartTrack() : backend.nextChannel()
                }
            }
        }

        Item { Layout.fillWidth: true }

        // Right: Volume, Ambient Stage toggle, Cast, Stats, Fullscreen
        RowLayout {
            spacing: 6

            VolumeControl {
                visible: root.width >= 680
                volume: backend.volume
                muted: backend.muted
                compact: true
                onMuteToggled: backend.muted = !backend.muted
                onVolumeEdited: function(v) {
                    if (backend.muted && v > 0)
                        backend.muted = false
                    backend.volume = v
                }
            }

            Rectangle {
                visible: root.width < 680
                implicitWidth: Tokens.px(30)
                implicitHeight: Tokens.px(30)
                radius: Tokens.radiusBtn
                color: muteMouse.containsMouse ? theme.surfaceHover : "transparent"
                border.width: 1
                border.color: muteMouse.containsMouse ? theme.borderIdle : theme.borderPanel

                Icon {
                    anchors.centerIn: parent
                    name: backend.muted ? "volume-muted" : "volume"
                    size: 13
                    color: backend.muted ? theme.liveColor : theme.secondaryText
                }
                MouseArea {
                    id: muteMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.muted = !backend.muted
                }
            }

            // Ambient Home Stage Toggle (Lunar Astronaut / Solunaria Observatory)
            Rectangle {
                implicitWidth: Tokens.px(30)
                implicitHeight: Tokens.px(30)
                radius: Tokens.radiusBtn
                color: root.ambientHomeActive
                       ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.20)
                       : (homeMouse.containsMouse ? theme.surfaceHover : "transparent")
                border.width: 1
                border.color: root.ambientHomeActive ? theme.accent
                                                     : (homeMouse.containsMouse ? theme.borderIdle : theme.borderPanel)

                Icon {
                    anchors.centerIn: parent
                    name: "home"
                    size: 13
                    color: root.ambientHomeActive ? theme.accentBright : theme.secondaryText
                }
                MouseArea {
                    id: homeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleAmbientHomeRequested()
                }
            }

            Rectangle {
                implicitWidth: Tokens.px(30)
                implicitHeight: Tokens.px(30)
                radius: Tokens.radiusBtn
                color: castManager.casting
                       ? Qt.rgba(Tokens.liveGreen.r, Tokens.liveGreen.g, Tokens.liveGreen.b, 0.18)
                       : (castMouse.containsMouse ? theme.surfaceHover : "transparent")
                border.width: 1
                border.color: castManager.casting ? Tokens.liveGreen
                                                  : (castMouse.containsMouse ? theme.borderIdle : theme.borderPanel)

                Icon {
                    anchors.centerIn: parent
                    name: "cast"
                    size: 13
                    color: castManager.casting ? Tokens.liveGreen : theme.secondaryText
                }
                MouseArea {
                    id: castMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.openCastRequested()
                }
            }

            Rectangle {
                visible: root.width >= 600
                implicitWidth: Tokens.px(30)
                implicitHeight: Tokens.px(30)
                radius: Tokens.radiusBtn
                color: root.statsOpen
                       ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.18)
                       : (statsMouse.containsMouse ? theme.surfaceHover : "transparent")
                border.width: 1
                border.color: root.statsOpen ? theme.accent
                                             : (statsMouse.containsMouse ? theme.borderIdle : theme.borderPanel)

                Icon {
                    anchors.centerIn: parent
                    name: "activity"
                    size: 13
                    color: root.statsOpen ? theme.accentBright : theme.secondaryText
                }
                MouseArea {
                    id: statsMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleStatsRequested()
                }
            }

            Rectangle {
                implicitWidth: Tokens.px(30)
                implicitHeight: Tokens.px(30)
                radius: Tokens.radiusBtn
                color: fsMouse.containsMouse ? theme.surfaceHover : "transparent"
                border.width: 1
                border.color: fsMouse.containsMouse ? theme.borderIdle : theme.borderPanel

                Icon {
                    anchors.centerIn: parent
                    name: "fullscreen"
                    size: 13
                    color: fsMouse.containsMouse ? theme.foreground : theme.secondaryText
                }
                MouseArea {
                    id: fsMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleFullscreenRequested()
                }
            }
        }
    }
}
