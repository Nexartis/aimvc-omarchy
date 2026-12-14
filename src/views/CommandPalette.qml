import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import OmarchyUI

// Raycast / Linear-style keyboard-first Command Palette (Ctrl+K) for instant
// channel tuning and player actions.
Basic.Popup {
    id: root

    property bool rightToLeft: false

    signal executeAction(string actionId, string payload)

    modal: true
    focus: true
    closePolicy: Basic.Popup.CloseOnEscape | Basic.Popup.CloseOnPressOutside
    anchors.centerIn: parent
    width: Math.min(540, parent ? Math.max(300, parent.width - 28) : 540)
    readonly property int maxPaletteHeight: parent ? Math.max(220, parent.height - 40) : 440
    padding: 0

    Basic.Overlay.modal: Rectangle {
        color: theme.light ? "#48000000" : "#80000000"
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Tokens.durationFast; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: Tokens.durationNormal; easing.type: Easing.OutQuint }
        }
    }

    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Tokens.durationMicro }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: Tokens.durationMicro }
        }
    }

    property string query: ""
    property var items: []

    function rebuildItems() {
        const q = query.trim().toLowerCase()
        const out = []

        // Channels first
        const chs = backend.channels
        for (let i = 0; i < chs.length; ++i) {
            const c = chs[i]
            const hay = (c.title + " " + c.subtitle + " " + c.category + " " + c.badge).toLowerCase()
            if (q.length === 0 || hay.indexOf(q) >= 0) {
                out.push({
                    title: c.title,
                    subtitle: c.category + (c.live ? " · LIVE" : ""),
                    icon: c.live ? "radio" : "film",
                    shortcut: i === 0 ? "Enter" : "",
                    actionId: "tune",
                    payload: String(i)
                })
            }
        }

        // Built-in commands
        const cmds = [
            { title: qsTr("Ask Bezz AI curator"), subtitle: qsTr("Co-Drive"), icon: "bot", shortcut: "J", actionId: "bezz" },
            { title: qsTr("Cast to TV or screen"), subtitle: qsTr("Multi-screen"), icon: "cast", shortcut: "C", actionId: "cast" },
            { title: qsTr("Have a video to share? (Upload)"), subtitle: qsTr("OCME Creator"), icon: "upload", shortcut: "U", actionId: "shareVideo" },
            { title: qsTr("Surprise Me (Bezz crate-dig)"), subtitle: qsTr("Bezz VJ"), icon: "sparkles", shortcut: "", actionId: "bezzSurprise" },
            { title: backend.enrolled ? qsTr("AI Music Video Channel & OCME Pass active") : qsTr("Connect AI Music Video Channel (Optional)"), subtitle: "OCME Creator Pass", icon: "shield", shortcut: "", actionId: "enroll" },
            { title: qsTr("Reset player volume to 100%"), subtitle: qsTr("Audio"), icon: "volume", shortcut: "0", actionId: "resetVolume" },
            { title: qsTr("Restore default playlists"), subtitle: qsTr("Playlist Studio"), icon: "layers", shortcut: "", actionId: "restoreDefaults" },
            { title: qsTr("Sync local studio playlists"), subtitle: qsTr("Local Studio"), icon: "refresh", shortcut: "", actionId: "syncLocalStudio" },
            { title: qsTr("New playlist"), subtitle: qsTr("Playlist Studio"), icon: "folder", shortcut: "", actionId: "newPlaylist" },
            { title: qsTr("Bezz OS Agent permissions"), subtitle: qsTr("Omarchy Agent OS"), icon: "shield", shortcut: "Shift+J", actionId: "bezzGrant" },
            { title: qsTr("Agents & Trust inspector"), subtitle: qsTr("Omarchy Agent OS"), icon: "shield", shortcut: "", actionId: "agentsTrust" },
            { title: qsTr("Toggle channel guide"), subtitle: qsTr("Navigation"), icon: "guide", shortcut: "G", actionId: "guide" },
            { title: qsTr("Tune OCME CH 01–10"), subtitle: qsTr("Channels"), icon: "tv", shortcut: "1–9 / Alt+0", actionId: "quickZap" },
            { title: qsTr("Toggle ambient glow"), subtitle: qsTr("Display"), icon: "sparkles", shortcut: "B", actionId: "ambient" },
            { title: qsTr("Toggle stream telemetry"), subtitle: qsTr("Diagnostics"), icon: "activity", shortcut: "I", actionId: "stats" },
            { title: qsTr("Toggle floating PiP window"), subtitle: qsTr("Window"), icon: "pip", shortcut: "P", actionId: "mini" },
            { title: qsTr("Toggle fullscreen"), subtitle: qsTr("Window"), icon: "fullscreen", shortcut: "F", actionId: "fullscreen" },
            { title: qsTr("Back to Home"), subtitle: qsTr("Navigation"), icon: "home", shortcut: "H", actionId: "home" },
            { title: qsTr("Toggle minimal player"), subtitle: qsTr("Display"), icon: "minimize", shortcut: "X", actionId: "minimalMode" },
            { title: qsTr("Toggle full-bleed fill / aspect fit"), subtitle: qsTr("Display"), icon: "tv", shortcut: "Z", actionId: "fillScreen" },
            { title: qsTr("Reload stream"), subtitle: qsTr("Playback"), icon: "refresh", shortcut: "R", actionId: "reload" },
            { title: qsTr("Add M3U playlist"), subtitle: qsTr("Channels"), icon: "plus", shortcut: "A", actionId: "addM3u" },
            { title: qsTr("Channel settings"), subtitle: qsTr("Preferences"), icon: "settings", shortcut: "S", actionId: "settings" },
            { title: qsTr("Keyboard shortcuts"), subtitle: qsTr("Help"), icon: "keyboard", shortcut: "?", actionId: "shortcuts" }
        ]
        if (backend.currentIsSmart) {
            cmds.unshift(
                { title: qsTr("Edit smart playlist"), subtitle: qsTr("Playlist Studio"), icon: "edit-3", shortcut: "E", actionId: "editActivePlaylist" },
                { title: qsTr("Share or export playlist"), subtitle: qsTr("Playlist Studio"), icon: "share-2", shortcut: "", actionId: "shareActivePlaylist" }
            )
        }
        if (backend.canUndoPlaylist) {
            cmds.unshift({ title: qsTr("Undo: %1 (Ctrl+Z)").arg(backend.undoLabel), subtitle: qsTr("Playlist Studio"), icon: "undo-2", shortcut: "Ctrl+Z", actionId: "undoPlaylist" })
        }
        for (let j = 0; j < cmds.length; ++j) {
            const cmd = cmds[j]
            const hay = (cmd.title + " " + cmd.subtitle + " " + cmd.shortcut).toLowerCase()
            if (q.length === 0 || hay.indexOf(q) >= 0) {
                out.push({
                    title: cmd.title,
                    subtitle: cmd.subtitle,
                    icon: cmd.icon,
                    shortcut: cmd.shortcut,
                    actionId: cmd.actionId,
                    payload: ""
                })
            }
        }

        // Visual Skins
        const skins = skin.availableSkins
        for (let s = 0; s < skins.length; ++s) {
            const sk = skins[s]
            const label = qsTr("Skin: %1").arg(sk.name)
            const sub = sk.id === skin.activeSkinId ? qsTr("Active skin") : (sk.subtitle || qsTr("Visual skin"))
            const hay = (label + " " + sk.id + " " + sub).toLowerCase()
            if (q.length === 0 || hay.indexOf(q) >= 0) {
                out.push({
                    title: label,
                    subtitle: sub,
                    icon: "layers",
                    shortcut: "",
                    actionId: "switchSkin",
                    payload: sk.id
                })
            }
        }

        if (q.length >= 2) {
            out.push({
                title: qsTr("Ask Bezz: \"%1\"").arg(query.trim()),
                subtitle: qsTr("Curate smart channel"),
                icon: "bot",
                shortcut: "Enter",
                actionId: "askBezz",
                payload: query.trim()
            })
        }

        items = out
        resultList.currentIndex = out.length > 0 ? 0 : -1
    }

    function runCurrent() {
        if (resultList.currentIndex < 0 || resultList.currentIndex >= items.length)
            return
        const chosen = items[resultList.currentIndex]
        root.close()
        root.executeAction(chosen.actionId, chosen.payload)
    }

    onOpened: {
        query = ""
        searchInput.text = ""
        rebuildItems()
        searchInput.focusInput()
    }

    background: GlassPanel {
        fillColor: theme.glassFillStrong
        borderColor: theme.glassBorder
        cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 14
    }

    contentItem: ColumnLayout {
        spacing: 0
        LayoutMirroring.enabled: root.rightToLeft
        LayoutMirroring.childrenInherit: true

        Item {
            Layout.fillWidth: true
            Layout.margins: Tokens.spaceMd
            implicitHeight: 40

            SearchField {
                id: searchInput
                anchors.fill: parent
                iconName: "command"
                placeholderText: qsTr("Jump to a channel or command...")
                onTextChanged: {
                    root.query = text
                    root.rebuildItems()
                }
                onAccepted: root.runCurrent()

                Keys.onDownPressed: {
                    if (resultList.count > 0)
                        resultList.currentIndex = (resultList.currentIndex + 1) % resultList.count
                }
                Keys.onUpPressed: {
                    if (resultList.count > 0)
                        resultList.currentIndex = resultList.currentIndex <= 0 ? resultList.count - 1 : resultList.currentIndex - 1
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: theme.hairline
        }

        ListView {
            id: resultList
            Layout.fillWidth: true
            implicitHeight: Math.min(Math.max(120, root.maxPaletteHeight - 72), Math.max(88, count * 46 + 16))
            clip: true
            topMargin: 8
            bottomMargin: 8
            leftMargin: 8
            rightMargin: 8
            spacing: 3
            model: root.items

            delegate: Rectangle {
                required property int index
                required property var modelData
                readonly property bool selected: resultList.currentIndex === index

                width: resultList.width - 16
                height: 44
                radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                color: selected ? theme.accentSoft : (rowMouse.containsMouse ? theme.surface2 : "transparent")
                border.width: selected ? 1 : 0
                border.color: theme.accentGlow

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onEntered: resultList.currentIndex = index
                    onClicked: {
                        resultList.currentIndex = index
                        root.runCurrent()
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: Tokens.spaceSm

                    Icon {
                        name: modelData.icon
                        size: 15
                        color: selected ? theme.accent : theme.secondaryText
                    }

                    Text {
                        text: modelData.title
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBody
                        font.weight: selected ? Font.DemiBold : Font.Normal
                        color: theme.foreground
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Text {
                        visible: root.width >= 440
                        Layout.maximumWidth: 130
                        text: modelData.subtitle
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: theme.mutedText
                        elide: Text.ElideRight
                    }

                    Rectangle {
                        visible: modelData.shortcut.length > 0
                        implicitWidth: scText.implicitWidth + 12
                        implicitHeight: 22
                        radius: 4
                        color: theme.surface2
                        border.width: 1
                        border.color: theme.hairline

                        Text {
                            id: scText
                            anchors.centerIn: parent
                            text: modelData.shortcut
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            color: theme.secondaryText
                        }
                    }
                }
            }
        }
    }
}
