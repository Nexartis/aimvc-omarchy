import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Compact monospace "Stats for Nerds" telemetry HUD (toggled with I).
GlassPanel {
    id: root

    property bool shown: false

    implicitWidth: Math.min(Tokens.px(310), parent ? Math.max(220, parent.width - 36) : 310)
    implicitHeight: statsCol.implicitHeight + Tokens.spaceLg * 2
    fillColor: theme.glassFillStrong
    borderColor: theme.glassBorder
    cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 12
    visible: opacity > 0.01
    opacity: shown ? 1.0 : 0.0

    Behavior on opacity {
        NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic }
    }

    ColumnLayout {
        id: statsCol
        anchors.fill: parent
        anchors.margins: Tokens.spaceLg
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
            }

            PillBadge {
                text: backend.playing ? "PLAYING" : (backend.loading ? "BUFFER" : "IDLE")
                variant: backend.playing ? "live" : "mono"
                pulsing: false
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
                textFormat: Text.PlainText
                text: backend.currentTitle.length > 0 ? backend.currentTitle : "—"
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Session"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: backend.sessionMode.length > 0 ? backend.sessionMode : "—"
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Origin"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: backend.sessionOriginActive.length > 0 ? backend.sessionOriginActive : "—"
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Video"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: (backend.videoResolution.length > 0 ? backend.videoResolution : "—")
                      + (backend.videoCodec.length > 0 ? (" · " + backend.videoCodec) : "")
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Audio"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: (backend.audioCodec.length > 0 ? backend.audioCodec : "—")
                      + " · " + Math.round((backend.muted ? 0 : backend.volume) * 100) + "%"
                font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.foreground; elide: Text.ElideRight
            }

            Text { text: qsTr("Buffer"); font.family: Tokens.monoFamily; font.pixelSize: 11; color: theme.mutedText }
            RowLayout {
                Layout.fillWidth: true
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
