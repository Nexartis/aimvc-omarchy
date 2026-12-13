import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import QtQuick.Window
import OmarchyUI
import "views"

Basic.ApplicationWindow {
    id: win
    width: 1280
    height: 760
    minimumWidth: compactShell ? 260 : 440
    minimumHeight: compactShell ? 146 : 340
    visible: true
    title: backend.currentTitle.length > 0
           ? (backend.currentTitle + " — AI Music Video Channel")
           : "AI Music Video Channel"
    color: theme.chassis
    flags: Qt.Window

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool compactShell: desktopWin.compactShell
    readonly property bool isFullscreen: win.visibility === Window.FullScreen
    readonly property bool singleDrawerMode: width < 900
    readonly property real responsiveScale: Math.max(0.86, Math.min(1.25, Math.min(width / 1280.0, height / 760.0)))

    Binding {
        target: Tokens
        property: "uiScale"
        value: Math.max(0.76, Math.min(1.55, win.responsiveScale * backend.uiZoom))
    }

    property bool drawerOpen: false
    property bool bezzOpen: false
    property bool statsOpen: false
    property bool miniMode: false
    property bool zenMode: false
    property bool ambientHomeActive: false
    property bool inspectorOpen: true
    property string activeInspectorPane: "epg" // "epg" | "ecosystem" | "lineup"
    property bool hudActive: true

    // Direction 1 Zero-Scroll Desktop Broadcast Appliance shell geometry.
    readonly property bool deckShellVisible: !win.isFullscreen && !win.compactShell && !win.zenMode
    readonly property bool inspectorDocked: win.deckShellVisible && win.inspectorOpen && !win.bezzOpen && win.width >= 960
    readonly property real leftRailW: win.deckShellVisible ? Tokens.px(52) : 0
    readonly property real rightInspectorW: win.inspectorDocked ? Math.min(Tokens.px(396), Math.round(win.width * 0.34)) : 0
    readonly property real rightSideW: win.bezzTiledRight ? win.bezzReserveW : win.rightInspectorW
    readonly property real centerPad: win.deckShellVisible ? 14 : 0
    readonly property real topBarH: win.deckShellVisible ? Tokens.px(34) : 0
    readonly property real controlDeckH: win.deckShellVisible ? Tokens.px(54) : 0
    readonly property real centerGap: win.deckShellVisible ? 12 : 0

    onInspectorDockedChanged: backend.setDiscoveryPanelOpen(win.inspectorDocked)
    Component.onCompleted: backend.setDiscoveryPanelOpen(win.inspectorDocked)
    property bool stagePointerSeen: false
    property bool zapOsdVisible: false
    property bool volOsdVisible: false
    property bool seekOsdVisible: false
    property string seekOsdText: ""
    property int savedWidth: 1180
    property int savedHeight: 700
    property real bezzPreferredWidth: 388

    // Reactive non-overlapping Bezz tiling geometry:
    // - Wide screens (>= 760px): horizontal split (Video Stage left | Bezz right, draggable divider)
    // - Narrow / portrait tiles (< 760px): vertical split (Video Stage top | Bezz bottom)
    // Zero overlay collision with the floating video player at every aspect ratio!
    readonly property bool bezzActive: win.bezzOpen && !win.compactShell
    readonly property bool bezzTiledRight: bezzActive && !win.isFullscreen && win.width >= 760
    readonly property bool bezzTiledBottom: bezzActive && !win.isFullscreen && win.width < 760
    readonly property real bezzReserveW: bezzTiledRight
                                         ? Math.round(Math.max(300, Math.min(Tokens.px(win.bezzPreferredWidth), win.width * 0.44)))
                                         : 0
    readonly property real bezzReserveH: bezzTiledBottom
                                         ? Math.round(Math.max(0, Math.min(win.height - 160,
                                                                           Math.max(180, Math.min(win.height * 0.50,
                                                                                                  win.height - Math.max(180, Math.round(win.width * 9.0 / 16.0)))))))
                                         : 0

    onIsFullscreenChanged: {
        if (!isFullscreen)
            zenMode = false
    }

    onDrawerOpenChanged: {
        if (drawerOpen && singleDrawerMode)
            bezzOpen = false
    }
    onBezzOpenChanged: {
        if (bezzOpen) {
            bezz.ensureAgentReady()
            if (singleDrawerMode)
                drawerOpen = false
        }
    }
    onSingleDrawerModeChanged: {
        if (singleDrawerMode && drawerOpen && bezzOpen)
            drawerOpen = false
    }

    readonly property bool modalOpen: addSheet.opened || settingsSheet.opened || helpSheet.opened
                                      || commandPalette.opened || bezzConsentSheet.opened
                                      || playlistEditorSheet.opened || sharePlaylistSheet.opened
                                      || importPlaylistSheet.opened || enrollSheet.opened
                                      || castSheet.opened || shareVideoSheet.opened
    readonly property bool typing: modalOpen || drawer.searchFocused || bezzRail.inputFocused || inspectorPanel.searchFocused
    readonly property bool shouldShowHud: {
        if (modalOpen)
            return false
        if (win.deckShellVisible)
            return false
        if (!backend.playbackRequested || compactShell)
            return false
        if (backend.homeMode && !isFullscreen)
            return false
        if (zenMode)
            return false
        if (drawerOpen)
            return true
        if (!stage.isPlaying && stage.mainVideoReady && !backend.loading)
            return true
        return !backend.autoHideHud
               || ((stageHover.hovered || stagePointerSeen || hud.controlsHovered)
                   && (hudActive || hud.controlsHovered))
    }

    function ensureExpandedShell() {
        if (desktopWin.compactShell)
            toggleCompactShell()
    }

    function returnHome() {
        zenMode = false
        drawerOpen = false
        bezzOpen = false
        statsOpen = false
        if (win.visibility === Window.FullScreen)
            win.showNormal()
        if (desktopWin.compactShell)
            toggleCompactShell()
        backend.returnHome()
    }

    function toggleCompactShell() {
        if (!desktopWin.compactShell) {
            if (!backend.playbackRequested)
                return
            const wasFullscreen = (win.visibility === Window.FullScreen)
            // Capture the active video rect BEFORE closing Bezz (which triggers a 250ms animation).
            const collapseX = wasFullscreen ? Math.round(win.width * 0.25) : (stageFrame.x + (stage.videoInHome ? stage.tvX : 0))
            const collapseY = wasFullscreen ? Math.round(win.height * 0.25) : (stageFrame.y + (stage.videoInHome ? stage.tvY : 0))
            const collapseW = wasFullscreen ? Math.min(640, Math.max(360, Math.round(win.width * 0.45))) : (stage.videoInHome ? stage.tvW : stageFrame.width)
            const collapseH = wasFullscreen ? Math.round(collapseW * 9.0 / 16.0) : (stage.videoInHome ? stage.tvH : stageFrame.height)
            if (wasFullscreen)
                win.showNormal()
            zenMode = false
            drawerOpen = false
            bezzOpen = false
            statsOpen = false
            backend.returnHome()
            desktopWin.collapseToPlayer(win, collapseX, collapseY, collapseW, collapseH)
        } else {
            if (win.visibility === Window.FullScreen)
                win.showNormal()
            const expSz = desktopWin.contextualExpandedSize(win.width, win.height)
            const tv = stage.computeTvRect(expSz.width, expSz.height)
            backend.returnHome()
            desktopWin.expandFromPlayer(win, tv.x, tv.y)
        }
        pokeHud()
    }

    function toggleZenMode() {
        if (desktopWin.compactShell) {
            toggleCompactShell()
            return
        }
        if (!backend.playbackRequested)
            return
        if (!isFullscreen && backend.homeMode) {
            toggleCompactShell()
            return
        }
        zenMode = !zenMode
        if (zenMode) {
            drawerOpen = false
            bezzOpen = false
            statsOpen = false
            hudActive = true
            hudHideTimer.restart()
        } else {
            pokeHud()
        }
    }

    function pokeHud() {
        hudActive = true
        if (backend.playbackRequested && (isFullscreen || !backend.homeMode) && backend.autoHideHud)
            hudHideTimer.restart()
    }

    function toggleFullscreen() {
        if (win.visibility === Window.FullScreen) {
            win.showNormal()
            zenMode = false
        } else {
            if (desktopWin.compactShell)
                desktopWin.exitCompactForFullscreen(win)
            else
                desktopWin.cancelPendingDispatch()
            drawerOpen = false
            bezzOpen = false
            win.showFullScreen()
        }
        stagePointerSeen = true
        pokeHud()
    }

    function toggleMiniMode() {
        toggleCompactShell()
    }

    function playThemeDefault() {
        backend.tuneSkinDefault(skin.defaultChannelId, skin.defaultItemId, skin.defaultTitle,
                                skin.defaultCreator, skin.defaultSourceUri, skin.defaultConnector,
                                skin.defaultDurationSec)
        pokeHud()
    }

    function watchFirst() {
        playThemeDefault()
    }

    function nudgePlayerVolume(delta) {
        backend.adjustVolume(delta)
        win.volOsdVisible = true
        volOsdTimer.restart()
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
        } else if (actionId === "bezzSurprise") {
            bezzOpen = true
            bezz.surpriseMe()
        } else if (actionId === "bezzGrant") {
            bezzConsentSheet.open()
        } else if (actionId === "enroll") {
            enrollSheet.open()
        } else if (actionId === "resetVolume") {
            backend.resetVolumeUnity()
            win.volOsdVisible = true
            volOsdTimer.restart()
        } else if (actionId === "restoreDefaults") {
            backend.restoreDefaultSmartChannels()
        } else if (actionId === "syncLocalStudio") {
            backend.syncLocalStudioPlaylists(false)
        } else if (actionId === "cast") {
            castSheet.open()
        } else if (actionId === "shareVideo") {
            shareVideoSheet.open()
        } else if (actionId === "askBezz") {
            bezzOpen = true
            bezzRail.focusPrompt()
            bezz.sendMessage(payload)
        } else if (actionId === "newPlaylist") {
            const newId = backend.createPlaylist(qsTr("My Playlist"))
            if (newId.length > 0 && backend.openPlaylistEditor(newId))
                playlistEditorSheet.open()
        } else if (actionId === "editActivePlaylist") {
            if (backend.currentIsSmart && backend.openPlaylistEditor(backend.currentChannelId))
                playlistEditorSheet.open()
        } else if (actionId === "shareActivePlaylist") {
            if (backend.currentIsSmart)
                sharePlaylistSheet.openForChannel(backend.currentChannelId)
        } else if (actionId === "undoPlaylist") {
            backend.undoLastPlaylistChange()
        } else if (actionId === "ambient") {
            backend.ambientMode = !backend.ambientMode
        } else if (actionId === "stats") {
            statsOpen = !statsOpen
        } else if (actionId === "mini") {
            toggleMiniMode()
        } else if (actionId === "fullscreen") {
            toggleFullscreen()
        } else if (actionId === "fillScreen") {
            backend.fillScreen = !backend.fillScreen
        } else if (actionId === "home") {
            returnHome()
        } else if (actionId === "zenMode") {
            toggleZenMode()
        } else if (actionId === "reload") {
            backend.reloadCurrent()
        } else if (actionId === "addM3u") {
            addSheet.open()
        } else if (actionId === "settings") {
            settingsSheet.open()
        } else if (actionId === "shortcuts") {
            helpSheet.open()
        } else if (actionId === "switchSkin") {
            if (skin.setActiveSkinId(payload)) {
                backend.showToast(qsTr("Skin: %1").arg(skin.activeSkinName), "success")
                win.playThemeDefault()
            }
        }
        pokeHud()
    }

    Timer {
        id: hudHideTimer
        interval: 2800
        onTriggered: {
            if (backend.playbackRequested && (win.isFullscreen || !backend.homeMode) && backend.autoHideHud
                    && !win.drawerOpen && !win.modalOpen && !hud.controlsHovered && !zenPillHover.hovered)
                win.hudActive = false
        }
    }

    // Stage-bounded pointer tracking for Fullscreen / Cinema HUD (sits below HUD at z: 5 so it
    // never overrides interactive button/input cursors, and keeps cursor visible in Zen mode).
    Item {
        id: stageHoverOverlay
        x: stageFrame.x
        y: stageFrame.y
        width: stageFrame.width
        height: stageFrame.height
        z: 5
        visible: backend.playbackRequested && !win.compactShell && (win.isFullscreen || !backend.homeMode) && !win.modalOpen

        HoverHandler {
            id: stageHover
            blocking: false
            enabled: parent.visible
            onHoveredChanged: {
                win.stagePointerSeen = hovered
                if (hovered) {
                    win.pokeHud()
                } else if (!hud.controlsHovered && !zenPillHover.hovered) {
                    hudHideTimer.stop()
                    win.hudActive = false
                }
            }
            onPointChanged: {
                const p = point.position
                if (!hovered && (p.x <= 0 || p.y <= 0 || p.x >= stageHoverOverlay.width || p.y >= stageHoverOverlay.height))
                    return
                // Wayland/Hyprland safeguard: wake HUD on first pixel of mouse movement even
                // if HoverEnter was not delivered after entering Fullscreen.
                win.stagePointerSeen = true
                win.pokeHud()
            }
            cursorShape: (!win.shouldShowHud && !win.zenMode && !win.hudActive && !win.modalOpen && !hud.controlsHovered)
                         ? Qt.BlankCursor : Qt.ArrowCursor
        }
    }

    // Open Safe Import Preview, auto-expand if playback stops while minimized, handle MPRIS/MCP
    // Play when stopped, and flash retro-modern Channel Zap OSD on channel switch.
    Connections {
        target: backend
        function onImportPreviewReady() {
            win.ensureExpandedShell()
            importPlaylistSheet.open()
        }
        function onStreamChanged() {
            if (!backend.playbackRequested && desktopWin.compactShell)
                win.ensureExpandedShell()
        }
        function onExternalPlayRequested() {
            if (!backend.playbackRequested)
                win.watchFirst()
        }
        function onExternalPlayPauseRequested() {
            if (!backend.playbackRequested)
                win.watchFirst()
        }
        function onCurrentChannelChanged() {
            if (backend.playbackRequested && win.isFullscreen && backend.currentTitle.length > 0 && !win.compactShell) {
                win.zapOsdVisible = true
                zapOsdTimer.restart()
            }
        }
    }

    Timer {
        id: zapOsdTimer
        interval: 2200
        onTriggered: win.zapOsdVisible = false
    }

    Timer {
        id: volOsdTimer
        interval: 1300
        onTriggered: win.volOsdVisible = false
    }

    Timer {
        id: seekOsdTimer
        interval: 1000
        onTriggered: win.seekOsdVisible = false
    }

    // Keyboard shortcuts (single-key disabled while typing in search or dialogs).
    Shortcut { sequence: "Ctrl+K"; enabled: !win.modalOpen || commandPalette.opened; onActivated: { if (!commandPalette.opened) win.ensureExpandedShell(); commandPalette.opened ? commandPalette.close() : commandPalette.open() } }
    Shortcut { sequence: "Ctrl+J"; enabled: !win.modalOpen; onActivated: { win.ensureExpandedShell(); win.bezzOpen = !win.bezzOpen; if (win.bezzOpen) bezzRail.focusPrompt(); win.pokeHud() } }
    Shortcut { sequence: "Ctrl+Z"; enabled: !win.typing && backend.canUndoPlaylist; onActivated: backend.undoLastPlaylistChange() }
    Shortcut { sequence: "Ctrl++"; onActivated: backend.zoomIn() }
    Shortcut { sequence: "Ctrl+="; onActivated: backend.zoomIn() }
    Shortcut { sequence: "Ctrl+-"; onActivated: backend.zoomOut() }
    Shortcut { sequence: "Ctrl+0"; onActivated: backend.resetZoom() }
    Shortcut { sequence: "Shift+J"; enabled: !win.typing; onActivated: { win.ensureExpandedShell(); bezzConsentSheet.open() } }
    Shortcut { sequence: "J"; enabled: !win.typing; onActivated: { win.ensureExpandedShell(); win.bezzOpen = !win.bezzOpen; if (win.bezzOpen) bezzRail.focusPrompt(); win.pokeHud() } }
    Shortcut {
        sequence: "E"
        enabled: !win.typing && backend.currentIsSmart
        onActivated: {
            win.ensureExpandedShell()
            if (backend.openPlaylistEditor(backend.currentChannelId))
                playlistEditorSheet.open()
        }
    }
    Shortcut { sequence: "Shift+N"; enabled: !win.typing; onActivated: backend.skipSmartTrack() }
    Shortcut { sequence: "Shift+P"; enabled: !win.typing; onActivated: backend.previousSmartTrack() }
    Shortcut { sequence: "/"; enabled: !win.typing; onActivated: { win.ensureExpandedShell(); win.drawerOpen = true; drawer.focusSearch() } }
    Shortcut { sequence: "G"; enabled: !win.typing; onActivated: { win.ensureExpandedShell(); win.drawerOpen = !win.drawerOpen; win.pokeHud() } }
    Shortcut { sequence: "B"; enabled: !win.typing; onActivated: backend.ambientMode = !backend.ambientMode }
    Shortcut { sequence: "I"; enabled: !win.typing && !win.compactShell; onActivated: { win.statsOpen = !win.statsOpen; win.pokeHud() } }
    Shortcut { sequence: "P"; enabled: !win.typing; onActivated: win.toggleMiniMode() }
    Shortcut { sequence: "F"; enabled: !win.typing; onActivated: win.toggleFullscreen() }
    Shortcut { sequence: "1"; enabled: !win.typing; onActivated: backend.tuneOcmeNumber(1) }
    Shortcut { sequence: "2"; enabled: !win.typing; onActivated: backend.tuneOcmeNumber(2) }
    Shortcut { sequence: "3"; enabled: !win.typing; onActivated: backend.tuneOcmeNumber(3) }
    Shortcut { sequence: "4"; enabled: !win.typing; onActivated: backend.tuneOcmeNumber(4) }
    Shortcut { sequence: "5"; enabled: !win.typing; onActivated: backend.tuneOcmeNumber(5) }
    Shortcut { sequence: "6"; enabled: !win.typing; onActivated: backend.tuneOcmeNumber(6) }
    Shortcut { sequence: "7"; enabled: !win.typing; onActivated: backend.tuneOcmeNumber(7) }
    Shortcut {
        sequence: "T"
        enabled: !win.typing
        onActivated: {
            skin.cycleNextSkin()
            backend.showToast(qsTr("Theme: %1").arg(skin.activeSkinName), "success")
        }
    }
    Shortcut { sequence: "H"; enabled: !win.typing; onActivated: { if (win.deckShellVisible) win.ambientHomeActive = !win.ambientHomeActive; else if (backend.playbackRequested) win.returnHome() } }
    Shortcut { sequence: "X"; enabled: !win.typing && (backend.playbackRequested || win.compactShell); onActivated: win.toggleZenMode() }
    Shortcut { sequence: "Z"; enabled: !win.typing; onActivated: { backend.fillScreen = !backend.fillScreen; win.pokeHud() } }
    Shortcut { sequence: "M"; enabled: !win.typing; onActivated: { backend.muted = !backend.muted; win.volOsdVisible = true; volOsdTimer.restart(); win.pokeHud() } }
    Shortcut { sequence: "="; enabled: !win.typing; onActivated: win.nudgePlayerVolume(0.05) }
    Shortcut { sequence: "+"; enabled: !win.typing; onActivated: win.nudgePlayerVolume(0.05) }
    Shortcut { sequence: "-"; enabled: !win.typing; onActivated: win.nudgePlayerVolume(-0.05) }
    Shortcut { sequence: "0"; enabled: !win.typing; onActivated: { backend.resetVolumeUnity(); win.volOsdVisible = true; volOsdTimer.restart() } }
    Shortcut { sequence: "R"; enabled: !win.typing; onActivated: backend.reloadCurrent() }
    Shortcut { sequence: "A"; enabled: !win.typing; onActivated: { win.ensureExpandedShell(); addSheet.open() } }
    Shortcut { sequence: "C"; enabled: !win.typing; onActivated: { if (!castSheet.opened) win.ensureExpandedShell(); castSheet.opened ? castSheet.close() : castSheet.open() } }
    Shortcut { sequence: "U"; enabled: !win.typing; onActivated: { if (!shareVideoSheet.opened) win.ensureExpandedShell(); shareVideoSheet.opened ? shareVideoSheet.close() : shareVideoSheet.open() } }
    Shortcut { sequence: "S"; enabled: !win.typing; onActivated: { win.ensureExpandedShell(); settingsSheet.open() } }
    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: { if (!helpSheet.opened) win.ensureExpandedShell(); helpSheet.opened ? helpSheet.close() : helpSheet.open() } }
    Shortcut { sequence: "Space"; enabled: !win.typing; onActivated: win.togglePlayPause() }
    Shortcut {
        sequence: "Return"
        enabled: !win.typing && backend.totalChannelCount > 0 && (!backend.playbackRequested || win.drawerOpen)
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
    Shortcut { sequence: "Left"; enabled: !win.typing && backend.mediaSeekable && !backend.currentLive; onActivated: { stage.seekDeltaMsSignal(-10000); win.pokeHud() } }
    Shortcut { sequence: "Right"; enabled: !win.typing && backend.mediaSeekable && !backend.currentLive; onActivated: { stage.seekDeltaMsSignal(10000); win.pokeHud() } }
    Shortcut { sequence: "Shift+Left"; enabled: !win.typing && backend.mediaSeekable && !backend.currentLive; onActivated: { stage.seekDeltaMsSignal(-30000); win.pokeHud() } }
    Shortcut { sequence: "Shift+Right"; enabled: !win.typing && backend.mediaSeekable && !backend.currentLive; onActivated: { stage.seekDeltaMsSignal(30000); win.pokeHud() } }
    Shortcut { sequence: "["; enabled: !win.typing && backend.mediaSeekable && !backend.currentLive; onActivated: { backend.stepPlaybackRate(-1); win.pokeHud() } }
    Shortcut { sequence: "]"; enabled: !win.typing && backend.mediaSeekable && !backend.currentLive; onActivated: { backend.stepPlaybackRate(1); win.pokeHud() } }
    Shortcut { sequence: "V"; enabled: !win.typing && stage.subtitleCount > 0; onActivated: { stage.toggleSubtitlesSignal(); win.pokeHud() } }
    // Modals close themselves in true stacking order via Popup.CloseOnEscape when modalOpen is true.
    Shortcut {
        sequence: "Escape"
        enabled: !win.modalOpen
        onActivated: {
            if (win.drawerOpen && drawer.searchFocused)
                win.drawerOpen = false
            else if (win.bezzOpen && bezzRail.inputFocused)
                win.bezzOpen = false
            else if (win.drawerOpen)
                win.drawerOpen = false
            else if (win.bezzOpen)
                win.bezzOpen = false
            else if (win.zenMode)
                win.toggleZenMode()
            else if (win.visibility === Window.FullScreen)
                win.showNormal()
            else if (win.compactShell)
                win.toggleCompactShell()
        }
    }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: Qt.quit() }

    // 0a. Direction 1 Left Navigation Rail (52px, zero-scroll desktop shell).
    NavRail {
        id: navRail
        z: 8
        visible: win.deckShellVisible
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: win.rightToLeft ? undefined : parent.left
        anchors.right: win.rightToLeft ? parent.right : undefined
        width: win.leftRailW
        activePane: win.activeInspectorPane
        inspectorVisible: win.inspectorOpen
        bezzOpen: win.bezzOpen
        ambientHomeActive: win.ambientHomeActive
        onPaneSelected: function(pane) {
            win.bezzOpen = false
            if (win.inspectorDocked && win.activeInspectorPane === pane) {
                win.inspectorOpen = false
            } else {
                win.activeInspectorPane = pane
                win.inspectorOpen = true
                if (win.width < 960)
                    win.drawerOpen = true
            }
        }
        onToggleAmbientHomeRequested: win.ambientHomeActive = !win.ambientHomeActive
        onToggleBezzRequested: {
            win.ensureExpandedShell()
            win.bezzOpen = !win.bezzOpen
            if (win.bezzOpen)
                bezzRail.focusPrompt()
        }
        onOpenSettingsRequested: { win.ensureExpandedShell(); settingsSheet.open() }
    }

    // 0b. Direction 1 Top Header Bar (AIMVC mark, OCME live pulse, 3-theme switcher, Bezz AI).
    TopHeaderBar {
        id: topHeaderBar
        z: 8
        visible: win.deckShellVisible
        x: (win.rightToLeft ? win.rightSideW : win.leftRailW) + win.centerPad
        y: win.centerPad
        width: Math.max(240, win.width - win.leftRailW - win.rightSideW - win.centerPad * 2)
        height: win.topBarH
        bezzOpen: win.bezzOpen
        onOpenCommandPaletteRequested: { win.ensureExpandedShell(); commandPalette.open() }
        onToggleBezzRequested: {
            win.ensureExpandedShell()
            win.bezzOpen = !win.bezzOpen
            if (win.bezzOpen)
                bezzRail.focusPrompt()
        }
        onSkinSelected: function(skinId) {
            if (skin.setActiveSkinId(skinId))
                backend.showToast(qsTr("Theme: %1").arg(skin.activeSkinName), "success")
        }
    }

    // 0c. Direction 1 Bottom Control Deck (CH 01..07 keypad + transport + volume + ambient/cast/fullscreen).
    ControlDeckBar {
        id: controlDeckBar
        z: 8
        visible: win.deckShellVisible
        x: (win.rightToLeft ? win.rightSideW : win.leftRailW) + win.centerPad
        y: win.height - win.bezzReserveH - win.centerPad - win.controlDeckH
        width: Math.max(240, win.width - win.leftRailW - win.rightSideW - win.centerPad * 2)
        height: win.controlDeckH
        isPlaying: stage.isPlaying
        ambientHomeActive: win.ambientHomeActive
        statsOpen: win.statsOpen
        onTogglePlayPauseRequested: win.togglePlayPause()
        onToggleAmbientHomeRequested: win.ambientHomeActive = !win.ambientHomeActive
        onOpenCastRequested: { win.ensureExpandedShell(); castSheet.open() }
        onToggleStatsRequested: { win.statsOpen = !win.statsOpen; win.pokeHud() }
        onToggleFullscreenRequested: win.toggleFullscreen()
    }

    // 0d. Direction 1 Docked Right Discovery Inspector (Channels / Ecosystem / In Broadcast).
    InspectorPanel {
        id: inspectorPanel
        z: 8
        visible: win.inspectorDocked
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: win.rightToLeft ? undefined : parent.right
        anchors.left: win.rightToLeft ? parent.left : undefined
        width: win.rightInspectorW
        activePane: win.activeInspectorPane
        onPaneChanged: function(pane) { win.activeInspectorPane = pane }
        onEditPlaylistRequested: function(channelId) {
            win.ensureExpandedShell()
            if (backend.openPlaylistEditor(channelId))
                playlistEditorSheet.open()
        }
        onOpenAddPlaylistRequested: { win.ensureExpandedShell(); addSheet.open() }
        onOpenShareVideoRequested: { win.ensureExpandedShell(); shareVideoSheet.open() }
    }

    // 1. Broadcast Stage Frame & CinemaStage (borders + radius: 8 in zero-scroll mode, full-bleed in Fullscreen/Compact).
    Rectangle {
        id: stageFrame
        x: win.deckShellVisible
           ? ((win.rightToLeft ? win.rightSideW : win.leftRailW) + win.centerPad)
           : (win.rightToLeft ? win.bezzReserveW : 0)
        y: win.deckShellVisible ? (win.centerPad + win.topBarH + win.centerGap) : 0
        width: win.deckShellVisible
               ? Math.max(240, win.width - win.leftRailW - win.rightSideW - win.centerPad * 2)
               : Math.max(240, win.width - win.bezzReserveW)
        height: win.deckShellVisible
                ? Math.max(160, win.height - win.bezzReserveH - win.topBarH - win.controlDeckH - win.centerPad * 2 - win.centerGap * 2)
                : Math.max(160, win.height - win.bezzReserveH)
        radius: win.deckShellVisible ? Tokens.radiusPanel : 0
        color: "#040308"
        border.width: win.deckShellVisible ? 1 : 0
        border.color: theme.borderPanel
        clip: true

        Behavior on x { NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint } }
        Behavior on width { NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint } }
        Behavior on height { NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint } }

        CinemaStage {
            id: stage
            anchors.fill: parent
            anchors.margins: win.deckShellVisible ? 1 : 0
            clip: true
            rightToLeft: win.rightToLeft
            compactShell: win.compactShell
            fullscreenMode: win.isFullscreen
            broadcastDeckMode: win.deckShellVisible
            ambientHomeActive: win.ambientHomeActive
            tiledSideOpen: win.bezzTiledRight
            tiledBottomOpen: win.bezzTiledBottom
            onWatchFirstRequested: win.watchFirst()
            onToggleCompactShellRequested: win.toggleCompactShell()
            onToggleFullscreenRequested: win.toggleFullscreen()
            onStartDragWindowRequested: win.startSystemMove()
            onOpenGuideRequested: { win.ensureExpandedShell(); win.drawerOpen = true; win.pokeHud() }
            onOpenBezzRequested: { win.ensureExpandedShell(); win.bezzOpen = true; bezzRail.focusPrompt(); win.pokeHud() }
            onOpenCastRequested: { win.ensureExpandedShell(); castSheet.open() }
            onOpenShareVideoRequested: { win.ensureExpandedShell(); shareVideoSheet.open() }
            onOpenCommandPaletteRequested: { win.ensureExpandedShell(); commandPalette.open() }
            onOpenSettingsRequested: { win.ensureExpandedShell(); settingsSheet.open() }
            onTuneIndexRequested: function(idx) {
                backend.tuneChannel(idx)
                win.pokeHud()
            }
            onEditPlaylistRequested: function(channelId) {
                win.ensureExpandedShell()
                if (backend.openPlaylistEditor(channelId))
                    playlistEditorSheet.open()
            }
            onVolumeWheelAdjusted: {
                win.volOsdVisible = true
                volOsdTimer.restart()
            }
            onSeekFeedbackRequested: function(label) {
                win.seekOsdText = label
                win.seekOsdVisible = true
                seekOsdTimer.restart()
            }
            onStageClicked: {
                win.stagePointerSeen = true
                if (win.zenMode)
                    win.pokeHud()
                else if (win.drawerOpen)
                    win.drawerOpen = false
                else
                    win.hudActive = !win.hudActive
                if (win.hudActive && backend.autoHideHud)
                    hudHideTimer.restart()
            }
            onStageDoubleClicked: win.toggleFullscreen()
        }

        // 1b. Direction 1 Broadcast Viewfinder HUD inside stageFrame
        ViewfinderHud {
            id: viewfinderHud
            anchors.fill: parent
            z: 7
            visible: win.deckShellVisible && !win.ambientHomeActive
            hudVisible: win.deckShellVisible && !win.ambientHomeActive
            isPlaying: stage.isPlaying
            onOpenEcosystemRequested: {
                win.bezzOpen = false
                win.activeInspectorPane = "ecosystem"
                win.inspectorOpen = true
            }
            onSeekToMsRequested: function(posMs) { stage.seekToMsSignal(posMs) }
        }
    }

    // 2. Auto-hiding floating glass HUD (bounded strictly to the tiled stage pane).
    FloatingHud {
        id: hud
        z: 10
        x: stageFrame.x
        y: stageFrame.y
        width: stageFrame.width
        height: stageFrame.height
        backdropSource: stage
        hudVisible: win.shouldShowHud
        isPlaying: stage.isPlaying
        drawerOpen: win.drawerOpen
        bezzOpen: win.bezzOpen
        statsOpen: win.statsOpen
        miniMode: win.miniMode
        fullscreen: win.visibility === Window.FullScreen
        zenMode: win.zenMode
        rightToLeft: win.rightToLeft
        subtitleCount: stage.subtitleCount
        activeSubtitleIndex: stage.activeSubtitleIndex
        onReturnHomeRequested: win.returnHome()
        onToggleZenModeRequested: win.toggleZenMode()
        onToggleGuideRequested: { win.drawerOpen = !win.drawerOpen; win.pokeHud() }
        onToggleBezzRequested: { win.bezzOpen = !win.bezzOpen; if (win.bezzOpen) bezzRail.focusPrompt(); win.pokeHud() }
        onTogglePlayPauseRequested: win.togglePlayPause()
        onToggleStatsRequested: { win.statsOpen = !win.statsOpen; win.pokeHud() }
        onToggleMiniModeRequested: win.toggleMiniMode()
        onToggleFullscreenRequested: win.toggleFullscreen()
        onOpenCommandPaletteRequested: commandPalette.open()
        onOpenCastRequested: castSheet.open()
        onOpenSettingsRequested: settingsSheet.open()
        onOpenShortcutsRequested: helpSheet.open()
        onSeekToMsRequested: function(posMs) { stage.seekToMsSignal(posMs); win.pokeHud() }
        onToggleSubtitlesRequested: { stage.toggleSubtitlesSignal(); win.pokeHud() }
        onEditActivePlaylistRequested: {
            if (backend.currentIsSmart && backend.openPlaylistEditor(backend.currentChannelId))
                playlistEditorSheet.open()
        }
    }

    // 2b. Retro-modern TV Channel Zap OSD banner (flashes briefly when surfing channels).
    GlassPanel {
        id: zapOsd
        backdropSource: stage
        anchors.top: parent.top
        anchors.left: win.rightToLeft ? undefined : parent.left
        anchors.right: win.rightToLeft ? parent.right : undefined
        anchors.topMargin: 72
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        implicitWidth: Math.min(zapRow.implicitWidth + 28, Math.max(220, parent.width - 36))
        implicitHeight: 54
        fillColor: theme.glassFillStrong
        borderColor: theme.accentGlow
        cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 12
        opacity: (win.zapOsdVisible && !win.modalOpen && !win.drawerOpen && !win.miniMode) ? 1.0 : 0.0
        visible: opacity > 0.01
        z: 18
        transform: Translate {
            x: win.zapOsdVisible ? 0 : (win.rightToLeft ? 18 : -18)
            Behavior on x { NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint } }
        }
        Behavior on opacity { NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic } }

        RowLayout {
            id: zapRow
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: Tokens.spaceSm

            Rectangle {
                implicitWidth: chNumLbl.implicitWidth + 14
                implicitHeight: 28
                radius: 6
                color: theme.accent

                Text {
                    id: chNumLbl
                    anchors.centerIn: parent
                    text: backend.currentIndex >= 0
                          ? ("CH " + String(backend.currentIndex + 1).padStart(2, "0"))
                          : "BEZZ"
                    font.family: Tokens.monoFamily
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    color: theme.accentForeground
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: backend.currentTitle
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBody
                    font.weight: Font.Bold
                    color: theme.foreground
                    elide: Text.ElideRight
                }

                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: backend.currentIsSmart && backend.currentSmartTrackTitle.length > 0
                          ? (backend.currentSmartTrackPosition + " · " + backend.currentSmartTrackTitle)
                          : backend.currentSubtitle
                    font.family: Tokens.sansFamily
                    font.pixelSize: 11
                    color: theme.mutedText
                    elide: Text.ElideRight
                }
            }

            PillBadge {
                text: backend.currentLive ? "LIVE" : backend.currentBadge
                variant: backend.currentLive ? "live" : "subtle"
                pulsing: false
            }
        }
    }

    // 2c. Explicit Player Volume OSD pill (anchored cleanly over the active player
    //     so operators immediately distinguish app-local gain from Omarchy's OS volume).
    GlassPanel {
        id: volOsd
        readonly property int volPct: Math.round((backend.muted ? 0.0 : backend.volume) * 100)
        readonly property bool isUnity: !backend.muted && volPct >= 99
        backdropSource: stage
        implicitWidth: Math.min(256, Math.max(180, (stage.videoInHome ? stage.tvW : parent.width) - 24))
        implicitHeight: 58
        x: Math.round(stageFrame.x + (stage.videoInHome
                      ? (stage.tvX + (stage.tvW - width) * 0.5)
                      : ((stageFrame.width - width) * 0.5)))
        y: Math.round(stageFrame.y + (stage.videoInHome
                      ? (stage.tvY + (stage.tvH - height) * 0.5)
                      : ((stageFrame.height - height) * 0.5)))
        fillColor: theme.glassFillStrong
        borderColor: backend.muted ? theme.liveColor : (isUnity ? theme.glassBorder : theme.accentGlow)
        cornerRadius: 14
        opacity: (win.volOsdVisible && !win.modalOpen) ? 1.0 : 0.0
        visible: opacity > 0.01
        z: 19
        Behavior on opacity { NumberAnimation { duration: Tokens.durationMicro } }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 8
            anchors.bottomMargin: 8
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: qsTr("PLAYER VOL")
                    font.family: Tokens.monoFamily
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.letterSpacing: 1.1
                    color: theme.mutedText
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: backend.muted
                          ? qsTr("MUTED")
                          : (volOsd.isUnity ? qsTr("UNITY · SYSTEM MATCH") : qsTr("APP ONLY · 0 = 100%"))
                    font.family: Tokens.monoFamily
                    font.pixelSize: 9
                    font.weight: Font.Medium
                    color: backend.muted ? theme.liveColor : (volOsd.isUnity ? theme.secondaryText : theme.accent)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Icon {
                    name: backend.muted || backend.volume <= 0.01 ? "volume-muted" : "volume"
                    size: 15
                    color: backend.muted ? theme.liveColor : theme.accent
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 5
                    radius: 3
                    color: theme.surfaceRaised

                    Rectangle {
                        width: parent.width * (backend.muted ? 0.0 : backend.volume)
                        height: parent.height
                        radius: 3
                        color: backend.muted ? theme.liveColor : theme.accent
                    }
                }

                Text {
                    Layout.preferredWidth: 36
                    horizontalAlignment: Text.AlignRight
                    text: volOsd.volPct + "%"
                    font.family: Tokens.monoFamily
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    color: theme.foreground
                }
            }
        }
    }

    // 2d. VoD Seek OSD pill (brief feedback when pressing Left / Right)
    GlassPanel {
        backdropSource: stage
        anchors.centerIn: parent
        implicitWidth: seekOsdLabel.implicitWidth + 32
        implicitHeight: 42
        fillColor: theme.glassFillStrong
        borderColor: theme.accentGlow
        cornerRadius: 21
        opacity: (win.seekOsdVisible && !win.modalOpen) ? 1.0 : 0.0
        visible: opacity > 0.01
        z: 19
        Behavior on opacity { NumberAnimation { duration: Tokens.durationMicro } }

        Text {
            id: seekOsdLabel
            anchors.centerIn: parent
            text: win.seekOsdText
            font.family: Tokens.monoFamily
            font.pixelSize: 14
            font.weight: Font.Bold
            color: theme.foreground
        }
    }

    // 2e. Ultra-minimal corner restore pill when Zen / Minimize-All-UI mode is active.
    GlassPanel {
        id: zenRestorePill
        objectName: "zenRestorePill"
        backdropSource: stage
        anchors.bottom: parent.bottom
        anchors.right: win.rightToLeft ? undefined : parent.right
        anchors.left: win.rightToLeft ? parent.left : undefined
        anchors.margins: 16
        implicitWidth: zenRow.implicitWidth + 14
        implicitHeight: 38
        cornerRadius: 19
        opacity: (win.zenMode && backend.playbackRequested && (win.isFullscreen || !backend.homeMode) && !win.modalOpen && (win.hudActive || zenPillHover.hovered))
                 ? (zenPillHover.hovered ? 1.0 : 0.62) : 0.0
        visible: opacity > 0.01
        z: 22
        Behavior on opacity { NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic } }

        RowLayout {
            id: zenRow
            anchors.centerIn: parent
            spacing: 2

            IconButton {
                iconName: "eye"
                iconSize: 15
                buttonSize: 32
                circular: true
                tooltip: qsTr("Show player controls (X)")
                onClicked: win.toggleZenMode()
            }

            IconButton {
                iconName: "home"
                iconSize: 14
                buttonSize: 30
                circular: true
                tooltip: qsTr("Back to Home — keep playing (H)")
                onClicked: win.returnHome()
            }

            IconButton {
                iconName: "cast"
                iconSize: 14
                buttonSize: 30
                circular: true
                active: castManager.casting
                tooltip: qsTr("Cast to TV or screen (C)")
                onClicked: castSheet.open()
            }

            IconButton {
                iconName: win.visibility === Window.FullScreen ? "minimize" : "fullscreen"
                iconSize: 14
                buttonSize: 30
                circular: true
                tooltip: qsTr("Toggle fullscreen (F)")
                onClicked: win.toggleFullscreen()
            }
        }

        // Top-layer non-blocking hover tracker (placed AFTER child IconButtons so Qt 6
        // QQuickDeliveryAgent delivers hover here before child MouseAreas).
        Item {
            anchors.fill: parent
            z: 50

            HoverHandler {
                id: zenPillHover
                blocking: false
            }
        }
    }

    // 3. Minimal global utility pill on Home canvas (zero duplication with Direction 1 TopHeaderBar).
    GlassPanel {
        visible: stage.showHomeScene && !win.deckShellVisible && !win.drawerOpen && !win.bezzOpen
        anchors.top: parent.top
        anchors.right: win.rightToLeft ? undefined : parent.right
        anchors.left: win.rightToLeft ? parent.left : undefined
        anchors.margins: 16
        implicitWidth: idleActions.implicitWidth + 14
        implicitHeight: 46
        cornerRadius: theme.radius > 0 ? Math.min(theme.radius, 23) : 23
        z: 15

        RowLayout {
            id: idleActions
            anchors.centerIn: parent
            spacing: 4

            IconButton {
                iconName: "search"
                iconSize: 16
                buttonSize: 38
                circular: true
                tooltip: qsTr("Search channels & commands (Ctrl+K)")
                onClicked: commandPalette.open()
            }
            IconButton {
                visible: skin.skinCount > 1
                iconName: "layers"
                iconSize: 16
                buttonSize: 38
                circular: true
                tooltip: qsTr("Switch visual skin")
                onClicked: {
                    skin.cycleNextSkin()
                    backend.showToast(qsTr("Skin: %1").arg(skin.activeSkinName), "success")
                    win.playThemeDefault()
                }
            }
            IconButton {
                iconName: "settings"
                iconSize: 16
                buttonSize: 38
                circular: true
                tooltip: qsTr("Channel settings (S)")
                onClicked: settingsSheet.open()
            }
        }
    }

    // 4. Slide-over frosted glass channel guide.
    ChannelDrawer {
        id: drawer
        z: 15
        backdropSource: stage
        open: win.drawerOpen && !win.compactShell
        rightToLeft: win.rightToLeft
        onCloseRequested: win.drawerOpen = false
        onOpenAddPlaylistRequested: addSheet.open()
        onEnrollRequested: enrollSheet.open()
        onOpenSettingsRequested: settingsSheet.open()
        onChannelSelected: function(sourceIndex) {
            backend.tuneChannel(sourceIndex)
            win.drawerOpen = false
            win.pokeHud()
        }
        onEditPlaylistRequested: function(channelId) {
            if (backend.openPlaylistEditor(channelId))
                playlistEditorSheet.open()
        }
        onSharePlaylistRequested: function(channelId) {
            sharePlaylistSheet.openForChannel(channelId)
        }
    }

    // 5. Bezz Omarchy Agent OS Co-Drive Rail (non-overlapping reactive tile beside/below video!).
    BezzRail {
        id: bezzRail
        objectName: "bezzRail"
        z: 15
        backdropSource: stage
        open: win.bezzActive
        rightToLeft: win.rightToLeft
        tiled: win.bezzTiledRight || win.bezzTiledBottom
        tiledBottom: win.bezzTiledBottom
        tiledWidth: win.bezzReserveW
        tiledHeight: win.bezzReserveH
        onCloseRequested: win.bezzOpen = false
        onOpenConsentRequested: bezzConsentSheet.open()
        onEditPlaylistRequested: function(channelId) {
            if (backend.openPlaylistEditor(channelId))
                playlistEditorSheet.open()
        }
        onSharePlaylistRequested: function(channelId) {
            sharePlaylistSheet.openForChannel(channelId)
        }
    }

    // 5b. Tactile Teenage Engineering split seam divider (draggable resize handle on horizontal split!)
    Item {
        id: bezzSplitHandle
        visible: win.bezzTiledRight || win.bezzTiledBottom
        z: 16
        x: win.bezzTiledBottom ? 0 : (win.rightToLeft ? (win.bezzReserveW - 4) : (win.width - win.bezzReserveW - 4))
        y: win.bezzTiledBottom ? (win.height - win.bezzReserveH - 4) : 0
        width: win.bezzTiledBottom ? win.width : 8
        height: win.bezzTiledBottom ? 8 : win.height

        Rectangle {
            anchors.centerIn: parent
            width: win.bezzTiledBottom ? parent.width : (splitDrag.containsMouse || splitDrag.pressed ? 2 : 1)
            height: win.bezzTiledBottom ? (splitDrag.containsMouse || splitDrag.pressed ? 2 : 1) : parent.height
            color: (splitDrag.containsMouse || splitDrag.pressed) ? theme.accent : theme.hairline
            Behavior on color { ColorAnimation { duration: Tokens.durationMicro } }
        }

        // Tiny tactile grip pip at seam midpoint
        Rectangle {
            visible: win.bezzTiledRight
            anchors.centerIn: parent
            width: 3
            height: 28
            radius: 1.5
            color: (splitDrag.containsMouse || splitDrag.pressed) ? theme.accent : theme.mutedText
            opacity: (splitDrag.containsMouse || splitDrag.pressed) ? 0.95 : 0.45
        }

        MouseArea {
            id: splitDrag
            anchors.fill: parent
            enabled: win.bezzTiledRight
            hoverEnabled: true
            cursorShape: win.bezzTiledRight ? Qt.SplitHCursor : Qt.ArrowCursor
            property real startGlobalX: 0
            property real startWidth: 388
            onPressed: function(mouse) {
                startGlobalX = mapToItem(win.contentItem, mouse.x, 0).x
                startWidth = win.bezzPreferredWidth
            }
            onPositionChanged: function(mouse) {
                if (!pressed)
                    return
                const curX = mapToItem(win.contentItem, mouse.x, 0).x
                const dx = curX - startGlobalX
                const nextW = win.rightToLeft ? (startWidth + dx) : (startWidth - dx)
                win.bezzPreferredWidth = Math.max(300, Math.min(540, Math.round(nextW)))
            }
        }
    }

    // 6. Monospace "Stats for Nerds" telemetry HUD.
    StatsOverlay {
        id: statsOverlay
        objectName: "statsOverlay"
        z: 17
        backdropSource: stage
        shown: win.statsOpen && !win.compactShell && !win.bezzOpen
        anchors.top: parent.top
        anchors.right: win.rightToLeft ? undefined : parent.right
        anchors.left: win.rightToLeft ? parent.left : undefined
        anchors.topMargin: 72
        anchors.rightMargin: 18
        anchors.leftMargin: 18
    }

    // 6b. Floating non-blocking status toasts (parented to Overlay.overlay so toasts appear above open sheets!).
    ToastOverlay {
        parent: Basic.Overlay.overlay
        z: 1000
        anchors.top: parent ? parent.top : undefined
        anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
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

    // 7c. Playlist Studio Editor Sheet (double-click any Smart Playlist or press E).
    PlaylistEditorSheet {
        id: playlistEditorSheet
        rightToLeft: win.rightToLeft
        onShareRequested: function(channelId) {
            sharePlaylistSheet.openForChannel(channelId)
        }
    }

    // 7d. Ecosystem Share & Export Sheet.
    SharePlaylistSheet {
        id: sharePlaylistSheet
        rightToLeft: win.rightToLeft
        onEnrollRequested: enrollSheet.open()
    }

    // 7e. Safe Import Preview Sheet (omarchytv:// links, .omarchytv.json, .m3u8 drops).
    ImportPlaylistSheet {
        id: importPlaylistSheet
        rightToLeft: win.rightToLeft
    }

    // 7f. Sentinel One-Time Email & Ed25519 Machine Enrollment Sheet.
    EnrollSheet {
        id: enrollSheet
        rightToLeft: win.rightToLeft
    }

    // 7g. Multi-Protocol LAN Cast & QR Second-Screen Sheet (C).
    CastSheet {
        id: castSheet
        rightToLeft: win.rightToLeft
    }

    // 7h. "Have a video to share?" Native OCME Creator Upload & Split Sheet Studio (U).
    ShareVideoSheet {
        id: shareVideoSheet
        rightToLeft: win.rightToLeft
        onOpenEnrollRequested: {
            shareVideoSheet.close()
            enrollSheet.open()
        }
    }

    Connections {
        target: backend
        function onEnrollmentRequired() {
            win.ensureExpandedShell()
            enrollSheet.open()
        }
        function onEnrollmentRequiredForSharing() {
            win.ensureExpandedShell()
            enrollSheet.open()
        }
    }

    // Global external file DropArea (.m3u8, .omarchytv.json, video files).
    DropArea {
        id: externalDropArea
        anchors.fill: parent
        z: 100
        onEntered: function(drag) {
            if (drag.hasUrls)
                drag.accept(Qt.CopyAction)
            else
                drag.accepted = false
        }
        onDropped: function(drop) {
            if (drop.hasUrls && drop.urls.length > 0) {
                backend.previewImportFromString(drop.urls[0].toString())
                drop.accept()
            }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: 18
            visible: externalDropArea.containsDrag
            radius: theme.cardRadius > 0 ? theme.cardRadius : 16
            color: theme.glassFillStrong
            border.width: 2
            border.color: theme.accent

            ColumnLayout {
                anchors.centerIn: parent
                spacing: Tokens.spaceSm

                Icon {
                    Layout.alignment: Qt.AlignHCenter
                    name: "upload"
                    size: 32
                    color: theme.accent
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Drop playlist or media file to import")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontTitle
                    font.weight: Font.Bold
                    color: theme.foreground
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Supports .aimvc.json, .m3u8, .m3u, and local video files")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    color: theme.mutedText
                }
            }
        }
    }

    // 8. Add M3U Playlist / Import Share Link ModalSheet (A).
    ModalSheet {
        id: addSheet
        objectName: "addDialog"
        title: qsTr("Add playlist or share link")
        subtitle: qsTr("Paste an aimvc:// share link, HTTP(S) M3U URL, or local .m3u8 / .json path")
        iconName: "plus"
        sheetWidth: 500
        rightToLeft: win.rightToLeft
        onOpened: {
            m3uInput.text = ""
            m3uInput.focusInput()
        }

        function submitAddOrImport() {
            const val = m3uInput.text.trim()
            if (val.length === 0)
                return
            addSheet.close()
            if (val.startsWith("omarchytv://") || val.startsWith("aimvc://") || val.endsWith(".json")) {
                backend.previewImportFromString(val)
            } else {
                backend.addM3uPlaylist(val)
            }
        }

        SearchField {
            id: m3uInput
            Layout.fillWidth: true
            iconName: "radio"
            placeholderText: qsTr("aimvc://playlist?... or https://example.com/channels.m3u8")
            onAccepted: addSheet.submitAddOrImport()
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
                onClicked: addSheet.submitAddOrImport()
            }
        }
    }

    // 9. Channel Settings ModalSheet (S).
    ModalSheet {
        id: settingsSheet
        objectName: "settingsDialog"
        title: qsTr("Channel settings")
        subtitle: qsTr("Playback preferences, open-stream connectors, and broadcaster origin")
        iconName: "settings"
        sheetWidth: 520
        rightToLeft: win.rightToLeft
        onOpened: originInput.text = backend.mvcOrigin
        onClosed: {
            if (originInput.text !== backend.mvcOrigin)
                backend.mvcOrigin = originInput.text
        }

        // Sentinel Account & Device Enrollment status card
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: enrollRow.implicitHeight + 20
            radius: theme.controlRadius > 0 ? theme.controlRadius : 8
            color: theme.surface1
            border.width: 1
            border.color: backend.enrolled ? theme.accentGlow : theme.hairline

            GridLayout {
                id: enrollRow
                anchors.fill: parent
                anchors.margins: 10
                columns: settingsSheet.width < 460 ? 1 : 2
                columnSpacing: Tokens.spaceSm
                rowSpacing: Tokens.spaceSm

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        Layout.fillWidth: true
                        text: backend.enrolled ? qsTr("AI Music Video Channel & OCME Pass active") : qsTr("AI Music Video Channel & OCME Pass (Optional)")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBodySmall
                        font.weight: Font.DemiBold
                        color: theme.foreground
                    }

                    Text {
                        Layout.fillWidth: true
                        text: backend.enrolled
                              ? (backend.enrolledCreatorDid.length > 0
                                 ? backend.enrolledEmail + " · " + backend.enrolledCreatorDid
                                 : backend.enrolledEmail)
                              : qsTr("Optional — only needed for the 24/7 AI Music Video Channel broadcast & OCME uploads. Bezz, playlists, and open streams never require an account.")
                        textFormat: Text.PlainText
                        font.family: backend.enrolled ? Tokens.monoFamily : Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: backend.enrolled ? theme.accent : theme.mutedText
                        wrapMode: Text.Wrap
                        elide: Text.ElideRight
                    }
                }

                ActionButton {
                    variant: backend.enrolled ? "ghost" : "primary"
                    iconName: backend.enrolled ? "close" : "shield"
                    text: backend.enrolled ? qsTr("Unlink device") : qsTr("Verify email")
                    implicitHeight: 32
                    onClicked: {
                        if (backend.enrolled) {
                            backend.unlinkDevice()
                        } else {
                            settingsSheet.close()
                            enrollSheet.open()
                        }
                    }
                }
            }
        }

        ToggleRow {
            objectName: "mvcToggle"
            Layout.fillWidth: true
            title: qsTr("Enable The AI Music Video Channel")
            description: qsTr("24/7 live HLS channel via Sentinel-verified partner stream")
            checked: backend.musicVideoChannelEnabled
            onToggled: function(val) { backend.musicVideoChannelEnabled = val }
        }

        // Visual Skin Picker (AIMVC Lunar, Solunaria, + user drop-in skins)
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Tokens.spaceSm

            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: qsTr("Visual skin")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBody
                        font.weight: Font.Medium
                        color: theme.foreground
                    }

                    Text {
                        text: qsTr("Switches backdrop, brand crest, icons, fractal geometry, and Bezz bumpers")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: theme.mutedText
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }

                ActionButton {
                    variant: "ghost"
                    iconName: "refresh"
                    text: qsTr("Reload skins")
                    implicitHeight: 28
                    onClicked: {
                        skin.reload()
                        backend.showToast(qsTr("Reloaded skins"))
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: skin.availableSkins

                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool isCurrent: modelData.id === skin.activeSkinId

                        Layout.fillWidth: true
                        implicitHeight: skinRow.implicitHeight + 16
                        radius: theme.controlRadius
                        color: isCurrent
                               ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                               : (skinCardMouse.containsMouse ? theme.surfaceRaised : theme.surface1)
                        border.width: isCurrent ? 1.5 : 1
                        border.color: isCurrent ? theme.accent : theme.hairline

                        RowLayout {
                            id: skinRow
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: Tokens.spaceSm

                            // 3-dot palette preview swatch
                            Rectangle {
                                implicitWidth: 44
                                implicitHeight: 28
                                radius: 7
                                color: modelData.background || "#090a10"
                                border.width: 1
                                border.color: Qt.rgba(1, 1, 1, 0.16)

                                Row {
                                    anchors.centerIn: parent
                                    spacing: 4

                                    Rectangle {
                                        width: 10
                                        height: 10
                                        radius: 5
                                        color: modelData.accent || "#818cf8"
                                    }

                                    Rectangle {
                                        width: 10
                                        height: 10
                                        radius: 5
                                        color: modelData.secondary || "#38bdf8"
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1

                                Text {
                                    text: modelData.name || modelData.id
                                    textFormat: Text.PlainText
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: Tokens.fontBody
                                    font.weight: isCurrent ? Font.DemiBold : Font.Medium
                                    color: theme.foreground
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Text {
                                    visible: (modelData.subtitle || "").length > 0
                                    text: modelData.subtitle || ""
                                    textFormat: Text.PlainText
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: Tokens.fontCaption
                                    color: theme.mutedText
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            PillBadge {
                                visible: isCurrent
                                text: qsTr("ACTIVE")
                                variant: "accent"
                            }
                        }

                        MouseArea {
                            id: skinCardMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (skin.setActiveSkinId(modelData.id)) {
                                    backend.showToast(qsTr("Skin: %1").arg(skin.activeSkinName), "success")
                                    win.playThemeDefault()
                                }
                            }
                        }
                    }
                }
            }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("Use active skin palette")
            description: qsTr("Use the selected skin's colors (turn off to follow your Omarchy desktop theme)")
            checked: backend.aimvcBrandTheme
            onToggled: function(val) { backend.aimvcBrandTheme = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("Auto-play default video on launch")
            description: qsTr("Start the featured DHH × Lex Fridman episode automatically when opening AIMVC")
            checked: backend.autoTuneOnLaunch
            onToggled: function(val) { backend.autoTuneOnLaunch = val }
        }

        // Player Audio Pathway (clear separation from Omarchy system master volume)
        GridLayout {
            Layout.fillWidth: true
            columns: settingsSheet.width < 480 ? 1 : 2
            columnSpacing: Tokens.spaceSm
            rowSpacing: Tokens.spaceSm

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Text {
                    text: qsTr("Player volume (app gain)")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBody
                    font.weight: Font.Medium
                    color: theme.foreground
                }

                Text {
                    text: qsTr("Independent of Omarchy system volume · keep at 100% to control loudness purely with system keys")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontCaption
                    color: theme.mutedText
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }

            RowLayout {
                spacing: Tokens.spaceSm
                Layout.alignment: settingsSheet.width < 480 ? Qt.AlignLeft : Qt.AlignVCenter

                VolumeControl {
                    compact: false
                    showSlider: true
                    sliderWidth: 86
                    volume: backend.volume
                    muted: backend.muted
                    onVolumeEdited: function(v) {
                        if (backend.muted && v > 0.01)
                            backend.muted = false
                        backend.volume = v
                    }
                    onMuteToggled: backend.muted = !backend.muted
                    onUnityResetRequested: backend.resetVolumeUnity()
                    onWheelAdjusted: function(delta) { backend.adjustVolume(delta) }
                }

                ActionButton {
                    visible: backend.muted || backend.volume < 0.99
                    variant: "ghost"
                    text: qsTr("100%")
                    implicitHeight: 28
                    leftPadding: 8
                    rightPadding: 8
                    onClicked: backend.resetVolumeUnity()
                }
            }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("Scroll over video adjusts player volume")
            description: qsTr("Two-finger drag or mouse wheel inside the video player changes app-only gain (turn off to avoid accidental dips)")
            checked: backend.wheelVolumeEnabled
            onToggled: function(val) { backend.wheelVolumeEnabled = val }
        }

        // Interface scale stepper (Ctrl++ / Ctrl+- / Ctrl+0) — stacks cleanly on narrow tiles
        GridLayout {
            Layout.fillWidth: true
            columns: settingsSheet.width < 480 ? 1 : 2
            columnSpacing: Tokens.spaceSm
            rowSpacing: Tokens.spaceSm

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Text {
                    text: qsTr("Interface scale")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBody
                    font.weight: Font.Medium
                    color: theme.foreground
                }

                Text {
                    text: qsTr("Scales typography & controls for 4K TVs or compact tiles (Ctrl++ / Ctrl+- / Ctrl+0)")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontCaption
                    color: theme.mutedText
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }

            RowLayout {
                spacing: Tokens.spaceSm
                Layout.alignment: settingsSheet.width < 480 ? Qt.AlignLeft : Qt.AlignVCenter

                ActionButton {
                    variant: "subtle"
                    text: "−"
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    onClicked: backend.zoomOut()
                }

                Text {
                    Layout.preferredWidth: 44
                    horizontalAlignment: Text.AlignHCenter
                    text: Math.round(backend.uiZoom * 100) + "%"
                    font.family: Tokens.monoFamily
                    font.pixelSize: Tokens.fontBodySmall
                    font.weight: Font.DemiBold
                    color: theme.foreground
                }

                ActionButton {
                    variant: "subtle"
                    text: "+"
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    onClicked: backend.zoomIn()
                }

                ActionButton {
                    visible: Math.abs(backend.uiZoom - 1.0) > 0.01
                    variant: "ghost"
                    text: qsTr("Reset")
                    implicitHeight: 30
                    leftPadding: 8
                    rightPadding: 8
                    onClicked: backend.resetZoom()
                }
            }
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

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: theme.hairline
        }

        // Bezz OS Agent configuration card (harness, model, driving mode, permissions)
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: bezzCfgRow.implicitHeight + 18
            radius: theme.controlRadius > 0 ? theme.controlRadius : 8
            color: theme.surface1
            border.width: 1
            border.color: bezz.consentGranted ? theme.accentGlow : theme.hairline

            RowLayout {
                id: bezzCfgRow
                anchors.fill: parent
                anchors.margins: 9
                spacing: Tokens.spaceSm

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: qsTr("Bezz OS Agent permissions")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBody
                        font.weight: Font.Medium
                        color: theme.foreground
                    }

                    Text {
                        Layout.fillWidth: true
                        text: bezz.effectiveHarnessBadge + " · " + bezz.drivingMode
                        font.family: Tokens.monoFamily
                        font.pixelSize: Tokens.fontCaption
                        color: theme.mutedText
                        elide: Text.ElideRight
                    }
                }

                ActionButton {
                    variant: bezz.consentGranted ? "subtle" : "primary"
                    iconName: "shield"
                    text: bezz.consentGranted ? qsTr("Update Grant") : qsTr("Connect Agent")
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    onClicked: {
                        settingsSheet.close()
                        bezzConsentSheet.open()
                    }
                }
            }
        }

        Text {
            text: qsTr("Open-stream connectors (Bezz discovery)")
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontBodySmall
            font.weight: Font.DemiBold
            color: theme.secondaryText
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("YouTube (yt-dlp + Atom RSS)")
            description: qsTr("Search YouTube and resolve fresh playback URLs just-in-time")
            checked: bezz.youtubeEnabled
            onToggled: function(val) { bezz.youtubeEnabled = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("PeerTube / SepiaSearch (Fediverse)")
            description: qsTr("Keyless federated search streaming direct HLS master.m3u8")
            checked: bezz.peertubeEnabled
            onToggled: function(val) { bezz.peertubeEnabled = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("Internet Archive (archive.org)")
            description: qsTr("Public-domain cinema, sci-fi, concerts, and archival collections")
            checked: bezz.archiveEnabled
            onToggled: function(val) { bezz.archiveEnabled = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("NASA Image & Video Library")
            description: qsTr("Public-domain 1080p/4K spacewalks, launches, and Earth views")
            checked: bezz.nasaEnabled
            onToggled: function(val) { bezz.nasaEnabled = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("media.ccc.de (Open Tech Talks)")
            description: qsTr("Keyless Linux, security, and Chaos Communication Congress talks")
            checked: bezz.cccEnabled
            onToggled: function(val) { bezz.cccEnabled = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("iptv-org (Legal Free-to-Air Live TV)")
            description: qsTr("Locally cached directory of public legal live HLS broadcasts")
            checked: bezz.iptvOrgEnabled
            onToggled: function(val) { bezz.iptvOrgEnabled = val }
        }

        ToggleRow {
            Layout.fillWidth: true
            title: qsTr("Local media library (~/Videos)")
            description: qsTr("Allow Bezz to include local video files from your home folder")
            checked: bezz.localMediaEnabled
            onToggled: function(val) { bezz.localMediaEnabled = val }
        }

        ActionButton {
            variant: "subtle"
            iconName: "refresh"
            text: qsTr("Sync local studio playlists")
            onClicked: backend.syncLocalStudioPlaylists(false)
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

        Flow {
            Layout.fillWidth: true
            Layout.topMargin: Tokens.spaceXs
            spacing: Tokens.spaceSm

            ActionButton {
                variant: "primary"
                text: qsTr("Done")
                onClicked: settingsSheet.close()
            }

            ActionButton {
                variant: "subtle"
                iconName: "layers"
                text: qsTr("Restore default playlists")
                onClicked: backend.restoreDefaultSmartChannels()
            }

            ActionButton {
                visible: backend.customPlaylistCount > 0
                variant: "danger"
                iconName: "trash"
                text: qsTr("Clear custom M3U playlists")
                onClicked: backend.clearCustomPlaylists()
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
            columns: helpSheet.width < 460 ? 1 : 2
            columnSpacing: Tokens.spaceLg
            rowSpacing: Tokens.spaceSm

            Repeater {
                model: [
                    { key: "Enter", desc: qsTr("Watch selected channel") },
                    { key: "Space", desc: qsTr("Play or pause") },
                    { key: "↑ / ↓", desc: qsTr("Previous / next channel") },
                    { key: "← / →", desc: qsTr("Seek VoD ±10s (Shift ±30s)") },
                    { key: "[ / ]", desc: qsTr("VoD playback speed") },
                    { key: "V", desc: qsTr("Toggle closed captions") },
                    { key: "G", desc: qsTr("Toggle channel guide") },
                    { key: "J", desc: qsTr("Ask Bezz AI curator") },
                    { key: "Shift+J", desc: qsTr("Bezz OS Agent permissions") },
                    { key: "Ctrl+K", desc: qsTr("Command palette") },
                    { key: "E", desc: qsTr("Edit smart playlist") },
                    { key: "Ctrl+Z", desc: qsTr("Undo playlist edit") },
                    { key: "Ctrl+±", desc: qsTr("Scale UI zoom") },
                    { key: "Shift+N", desc: qsTr("Next smart track") },
                    { key: "/", desc: qsTr("Filter channels") },
                    { key: "F", desc: qsTr("Toggle fullscreen") },
                    { key: "H", desc: qsTr("Back to Home") },
                    { key: "X", desc: qsTr("Minimize UI / Zen mode") },
                    { key: "Z", desc: qsTr("Full-bleed fill / aspect fit") },
                    { key: "P", desc: qsTr("Toggle mini player") },
                    { key: "B", desc: qsTr("Toggle ambient glow") },
                    { key: "I", desc: qsTr("Toggle stream telemetry") },
                    { key: "M", desc: qsTr("Mute or unmute player") },
                    { key: "- / + / 0", desc: qsTr("Player volume / reset 100%") },
                    { key: "R", desc: qsTr("Reload stream") },
                    { key: "C", desc: qsTr("Cast to TV or screen") },
                    { key: "U", desc: qsTr("Have a video to share? (Upload)") },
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
