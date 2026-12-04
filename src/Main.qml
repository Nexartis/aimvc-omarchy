import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import QtQuick.Window
import OmarchyUI
import "views"

Basic.ApplicationWindow {
    id: win
    width: 1180
    height: 700
    minimumWidth: miniMode ? 360 : 680
    minimumHeight: miniMode ? 202 : 440
    visible: true
    title: backend.currentTitle.length > 0 ? (backend.currentTitle + " — OmarchyTV") : "OmarchyTV"
    color: theme.canvas
    flags: miniMode ? (Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint) : Qt.Window

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    property bool drawerOpen: false
    property bool bezzOpen: false
    property bool statsOpen: false
    property bool miniMode: false
    property bool hudActive: true
    property int savedWidth: 1180
    property int savedHeight: 700

    readonly property bool modalOpen: addSheet.opened || settingsSheet.opened || helpSheet.opened || commandPalette.opened || bezzConsentSheet.opened
    readonly property bool typing: modalOpen || drawer.searchFocused || bezzRail.inputFocused
    readonly property bool shouldShowHud: {
        if (modalOpen)
            return false
        if (!backend.playbackRequested)
            return false
        if (drawerOpen || bezzOpen || !backend.autoHideHud)
            return true
        return hudActive
    }

    function pokeHud() {
        hudActive = true
        if (backend.playbackRequested && backend.autoHideHud)
            hudHideTimer.restart()
    }

    function toggleFullscreen() {
        if (miniMode)
            toggleMiniMode()
        if (win.visibility === Window.FullScreen)
            win.showNormal()
        else
            win.showFullScreen()
        pokeHud()
    }

    function toggleMiniMode() {
        if (win.visibility === Window.FullScreen)
            win.showNormal()
        if (!miniMode) {
            savedWidth = win.width
            savedHeight = win.height
            drawerOpen = false
            bezzOpen = false
            statsOpen = false
            miniMode = true
            win.width = 420
            win.height = 236
            backend.showToast(qsTr("Mini player enabled (press P to restore)"))
        } else {
            miniMode = false
            win.width = Math.max(680, savedWidth)
            win.height = Math.max(440, savedHeight)
        }
        pokeHud()
    }

    function watchFirst() {
        if (backend.totalChannelCount > 0) {
            backend.tuneChannel(0)
            pokeHud()
        }
    }

    function togglePlayPause() {
        if (!backend.playbackRequested) {
            watchFirst()
            return
        }
        stage.togglePlayPauseSignal()
        pokeHud()
    }

    function runPaletteAction(actionId, payload) {
        if (actionId === "tune") {
            backend.tuneChannel(parseInt(payload, 10))
            drawerOpen = false
        } else if (actionId === "guide") {
            drawerOpen = !drawerOpen
        } else if (actionId === "bezz") {
            bezzOpen = !bezzOpen
            if (bezzOpen)
                bezzRail.focusPrompt()
        } else if (actionId === "bezzGrant") {
            bezzConsentSheet.open()
        } else if (actionId === "askBezz") {
            bezzOpen = true
            bezzRail.focusPrompt()
            bezz.sendMessage(payload)
        } else if (actionId === "ambient") {
            backend.ambientMode = !backend.ambientMode
        } else if (actionId === "stats") {
            statsOpen = !statsOpen
        } else if (actionId === "mini") {
            toggleMiniMode()
        } else if (actionId === "fullscreen") {
            toggleFullscreen()
        } else if (actionId === "reload") {
            backend.reloadCurrent()
        } else if (actionId === "addM3u") {
            addSheet.open()
        } else if (actionId === "settings") {
            settingsSheet.open()
        } else if (actionId === "shortcuts") {
            helpSheet.open()
        }
        pokeHud()
    }

    Timer {
        id: hudHideTimer
        interval: 2800
        onTriggered: {
            if (backend.playbackRequested && backend.autoHideHud && !win.drawerOpen && !win.modalOpen)
                win.hudActive = false
        }
    }

    // Global pointer tracking for auto-hiding HUD + blank cursor during cinema playback.
    HoverHandler {
        id: windowHover
        onPointChanged: win.pokeHud()
        cursorShape: (backend.playbackRequested && !win.shouldShowHud && !win.modalOpen)
                         ? Qt.BlankCursor : Qt.ArrowCursor
    }

    // Keyboard shortcuts (single-key disabled while typing in search or dialogs).
    Shortcut { sequence: "Ctrl+K"; onActivated: commandPalette.opened ? commandPalette.close() : commandPalette.open() }
    Shortcut { sequence: "Ctrl+J"; onActivated: { win.bezzOpen = !win.bezzOpen; if (win.bezzOpen) bezzRail.focusPrompt(); win.pokeHud() } }
    Shortcut { sequence: "Shift+J"; enabled: !win.typing; onActivated: bezzConsentSheet.open() }
    Shortcut { sequence: "J"; enabled: !win.typing; onActivated: { win.bezzOpen = !win.bezzOpen; if (win.bezzOpen) bezzRail.focusPrompt(); win.pokeHud() } }
    Shortcut { sequence: "Shift+N"; enabled: !win.typing; onActivated: backend.skipSmartTrack() }
    Shortcut { sequence: "/"; enabled: !win.typing; onActivated: { win.drawerOpen = true; drawer.focusSearch() } }
    Shortcut { sequence: "G"; enabled: !win.typing; onActivated: { win.drawerOpen = !win.drawerOpen; win.pokeHud() } }
    Shortcut { sequence: "B"; enabled: !win.typing; onActivated: backend.ambientMode = !backend.ambientMode }
    Shortcut { sequence: "I"; enabled: !win.typing; onActivated: { win.statsOpen = !win.statsOpen; win.pokeHud() } }
    Shortcut { sequence: "P"; enabled: !win.typing; onActivated: win.toggleMiniMode() }
    Shortcut { sequence: "F"; enabled: !win.typing; onActivated: win.toggleFullscreen() }
    Shortcut { sequence: "M"; enabled: !win.typing; onActivated: { backend.muted = !backend.muted; win.pokeHud() } }
    Shortcut { sequence: "R"; enabled: !win.typing; onActivated: backend.reloadCurrent() }
    Shortcut { sequence: "A"; enabled: !win.typing; onActivated: addSheet.open() }
    Shortcut { sequence: "S"; enabled: !win.typing; onActivated: settingsSheet.open() }
    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: helpSheet.opened ? helpSheet.close() : helpSheet.open() }
    Shortcut { sequence: "Space"; enabled: !win.typing; onActivated: win.togglePlayPause() }
    Shortcut {
        sequence: "Return"
        enabled: !win.typing && backend.totalChannelCount > 0
        onActivated: {
            if (backend.currentIndex < 0)
                backend.tuneChannel(0)
            else
                backend.tuneChannel(backend.currentIndex)
            win.drawerOpen = false
            win.pokeHud()
        }
    }
    Shortcut { sequence: "Up"; enabled: !win.typing; onActivated: { backend.previousChannel(); win.pokeHud() } }
    Shortcut { sequence: "Down"; enabled: !win.typing; onActivated: { backend.nextChannel(); win.pokeHud() } }
    Shortcut { sequence: "PgUp"; enabled: !win.typing; onActivated: { backend.previousChannel(); win.pokeHud() } }
    Shortcut { sequence: "PgDown"; enabled: !win.typing; onActivated: { backend.nextChannel(); win.pokeHud() } }
    Shortcut {
        sequence: "Escape"
        enabled: true
        onActivated: {
            if (commandPalette.opened)
                commandPalette.close()
            else if (bezzConsentSheet.opened)
                bezzConsentSheet.close()
            else if (helpSheet.opened)
                helpSheet.close()
            else if (settingsSheet.opened)
                settingsSheet.close()
            else if (addSheet.opened)
                addSheet.close()
            else if (win.bezzOpen)
                win.bezzOpen = false
            else if (win.drawerOpen)
                win.drawerOpen = false
            else if (win.miniMode)
                win.toggleMiniMode()
            else if (win.visibility === Window.FullScreen)
                win.showNormal()
        }
    }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: Qt.quit() }

    // 1. Full-bleed cinema playback stage & idle landing hero.
    CinemaStage {
        id: stage
        anchors.fill: parent
        rightToLeft: win.rightToLeft
        miniMode: win.miniMode
        onWatchFirstRequested: win.watchFirst()
        onOpenGuideRequested: { win.drawerOpen = true; win.pokeHud() }
        onOpenBezzRequested: { win.bezzOpen = true; bezzRail.focusPrompt(); win.pokeHud() }
        onOpenCommandPaletteRequested: commandPalette.open()
        onOpenSettingsRequested: settingsSheet.open()
        onTuneIndexRequested: function(idx) {
            backend.tuneChannel(idx)
            win.pokeHud()
        }
        onStageClicked: {
            if (win.drawerOpen)
                win.drawerOpen = false
            else
                win.hudActive = !win.hudActive
            if (win.hudActive && backend.autoHideHud)
                hudHideTimer.restart()
        }
        onStageDoubleClicked: win.toggleFullscreen()
    }

    // 2. Auto-hiding floating glass HUD (only shown while watching).
    FloatingHud {
        id: hud
        anchors.fill: parent
        backdropSource: stage
        hudVisible: win.shouldShowHud
        isPlaying: stage.isPlaying
        drawerOpen: win.drawerOpen
        bezzOpen: win.bezzOpen
        statsOpen: win.statsOpen
        miniMode: win.miniMode
        fullscreen: win.visibility === Window.FullScreen
        rightToLeft: win.rightToLeft
        onToggleGuideRequested: { win.drawerOpen = !win.drawerOpen; win.pokeHud() }
        onToggleBezzRequested: { win.bezzOpen = !win.bezzOpen; if (win.bezzOpen) bezzRail.focusPrompt(); win.pokeHud() }
        onTogglePlayPauseRequested: win.togglePlayPause()
        onToggleStatsRequested: { win.statsOpen = !win.statsOpen; win.pokeHud() }
        onToggleMiniModeRequested: win.toggleMiniMode()
        onToggleFullscreenRequested: win.toggleFullscreen()
        onOpenCommandPaletteRequested: commandPalette.open()
        onOpenSettingsRequested: settingsSheet.open()
        onOpenShortcutsRequested: helpSheet.open()
    }

    // 3. Minimal top-right action strip on idle landing hero.
    GlassPanel {
        visible: !backend.playbackRequested && !win.miniMode && !win.drawerOpen && !win.bezzOpen
        anchors.top: parent.top
        anchors.right: win.rightToLeft ? undefined : parent.right
        anchors.left: win.rightToLeft ? parent.left : undefined
        anchors.margins: 18
        implicitWidth: idleActions.implicitWidth + 12
        implicitHeight: 42
        cornerRadius: theme.radius > 0 ? Math.min(theme.radius, 21) : 10

        RowLayout {
            id: idleActions
            anchors.centerIn: parent
            spacing: 2

            IconButton {
                iconName: "bot"
                iconSize: 15
                buttonSize: 32
                circular: true
                active: win.bezzOpen
                tooltip: qsTr("Ask Bezz curator (J)")
                onClicked: { win.bezzOpen = !win.bezzOpen; if (win.bezzOpen) bezzRail.focusPrompt() }
            }
            IconButton {
                iconName: "sparkles"
                iconSize: 15
                buttonSize: 32
                circular: true
                active: backend.ambientMode
                tooltip: qsTr("Ambient glow (B)")
                onClicked: backend.ambientMode = !backend.ambientMode
            }
            IconButton {
                iconName: "plus"
                iconSize: 15
                buttonSize: 32
                circular: true
                tooltip: qsTr("Add M3U playlist (A)")
                onClicked: addSheet.open()
            }
            IconButton {
                iconName: "settings"
                iconSize: 15
                buttonSize: 32
                circular: true
                tooltip: qsTr("Channel settings (S)")
                onClicked: settingsSheet.open()
            }
            IconButton {
                iconName: "keyboard"
                iconSize: 15
                buttonSize: 32
                circular: true
                tooltip: qsTr("Keyboard shortcuts (?)")
                onClicked: helpSheet.open()
            }
        }
    }

    // 4. Slide-over frosted glass channel guide.
    ChannelDrawer {
        id: drawer
        backdropSource: stage
        open: win.drawerOpen && !win.miniMode
        rightToLeft: win.rightToLeft
        onCloseRequested: win.drawerOpen = false
        onOpenAddPlaylistRequested: addSheet.open()
        onOpenSettingsRequested: settingsSheet.open()
        onChannelSelected: function(sourceIndex) {
            backend.tuneChannel(sourceIndex)
            win.drawerOpen = false
            win.pokeHud()
        }
    }

    // 5. Bezz Omarchy Agent OS Co-Drive Rail (right slide-over).
    BezzRail {
        id: bezzRail
        objectName: "bezzRail"
        backdropSource: stage
        open: win.bezzOpen && !win.miniMode
        rightToLeft: win.rightToLeft
        onCloseRequested: win.bezzOpen = false
        onOpenConsentRequested: bezzConsentSheet.open()
    }

    // 6. Monospace "Stats for Nerds" telemetry HUD.
    StatsOverlay {
        id: statsOverlay
        objectName: "statsOverlay"
        backdropSource: stage
        shown: win.statsOpen && !win.miniMode && !win.bezzOpen
        anchors.top: parent.top
        anchors.right: win.rightToLeft ? undefined : parent.right
        anchors.left: win.rightToLeft ? parent.left : undefined
        anchors.topMargin: 72
        anchors.rightMargin: 18
        anchors.leftMargin: 18
    }

    // 6. Floating non-blocking status toasts.
    ToastOverlay {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 18
        message: backend.toastText
        kind: backend.toastKind
        sequence: backend.toastSeq
    }

    // 7. Command Palette (Ctrl+K).
    CommandPalette {
        id: commandPalette
        objectName: "commandPalette"
        rightToLeft: win.rightToLeft
        onExecuteAction: function(actionId, payload) { win.runPaletteAction(actionId, payload) }
    }

    // 7b. Bezz OS Agent Permission Grant Sheet.
    BezzConsentSheet {
        id: bezzConsentSheet
        objectName: "bezzConsentSheet"
        rightToLeft: win.rightToLeft
    }

    // 8. Add M3U Playlist ModalSheet (A).
    ModalSheet {
        id: addSheet
        objectName: "addDialog"
        title: qsTr("Add M3U playlist")
        subtitle: qsTr("Load channels from an HTTP(S) URL or local .m3u/.m3u8 file")
        iconName: "plus"
        sheetWidth: 480
        rightToLeft: win.rightToLeft
        onOpened: {
            m3uInput.text = ""
            m3uInput.focusInput()
        }

        SearchField {
            id: m3uInput
            Layout.fillWidth: true
            iconName: "radio"
            placeholderText: qsTr("https://example.com/channels.m3u8 or file path")
            onAccepted: {
                backend.addM3uPlaylist(m3uInput.text)
                addSheet.close()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Tokens.spaceSm
            spacing: Tokens.spaceSm

            Item { Layout.fillWidth: true }

            ActionButton {
                variant: "ghost"
                text: qsTr("Cancel")
                onClicked: addSheet.close()
            }

            ActionButton {
                variant: "primary"
                iconName: "plus"
                text: qsTr("Add playlist")
                enabled: m3uInput.text.trim().length > 0
                onClicked: {
                    backend.addM3uPlaylist(m3uInput.text)
                    addSheet.close()
                }
            }
        }
    }

    // 9. Channel Settings ModalSheet (S).
    ModalSheet {
        id: settingsSheet
        objectName: "settingsDialog"
        title: qsTr("Channel settings")
        subtitle: qsTr("Playback preferences and broadcaster session configuration")
        iconName: "settings"
        sheetWidth: 500
        rightToLeft: win.rightToLeft
        onOpened: originInput.text = backend.mvcOrigin
        onClosed: {
            if (originInput.text !== backend.mvcOrigin)
                backend.mvcOrigin = originInput.text
        }

        ToggleRow {
            objectName: "mvcToggle"
            Layout.fillWidth: true
            title: qsTr("Enable The AI Music Video Channel")
            description: qsTr("24/7 live HLS channel via stateless OmarchyTV partner door")
            checked: backend.musicVideoChannelEnabled
            onToggled: function(val) { backend.musicVideoChannelEnabled = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("Ambient cinema glow")
            description: qsTr("Softly bleed video edge colors into the canvas backdrop")
            checked: backend.ambientMode
            onToggled: function(val) { backend.ambientMode = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("Auto-hide playback controls")
            description: qsTr("Fade floating HUD and cursor away after inactivity")
            checked: backend.autoHideHud
            onToggled: function(val) { backend.autoHideHud = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("YouTube connector (yt-dlp)")
            description: qsTr("Allow Bezz to search YouTube and resolve streams just-in-time")
            checked: bezz.youtubeEnabled
            onToggled: function(val) { bezz.youtubeEnabled = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("Internet Archive open cinema connector")
            description: qsTr("Allow Bezz to curate public-domain films and concerts from archive.org")
            checked: bezz.archiveEnabled
            onToggled: function(val) { bezz.archiveEnabled = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("Local media library connector")
            description: qsTr("Allow Bezz to scan ~/Videos for local films and clips")
            checked: bezz.localMediaEnabled
            onToggled: function(val) { bezz.localMediaEnabled = val }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: theme.hairline
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Text {
                text: qsTr("Session origin override")
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontBodySmall
                font.weight: Font.Medium
                color: theme.secondaryText
            }

            SearchField {
                id: originInput
                Layout.fillWidth: true
                iconName: "radio"
                placeholderText: "https://www.musicvideochannel.ai"
                onEditingFinished: backend.mvcOrigin = text
                onAccepted: backend.mvcOrigin = text
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Tokens.spaceXs
            spacing: Tokens.spaceSm

            ActionButton {
                visible: backend.customPlaylistCount > 0
                variant: "danger"
                iconName: "trash"
                text: qsTr("Clear custom M3U playlists")
                onClicked: backend.clearCustomPlaylists()
            }

            Item { Layout.fillWidth: true }

            ActionButton {
                variant: "primary"
                text: qsTr("Done")
                onClicked: settingsSheet.close()
            }
        }
    }

    // 10. Keyboard Shortcuts ModalSheet (?).
    ModalSheet {
        id: helpSheet
        objectName: "help"
        title: qsTr("Keyboard shortcuts")
        subtitle: qsTr("Every control is reachable without lifting your hands")
        iconName: "keyboard"
        sheetWidth: 520
        rightToLeft: win.rightToLeft

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: Tokens.spaceLg
            rowSpacing: Tokens.spaceSm

            Repeater {
                model: [
                    { key: "Enter", desc: qsTr("Watch selected channel") },
                    { key: "Space", desc: qsTr("Play or pause") },
                    { key: "↑ / ↓", desc: qsTr("Previous / next channel") },
                    { key: "G", desc: qsTr("Toggle channel guide") },
                    { key: "J", desc: qsTr("Ask Bezz AI curator") },
                    { key: "Ctrl+K", desc: qsTr("Command palette") },
                    { key: "Shift+N", desc: qsTr("Next smart track") },
                    { key: "/", desc: qsTr("Filter channels") },
                    { key: "F", desc: qsTr("Toggle fullscreen") },
                    { key: "P", desc: qsTr("Toggle mini player") },
                    { key: "B", desc: qsTr("Toggle ambient glow") },
                    { key: "I", desc: qsTr("Toggle stream telemetry") },
                    { key: "M", desc: qsTr("Mute or unmute") },
                    { key: "R", desc: qsTr("Reload stream") },
                    { key: "A / S", desc: qsTr("Add M3U / Settings") },
                    { key: "? / Q", desc: qsTr("Shortcuts / Quit") }
                ]

                RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Tokens.spaceSm

                    Rectangle {
                        implicitWidth: Math.max(54, kText.implicitWidth + 14)
                        implicitHeight: 24
                        radius: 5
                        color: theme.surface2
                        border.width: 1
                        border.color: theme.hairline

                        Text {
                            id: kText
                            anchors.centerIn: parent
                            text: modelData.key
                            font.family: Tokens.monoFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            color: theme.accent
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: modelData.desc
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBodySmall
                        color: theme.secondaryText
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
