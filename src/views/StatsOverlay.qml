import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Compact monospace "Stats for Nerds" telemetry HUD (toggled with I).
GlassPanel {
    id: root

    property bool shown: false
    property bool docked: false
    signal closeRequested()

    implicitWidth: docked
                   ? (parent ? parent.width : 300)
                   : Math.min(Tokens.px(310), parent ? Math.max(220, parent.width - 36) : 310)
    implicitHeight: statsCol.implicitHeight + (docked ? Tokens.spaceMd * 2 : Tokens.spaceLg * 2)
    fillColor: docked ? theme.panelBg : theme.glassFillStrong
    borderColor: docked ? "transparent" : theme.glassBorder
    cornerRadius: docked ? 0 : (theme.cardRadius > 0 ? theme.cardRadius : 12)
    elevated: !docked
    liquidRim: !docked
    visible: docked ? shown : (opacity > 0.01)
    opacity: docked ? 1.0 : (shown ? 1.0 : 0.0)

    Behavior on opacity {
        enabled: !root.docked && !Tokens.reducedMotion
        NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic }
    }

    Rectangle {
        visible: root.docked
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: theme.hairline
        z: 3
    }
    Rectangle {
        visible: root.docked
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: theme.hairline
        z: 3
    }

    ColumnLayout {
        id: statsCol
        anchors.fill: parent
        anchors.margins: root.docked ? Tokens.spaceMd : Tokens.spaceLg
        spacing: Tokens.spaceSm

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spaceSm

            Icon {
                name: "activity"
                size: 14
                color: theme.accent
            }

            Text {
                text: qsTr("Stream telemetry")
                font.family: Tokens.monoFamily
                font.pixelSize: Tokens.fontBodySmall
                font.weight: Font.Bold
                color: theme.accent
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                elide: Text.ElideRight
            }

            PillBadge {
                text: backend.playing ? "PLAYING" : (backend.loading ? "BUFFER" : "IDLE")
                variant: backend.playing ? "live" : "mono"
                pulsing: false
            }

            IconButton {
                visible: root.docked
                iconName: "close"
                iconSize: 12
                buttonSize: 22
                circular: true
                tooltip: qsTr("Close telemetry (I)")
                onClicked: root.closeRequested()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: theme.hairline
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: Tokens.spaceMd
            rowSpacing: 5

            Text { text: qsTr("Channel"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                textFormat: Text.PlainText
                text: backend.currentTitle.length > 0 ? backend.currentTitle : "—"
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Session"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                textFormat: Text.PlainText
                text: backend.sessionMode.length > 0 ? backend.sessionMode : "—"
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Origin"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                textFormat: Text.PlainText
                text: backend.sessionOriginActive.length > 0 ? backend.sessionOriginActive : "—"
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Video"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                textFormat: Text.PlainText
                text: (backend.videoResolution.length > 0 ? backend.videoResolution : "—")
                      + (backend.videoCodec.length > 0 ? (" · " + backend.videoCodec) : "")
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Audio"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                textFormat: Text.PlainText
                text: (backend.audioCodec.length > 0 ? backend.audioCodec : "—")
                      + " · " + Math.round((backend.muted ? 0 : backend.volume) * 100) + "%"
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Buffer"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            RowLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 6
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 5
                    radius: 3
                    color: theme.surfaceRaised
                    Rectangle {
                        width: parent.width * Math.max(0.0, Math.min(1.0, backend.bufferProgress))
                        height: parent.height
                        radius: 3
                        color: theme.accent
                    }
                }
                Text {
                    text: Math.round(backend.bufferProgress * 100) + "%"
                    font.family: Tokens.monoFamily
                    font.pixelSize: 10
                    color: theme.secondaryText
                }
            }
        }
    }
}
