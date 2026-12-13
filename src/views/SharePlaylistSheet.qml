import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Ecosystem Community Hub publishing + portable playlist sharing & quick import:
// 1. Enrolled-machine Community Hub publish (omarchyrocks.com D1 + Bezz MCP)
// 2. Serverless aimvc://playlist?... share link
// 3. Universal .m3u8 & lossless .aimvc.json exports
// 4. Optional GitHub Gist publish
ModalSheet {
    id: root
    objectName: "sharePlaylistSheet"

    signal enrollRequested()

    property string channelId: ""
    property var summary: ({})

    function openForChannel(id) {
        channelId = id
        summary = backend.playlistSummary(id)
        importInput.text = ""
        open()
    }

    title: qsTr("Share Playlist")
    subtitle: summary.title
              ? qsTr("%1 · %2 tracks · %3")
                    .arg(summary.title)
                    .arg(summary.itemCount || 0)
                    .arg(summary.totalDurationLabel || "0m")
              : qsTr("Publish to the Community Hub or export a portable link")
    iconName: "share-2"
    sheetWidth: 560

    onClosed: importInput.clearFocus()

    // 1. Ecosystem Community Hub (Authorized Enrolled Machines Only)
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: hubCol.implicitHeight + 20
        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
        color: theme.surface1
        border.width: 1
        border.color: backend.enrolled ? theme.accent : theme.hairline

        ColumnLayout {
            id: hubCol
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Icon {
                    name: backend.enrolled ? "shield" : "sparkles"
                    size: 15
                    color: theme.accent
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Community Playlist Hub (omarchyrocks.com)")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    font.weight: Font.DemiBold
                    color: theme.foreground
                    elide: Text.ElideRight
                }

                PillBadge {
                    text: backend.enrolled ? qsTr("ENROLLED") : qsTr("ENROLL REQUIRED")
                    variant: backend.enrolled ? "accent" : "subtle"
                }
            }

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: backend.enrolled
                      ? qsTr("Publish with full metadata (%1) so other Omarchy machines and Bezz can discover, rate, and comment.")
                            .arg((root.summary.genre && root.summary.genre.length > 0)
                                 ? (root.summary.genre + (root.summary.mood ? (" · " + root.summary.mood) : ""))
                                 : qsTr("edit metadata in Playlist Studio anytime"))
                      : qsTr("Publishing, rating, and commenting in the Community Hub are reserved for enrolled Omarchy machines.")
                font.family: Tokens.sansFamily
                font.pixelSize: 11
                color: theme.secondaryText
                wrapMode: Text.Wrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ActionButton {
                    visible: backend.enrolled
                    variant: "primary"
                    iconName: "share-2"
                    text: backend.communityShareBusy ? qsTr("Publishing...") : qsTr("Publish to Community Hub")
                    enabled: !backend.communityShareBusy
                    onClicked: backend.publishPlaylistToHub(root.channelId)
                }

                ActionButton {
                    visible: !backend.enrolled
                    variant: "primary"
                    iconName: "shield"
                    text: qsTr("Enroll This Machine")
                    onClicked: {
                        root.close()
                        root.enrollRequested()
                    }
                }

                Text {
                    visible: backend.enrolled && backend.enrolledEmail.length > 0
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: qsTr("as %1").arg(backend.enrolledEmail)
                    font.family: Tokens.monoFamily
                    font.pixelSize: 11
                    color: theme.mutedText
                    elide: Text.ElideRight
                }
            }

            Text {
                visible: backend.lastCommunityShareUrl.length > 0
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: qsTr("Live on Hub: %1").arg(backend.lastCommunityShareUrl)
                font.family: Tokens.monoFamily
                font.pixelSize: 11
                color: theme.accent
                elide: Text.ElideMiddle
            }
        }
    }

    // 2. Direct aimvc:// link & portable exports
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 6

        Text {
            text: qsTr("Direct aimvc:// link")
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
                    textFormat: Text.PlainText
                    text: root.summary.shareUri || ""
                    font.family: Tokens.monoFamily
                    font.pixelSize: 11
                    color: theme.mutedText
                    elide: Text.ElideMiddle
                }
            }

            ActionButton {
                variant: "ghost"
                iconName: "copy"
                text: qsTr("Copy link")
                enabled: (root.summary.shareUri || "").length > 0
                onClicked: backend.copyShareLink(root.channelId)
            }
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
                variant: "ghost"
                iconName: "external-link"
                text: backend.shareGistBusy ? qsTr("Publishing Gist...") : qsTr("Publish GitHub Gist")
                enabled: !backend.shareGistBusy
                onClicked: backend.publishPlaylistGist(root.channelId)
            }
        }

        Text {
            visible: backend.lastGistUrl.length > 0
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: qsTr("Gist: %1").arg(backend.lastGistUrl)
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
            text: qsTr("Import a shared playlist")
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
                placeholderText: qsTr("Paste aimvc:// link or .m3u8 / .aimvc.json path...")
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
