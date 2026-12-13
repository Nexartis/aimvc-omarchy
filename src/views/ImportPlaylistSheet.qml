import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Safe Import Preview Sheet: inspects every incoming omarchy-rocks://, aimvc://, or
// omarchytv:// share URI, .aimvc.json bundle, or dropped .m3u8 file before saving or tuning.
// Untrusted playlists NEVER auto-play silently.
ModalSheet {
    id: root
    objectName: "importPlaylistSheet"

    readonly property var info: backend.pendingImport || ({})
    readonly property var itemsList: info.items || []
    readonly property var domainsList: info.domains || []

    title: qsTr("Import Playlist Preview")
    subtitle: info.title
              ? qsTr("%1 · %2 tracks · %3 (from %4)")
                    .arg(info.title)
                    .arg(info.itemCount || 0)
                    .arg(info.totalDurationLabel || "0m")
                    .arg(info.sourceSummary || "external")
              : qsTr("Inspect sources before importing into Omarchy Rocks")
    iconName: "shield"
    sheetWidth: 560

    onClosed: {
        if (backend.pendingImport && backend.pendingImport.valid)
            backend.cancelPendingImport()
    }

    // Security domain inspection strip
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: domainCol.implicitHeight + 18
        radius: theme.controlRadius > 0 ? theme.controlRadius : 8
        color: theme.surface1
        border.width: 1
        border.color: theme.hairline

        ColumnLayout {
            id: domainCol
            anchors.fill: parent
            anchors.margins: 9
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Icon {
                    name: "shield"
                    size: 14
                    color: theme.accent
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Stream hosts in this playlist (verify before playing):")
                    font.family: Tokens.sansFamily
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    color: theme.secondaryText
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: root.domainsList

                    Rectangle {
                        required property string modelData
                        width: dText.implicitWidth + 14
                        height: 22
                        radius: 5
                        color: theme.surface2
                        border.width: 1
                        border.color: theme.hairline

                        Text {
                            id: dText
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: modelData
                            font.family: Tokens.monoFamily
                            font.pixelSize: 11
                            color: theme.foreground
                        }
                    }
                }
            }
        }
    }

    // Track preview list (height adapts smoothly to short tiled windows)
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(120, Math.min(240, root.maxSheetHeight - 280))
        radius: theme.controlRadius > 0 ? theme.controlRadius : 8
        color: theme.surface1
        border.width: 1
        border.color: theme.hairline

        ListView {
            id: previewList
            anchors.fill: parent
            anchors.margins: 6
            clip: true
            spacing: 4
            model: root.itemsList

            delegate: Rectangle {
                required property var modelData
                required property int index
                width: previewList.width
                height: 40
                radius: 6
                color: theme.surface2

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8

                    Text {
                        Layout.preferredWidth: 20
                        text: String(index + 1).padStart(2, "0")
                        font.family: Tokens.monoFamily
                        font.pixelSize: 11
                        color: theme.mutedText
                    }

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: modelData.title || ""
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBodySmall
                        color: theme.foreground
                        elide: Text.ElideRight
                    }

                    PillBadge {
                        text: (modelData.connector || "iptv").toUpperCase()
                        variant: "subtle"
                    }
                }
            }
        }
    }

    // Footer confirmation actions (wraps gracefully on narrow tiles)
    Flow {
        Layout.fillWidth: true
        spacing: Tokens.spaceSm

        ActionButton {
            variant: "primary"
            iconName: "play"
            text: qsTr("Import & Watch")
            onClicked: {
                backend.confirmPendingImport(true)
                root.close()
            }
        }

        ActionButton {
            variant: "ghost"
            iconName: "plus"
            text: qsTr("Import")
            onClicked: {
                backend.confirmPendingImport(false)
                root.close()
            }
        }

        ActionButton {
            variant: "ghost"
            text: qsTr("Cancel")
            onClicked: {
                backend.cancelPendingImport()
                root.close()
            }
        }
    }
}
