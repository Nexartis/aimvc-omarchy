import QtQuick
import QtQuick.Layouts
import OmarchyUI

// 4-way zero-lock-in sharing & quick import sheet:
// 1. Compressed serverless omarchytv://playlist?... share link
// 2. Universal extended .m3u8 export (VLC / mpv / Kodi)
// 3. Lossless .omarchytv.json bundle export
// 4. Optional one-click GitHub Gist publish via `gh`
ModalSheet {
    id: root
    objectName: "sharePlaylistSheet"

    property string channelId: ""
    property var summary: ({})

    function openForChannel(id) {
        channelId = id
        summary = backend.playlistSummary(id)
        importInput.text = ""
        open()
    }

    title: qsTr("Share & Export Playlist")
    subtitle: summary.title
              ? qsTr("%1 · %2 tracks · %3")
                    .arg(summary.title)
                    .arg(summary.itemCount || 0)
                    .arg(summary.totalDurationLabel || "0m")
              : qsTr("Share via serverless link, portable file, or GitHub Gist")
    iconName: "share-2"
    sheetWidth: 540

    onClosed: importInput.clearFocus()

    // 1. Serverless share link
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 6

        Text {
            text: qsTr("Serverless share link (zero cloud account required)")
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontBodySmall
            font.weight: Font.Medium
            color: theme.secondaryText
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.width < 460 ? 1 : 2
            columnSpacing: Tokens.spaceSm
            rowSpacing: Tokens.spaceSm

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 38
                radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                color: theme.surface1
                border.width: 1
                border.color: theme.hairline
                clip: true

                Text {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: Text.AlignVCenter
                    text: root.summary.shareUri || ""
                    font.family: Tokens.monoFamily
                    font.pixelSize: 11
                    color: theme.mutedText
                    elide: Text.ElideMiddle
                }
            }

            ActionButton {
                variant: "primary"
                iconName: "copy"
                text: qsTr("Copy link")
                enabled: (root.summary.shareUri || "").length > 0
                onClicked: backend.copyShareLink(root.channelId)
            }
        }
    }

    // 2. Portable file exports & GitHub Gist
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 6

        Text {
            text: qsTr("Portable exports")
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontBodySmall
            font.weight: Font.Medium
            color: theme.secondaryText
        }

        Flow {
            Layout.fillWidth: true
            spacing: 8

            ActionButton {
                variant: "ghost"
                iconName: "download"
                text: qsTr("Export .m3u8")
                onClicked: backend.exportPlaylistFile(root.channelId, "m3u8")
            }

            ActionButton {
                variant: "ghost"
                iconName: "download"
                text: qsTr("Export .aimvc.json")
                onClicked: backend.exportPlaylistFile(root.channelId, "json")
            }

            ActionButton {
                variant: "primary"
                iconName: "share-2"
                text: backend.communityShareBusy ? qsTr("Sharing to Hub...") : qsTr("Share to Community Hub")
                enabled: !backend.communityShareBusy
                onClicked: backend.publishPlaylistToHub(root.channelId)
            }

            ActionButton {
                variant: "ghost"
                iconName: "external-link"
                text: backend.shareGistBusy ? qsTr("Publishing Gist...") : qsTr("Publish GitHub Gist")
                enabled: !backend.shareGistBusy
                onClicked: backend.publishPlaylistGist(root.channelId)
            }
        }

        Text {
            visible: backend.lastCommunityShareUrl.length > 0
            Layout.fillWidth: true
            text: qsTr("Community Hub: %1").arg(backend.lastCommunityShareUrl)
            font.family: Tokens.monoFamily
            font.pixelSize: 11
            color: theme.accent
            elide: Text.ElideMiddle
        }

        Text {
            visible: backend.lastGistUrl.length > 0
            Layout.fillWidth: true
            text: qsTr("Published: %1").arg(backend.lastGistUrl)
            font.family: Tokens.monoFamily
            font.pixelSize: 11
            color: theme.accent
            elide: Text.ElideMiddle
        }
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: theme.hairline
    }

    // 3. Import a shared link or local file
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 6

        Text {
            text: qsTr("Import shared playlist")
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontBodySmall
            font.weight: Font.Medium
            color: theme.secondaryText
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.width < 460 ? 1 : 2
            columnSpacing: Tokens.spaceSm
            rowSpacing: Tokens.spaceSm

            SearchField {
                id: importInput
                Layout.fillWidth: true
                iconName: "upload"
                placeholderText: qsTr("Paste aimvc:// link or .m3u8 / .json path...")
                onAccepted: {
                    if (backend.previewImportFromString(importInput.text))
                        root.close()
                }
            }

            ActionButton {
                variant: "ghost"
                iconName: "upload"
                text: qsTr("Preview")
                enabled: importInput.text.trim().length > 0
                onClicked: {
                    if (backend.previewImportFromString(importInput.text))
                        root.close()
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Item { Layout.fillWidth: true }
        ActionButton {
            variant: "ghost"
            text: qsTr("Close")
            onClicked: root.close()
        }
    }
}
