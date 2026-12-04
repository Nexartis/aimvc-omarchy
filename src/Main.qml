import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtMultimedia

ApplicationWindow {
    id: win
    width: 1200
    height: 700
    minimumWidth: 760
    minimumHeight: 480
    visible: true
    title: "OmarchyTV"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    property bool guideVisible: true
    property bool muted: false
    property bool userPaused: false
    property int selectedIndex: 0

    readonly property bool dialogOpen: addDialog.opened || settingsDialog.opened || helpPopup.opened

    function tuneSelected() {
        if (channelList.count <= 0)
            return
        const idx = Math.max(0, Math.min(selectedIndex, channelList.count - 1))
        userPaused = false
        backend.tuneChannel(idx)
    }

    signal playPauseToggled()

    function togglePlayPause() {
        if (!backend.playbackRequested) {
            tuneSelected()
            return
        }
        win.userPaused = !win.userPaused
        win.playPauseToggled()
    }

    function toggleFullscreen() {
        if (win.visibility === Window.FullScreen) {
            win.showNormal()
        } else {
            win.showFullScreen()
        }
    }

    Connections {
        target: backend
        function onCurrentChannelChanged() {
            if (backend.currentIndex >= 0)
                win.selectedIndex = backend.currentIndex
        }
        function onChannelsChanged() {
            if (win.selectedIndex >= backend.channels.length)
                win.selectedIndex = Math.max(0, backend.channels.length - 1)
        }
    }

    // Keyboard shortcuts (disabled while a text input dialog is open).
    Shortcut {
        sequence: "Up"
        enabled: !win.dialogOpen
        onActivated: {
            if (win.guideVisible && channelList.count > 0) {
                win.selectedIndex = win.selectedIndex <= 0 ? channelList.count - 1 : win.selectedIndex - 1
            } else {
                backend.previousChannel()
            }
        }
    }
    Shortcut {
        sequence: "Down"
        enabled: !win.dialogOpen
        onActivated: {
            if (win.guideVisible && channelList.count > 0) {
                win.selectedIndex = (win.selectedIndex + 1) % channelList.count
            } else {
                backend.nextChannel()
            }
        }
    }
    Shortcut { sequence: "Return"; enabled: !win.dialogOpen; onActivated: win.tuneSelected() }
    Shortcut { sequence: "Space"; enabled: !win.dialogOpen; onActivated: win.togglePlayPause() }
    Shortcut { sequence: "PgUp"; enabled: !win.dialogOpen; onActivated: backend.previousChannel() }
    Shortcut { sequence: "PgDown"; enabled: !win.dialogOpen; onActivated: backend.nextChannel() }
    Shortcut { sequence: "G"; enabled: !win.dialogOpen; onActivated: win.guideVisible = !win.guideVisible }
    Shortcut { sequence: "F"; enabled: !win.dialogOpen; onActivated: win.toggleFullscreen() }
    Shortcut { sequence: "M"; enabled: !win.dialogOpen; onActivated: win.muted = !win.muted }
    Shortcut { sequence: "R"; enabled: !win.dialogOpen; onActivated: backend.reloadCurrent() }
    Shortcut { sequence: "A"; enabled: !win.dialogOpen; onActivated: addDialog.open() }
    Shortcut { sequence: "S"; enabled: !win.dialogOpen; onActivated: settingsDialog.open() }
    Shortcut { sequence: "?"; enabled: !addDialog.opened && !settingsDialog.opened; onActivated: helpPopup.opened ? helpPopup.close() : helpPopup.open() }
    Shortcut {
        sequence: "Escape"
        enabled: !win.dialogOpen
        onActivated: {
            if (win.visibility === Window.FullScreen)
                win.showNormal()
            else
                win.guideVisible = !win.guideVisible
        }
    }
    Shortcut { sequence: "Q"; enabled: !win.dialogOpen; onActivated: Qt.quit() }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // Left pane: Channel Guide sidebar (toggleable with G).
            Rectangle {
                id: sidebar
                objectName: "guideSidebar"
                visible: win.guideVisible
                Layout.preferredWidth: 330
                Layout.fillHeight: true
                color: theme.colors.lighter_background || theme.background

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Label {
                            text: "OmarchyTV"
                            font.pixelSize: 20
                            font.bold: true
                            color: theme.accent
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        ToolButton {
                            objectName: "addM3uButton"
                            text: "+"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Add M3U playlist")
                            Material.roundedScale: theme.radius
                            onClicked: addDialog.open()
                        }

                        ToolButton {
                            objectName: "settingsButton"
                            text: "⚙"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Channel settings")
                            Material.roundedScale: theme.radius
                            onClicked: settingsDialog.open()
                        }
                    }

                    Label {
                        objectName: "channelCountLabel"
                        Layout.fillWidth: true
                        text: qsTr("%Ln channels", "", backend.channels.length)
                        font.pixelSize: 12
                        color: theme.colors.dark_foreground || theme.foreground
                    }

                    ListView {
                        id: channelList
                        objectName: "channelList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        model: backend.channels
                        currentIndex: win.selectedIndex

                        delegate: Rectangle {
                            required property int index
                            required property var modelData
                            readonly property bool isSelected: index === win.selectedIndex
                            readonly property bool isPlaying: index === backend.currentIndex && backend.playbackRequested

                            width: channelList.width
                            height: 60
                            radius: Math.min(6, theme.radius)
                            color: isSelected
                                   ? (theme.colors.selection || theme.accent)
                                   : "transparent"
                            border.width: isPlaying ? 1 : 0
                            border.color: theme.accent

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 46
                                    Layout.preferredHeight: 22
                                    radius: Math.min(4, theme.radius)
                                    color: modelData.live ? theme.accent : (theme.colors.selection || theme.background)

                                    Label {
                                        anchors.centerIn: parent
                                        text: modelData.badge
                                        font.pixelSize: 10
                                        font.bold: true
                                        color: modelData.live ? theme.accentForeground : theme.foreground
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData.title
                                        font.pixelSize: 13
                                        font.bold: isPlaying || isSelected
                                        color: theme.foreground
                                        elide: Text.ElideRight
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData.subtitle
                                        font.pixelSize: 11
                                        color: theme.colors.dark_foreground || theme.foreground
                                        elide: Text.ElideRight
                                    }
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    win.selectedIndex = index
                                    win.tuneSelected()
                                }
                            }
                        }
                    }

                    Label {
                        visible: channelList.count === 0
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: qsTr("No channels enabled. Open settings or add an M3U playlist.")
                        color: theme.colors.dark_foreground || theme.foreground
                    }
                }
            }

            // Right pane: Video Stage + Bottom Transport Controls.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                Rectangle {
                    id: stage
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: "#000000"
                    clip: true

                    // Lazy-load QtMultimedia so the window opens in <500ms without probing GPU codecs up front.
                    Loader {
                        id: playerLoader
                        anchors.fill: parent
                        active: backend.playbackRequested
                        sourceComponent: Item {
                            id: playerHost

                            Connections {
                                target: win
                                function onPlayPauseToggled() {
                                    if (win.userPaused)
                                        mediaPlayer.pause()
                                    else
                                        mediaPlayer.play()
                                }
                            }

                            MediaPlayer {
                                id: mediaPlayer
                                source: backend.activeStreamUrl
                                audioOutput: AudioOutput {
                                    muted: win.muted
                                    volume: 1.0
                                }
                                videoOutput: videoOut
                                onSourceChanged: {
                                    if (source.toString().length > 0 && !win.userPaused)
                                        play()
                                }
                                onErrorOccurred: function(err, errString) {
                                    if (err !== MediaPlayer.NoError)
                                        backend.reportPlaybackError(errString)
                                }
                            }

                            VideoOutput {
                                id: videoOut
                                anchors.fill: parent
                                fillMode: VideoOutput.PreserveAspectFit
                            }
                        }
                    }

                    // Idle welcome card before first channel is tuned.
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(480, parent.width - 64)
                        spacing: 14
                        visible: !backend.playbackRequested

                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: "OmarchyTV"
                            font.pixelSize: 32
                            font.bold: true
                            color: theme.accent
                        }

                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            text: qsTr("Pick a channel from the guide or press Enter to start watching live.")
                            color: theme.foreground
                        }

                        Button {
                            objectName: "watchLiveButton"
                            Layout.alignment: Qt.AlignHCenter
                            highlighted: true
                            enabled: backend.channels.length > 0
                            Material.roundedScale: theme.radius
                            onClicked: win.tuneSelected()
                            contentItem: Label {
                                text: qsTr("Watch Live")
                                color: theme.accentForeground
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    // Connecting / buffering overlay.
                    Rectangle {
                        anchors.centerIn: parent
                        width: Math.min(360, parent.width - 48)
                        height: 84
                        radius: Math.min(8, theme.radius)
                        color: theme.background
                        opacity: 0.92
                        visible: backend.loading

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 6

                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: backend.statusText
                                font.pixelSize: 15
                                font.bold: true
                                color: theme.accent
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: backend.currentTitle
                                font.pixelSize: 12
                                color: theme.foreground
                            }
                        }
                    }

                    // Explicit error banner with retry action.
                    Rectangle {
                        anchors.centerIn: parent
                        width: Math.min(460, parent.width - 48)
                        height: errorCol.implicitHeight + 32
                        radius: Math.min(8, theme.radius)
                        color: theme.background
                        border.width: 1
                        border.color: theme.colors.red || theme.accent
                        visible: backend.errorText.length > 0 && !backend.loading

                        ColumnLayout {
                            id: errorCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Label {
                                Layout.fillWidth: true
                                text: backend.errorText
                                wrapMode: Text.Wrap
                                color: theme.colors.red || theme.foreground
                                font.bold: true
                            }

                            Button {
                                highlighted: true
                                Material.roundedScale: theme.radius
                                onClicked: backend.reloadCurrent()
                                contentItem: Label {
                                    text: qsTr("Retry")
                                    color: theme.accentForeground
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }
                }

                // Bottom transport & status bar.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 52
                    color: theme.colors.lighter_background || theme.background

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 8

                        ToolButton {
                            text: win.guideVisible ? "◧" : "☰"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Toggle channel guide")
                            Material.roundedScale: theme.radius
                            onClicked: win.guideVisible = !win.guideVisible
                        }

                        ToolButton {
                            text: "⏮"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Previous channel")
                            Material.roundedScale: theme.radius
                            onClicked: backend.previousChannel()
                        }

                        ToolButton {
                            text: win.userPaused || !backend.playbackRequested ? "▶" : "‖"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Play or pause")
                            Material.roundedScale: theme.radius
                            onClicked: win.togglePlayPause()
                        }

                        ToolButton {
                            text: "⏭"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Next channel")
                            Material.roundedScale: theme.radius
                            onClicked: backend.nextChannel()
                        }

                        Label {
                            Layout.fillWidth: true
                            text: backend.currentTitle.length > 0
                                  ? (backend.currentLive ? "● " + backend.currentTitle : backend.currentTitle)
                                  : qsTr("Ready")
                            color: backend.currentLive ? theme.accent : theme.foreground
                            font.bold: backend.currentTitle.length > 0
                            elide: Text.ElideRight
                        }

                        ToolButton {
                            text: win.muted ? "🔇" : "🔊"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Mute or unmute")
                            Material.roundedScale: theme.radius
                            onClicked: win.muted = !win.muted
                        }

                        ToolButton {
                            text: "↻"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Reload stream")
                            Material.roundedScale: theme.radius
                            onClicked: backend.reloadCurrent()
                        }

                        ToolButton {
                            text: "⛶"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Toggle fullscreen")
                            Material.roundedScale: theme.radius
                            onClicked: win.toggleFullscreen()
                        }

                        ToolButton {
                            text: "?"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Show or hide the shortcuts")
                            Material.roundedScale: theme.radius
                            onClicked: helpPopup.opened ? helpPopup.close() : helpPopup.open()
                        }
                    }
                }
            }
        }
    }

    // Add M3U Playlist dialog.
    Dialog {
        id: addDialog
        objectName: "addDialog"
        modal: true
        width: Math.min(460, win.width - 48)
        anchors.centerIn: parent
        title: qsTr("Add M3U playlist")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: {
            m3uField.text = ""
            m3uField.forceActiveFocus()
        }
        onAccepted: backend.addM3uPlaylist(m3uField.text)

        background: Rectangle {
            color: theme.background
            radius: Math.min(8, theme.radius)
            border.width: 1
            border.color: theme.colors.selection || theme.accent
        }

        contentItem: ColumnLayout {
            spacing: 12
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            TextField {
                id: m3uField
                Layout.fillWidth: true
                placeholderText: qsTr("https://example.com/channels.m3u8 or file path")
                onAccepted: addDialog.accept()
            }
        }
    }

    // Channel Settings dialog.
    Dialog {
        id: settingsDialog
        objectName: "settingsDialog"
        modal: true
        width: Math.min(480, win.width - 48)
        anchors.centerIn: parent
        title: qsTr("Channel settings")
        standardButtons: Dialog.Close
        onOpened: originField.text = backend.mvcOrigin
        onClosed: {
            if (originField.text !== backend.mvcOrigin)
                backend.mvcOrigin = originField.text
        }

        background: Rectangle {
            color: theme.background
            radius: Math.min(8, theme.radius)
            border.width: 1
            border.color: theme.colors.selection || theme.accent
        }

        contentItem: ColumnLayout {
            spacing: 14
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Switch {
                objectName: "mvcToggle"
                text: qsTr("Enable The AI Music Video Channel")
                checked: backend.musicVideoChannelEnabled
                onToggled: backend.musicVideoChannelEnabled = checked
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Label {
                    text: qsTr("Session origin override")
                    font.pixelSize: 12
                    color: theme.foreground
                    opacity: 0.72
                }

                TextField {
                    id: originField
                    Layout.fillWidth: true
                    placeholderText: "https://www.musicvideochannel.ai"
                    onEditingFinished: backend.mvcOrigin = text
                }
            }

            Button {
                visible: backend.customPlaylistCount > 0
                Material.roundedScale: theme.radius
                onClicked: backend.clearCustomPlaylists()
                contentItem: Label {
                    text: qsTr("Clear custom M3U playlists")
                    color: theme.foreground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }

    // Keyboard shortcuts popup.
    Popup {
        id: helpPopup
        objectName: "help"
        modal: true
        focus: true
        anchors.centerIn: parent
        padding: 20

        background: Rectangle {
            color: theme.background
            radius: Math.min(8, theme.radius)
            border.width: 1
            border.color: theme.accent
        }

        contentItem: ColumnLayout {
            implicitWidth: 340
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 16
                font.bold: true
                color: theme.accent
            }
            Label { text: "↑ / ↓   " + qsTr("Move in guide or switch channel"); color: theme.foreground }
            Label { text: "Enter   " + qsTr("Watch selected channel"); color: theme.foreground }
            Label { text: "Space   " + qsTr("Play or pause"); color: theme.foreground }
            Label { text: "PgUp/Dn " + qsTr("Previous / next channel"); color: theme.foreground }
            Label { text: "G       " + qsTr("Toggle channel guide"); color: theme.foreground }
            Label { text: "F       " + qsTr("Toggle fullscreen"); color: theme.foreground }
            Label { text: "M       " + qsTr("Mute or unmute"); color: theme.foreground }
            Label { text: "R       " + qsTr("Reload stream"); color: theme.foreground }
            Label { text: "A / S   " + qsTr("Add M3U / Settings"); color: theme.foreground }
            Label { text: "? / Q   " + qsTr("Shortcuts / Quit"); color: theme.foreground }
        }
    }
}
