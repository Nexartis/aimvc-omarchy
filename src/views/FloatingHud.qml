import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import OmarchyUI

// Auto-hiding floating glass cinema HUD (Linear / Apple TV+ aesthetic)
// with Omarchy EdgeScrim readability bands and Mini / PiP compact mode.
Item {
    id: root

    property Item backdropSource: null
    property bool hudVisible: true
    property bool isPlaying: false
    property bool drawerOpen: false
    property bool bezzOpen: false
    property bool statsOpen: false
    property bool miniMode: false
    property bool fullscreen: false
    property bool zenMode: false
    property bool rightToLeft: false
    property int subtitleCount: 0
    property int activeSubtitleIndex: -1

    signal returnHomeRequested()
    signal toggleZenModeRequested()
    signal toggleGuideRequested()
    signal toggleBezzRequested()
    signal togglePlayPauseRequested()
    signal toggleStatsRequested()
    signal toggleMiniModeRequested()
    signal toggleFullscreenRequested()
    signal openCommandPaletteRequested()
    signal openCastRequested()
    signal openSettingsRequested()
    signal openShortcutsRequested()
    signal editActivePlaylistRequested()
    signal seekToMsRequested(double posMs)
    signal toggleSubtitlesRequested()

    readonly property bool showVodScrubber: !root.miniMode && backend.mediaSeekable
                                            && backend.mediaDurationMs > 0 && !backend.currentLive
                                            && !((root.drawerOpen || root.bezzOpen) && root.width < 760)

    function formatClock(ms) {
        const total = Math.max(0, Math.floor(ms / 1000))
        const h = Math.floor(total / 3600)
        const m = Math.floor((total % 3600) / 60)
        const s = total % 60
        const pad = function(n) { return n < 10 ? ("0" + n) : String(n) }
        return h > 0 ? (h + ":" + pad(m) + ":" + pad(s)) : (pad(m) + ":" + pad(s))
    }

    readonly property bool compactWidth: root.width < 640
    readonly property bool veryCompact: root.width < 520
    readonly property bool dockCanOffset: root.width >= 960

    opacity: hudVisible ? 1.0 : 0.0
    visible: opacity > 0.01

    Behavior on opacity {
        NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint }
    }

    // Soft top & bottom gradient scrims when video is playing.
    EdgeScrim {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: root.miniMode ? 52 : 108
        edge: "top"
        tint: "#000000"
        maxOpacity: (backend.playbackRequested && !backend.homeMode) ? 0.68 : 0.0
    }

    EdgeScrim {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: root.miniMode ? 60 : 124
        edge: "bottom"
        tint: "#000000"
        maxOpacity: (backend.playbackRequested && !backend.homeMode) ? 0.78 : 0.0
    }

    // TOP BAR: Channel pill (left) + Quick Actions pill (right)
    RowLayout {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: root.miniMode ? 10 : 18
        spacing: Tokens.spaceMd
        LayoutMirroring.enabled: root.rightToLeft
        LayoutMirroring.childrenInherit: true

        // Active channel floating glass pill with Home button (keeps video playing on the Lunar TV)
        GlassPanel {
            visible: backend.playbackRequested && !backend.homeMode && backend.currentTitle.length > 0
            backdropSource: root.backdropSource
            implicitWidth: Math.min(channelPillRow.implicitWidth + 24, root.width * (root.veryCompact ? 0.62 : 0.56))
            implicitHeight: root.miniMode ? 36 : 44
            cornerRadius: theme.radius > 0 ? Math.min(theme.radius, 22) : 22

            RowLayout {
                id: channelPillRow
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: Tokens.spaceSm
                spacing: Tokens.spaceSm

                IconButton {
                    objectName: "hudHomeButton"
                    iconName: "home"
                    iconSize: root.miniMode ? 14 : 15
                    buttonSize: root.miniMode ? 28 : 34
                    circular: true
                    tooltip: qsTr("Back to Home — keep playing (H)")
                    onClicked: root.returnHomeRequested()
                }

                Rectangle {
                    visible: !root.miniMode
                    implicitWidth: 1
                    implicitHeight: 18
                    color: theme.hairline
                }

                PillBadge {
                    text: backend.currentLive ? "LIVE" : backend.currentBadge
                    variant: backend.currentLive ? "live" : "subtle"
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Text {
                        Layout.fillWidth: true
                        text: backend.currentTitle
                        font.family: Tokens.sansFamily
                        font.pixelSize: root.miniMode ? Tokens.fontBodySmall : Tokens.fontBody
                        font.weight: Font.DemiBold
                        color: theme.foreground
                        elide: Text.ElideRight
                    }

                    Text {
                        visible: !root.miniMode && (backend.currentCategory.length > 0 || backend.currentSmartTrackTitle.length > 0 || backend.liveShowTitle.length > 0)
                        Layout.fillWidth: true
                        text: {
                            if (backend.currentChannelId === "mvc-live" && backend.liveTrackTitle.length > 0)
                                return "♫ " + backend.liveTrackTitle + (backend.liveTrackCreator.length > 0 ? (" · " + backend.liveTrackCreator) : "")
                            if (backend.currentChannelId === "mvc-live" && backend.liveShowTitle.length > 0)
                                return backend.liveShowTitle
                            if (backend.currentIsSmart && backend.currentSmartTrackTitle.length > 0)
                                return backend.currentSmartTrackPosition + " · " + backend.currentSmartTrackTitle
                            return backend.currentCategory
                        }
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: theme.mutedText
                        elide: Text.ElideRight
                    }
                }

                PillBadge {
                    visible: !root.miniMode && !root.compactWidth && backend.videoResolution.length > 0
                    text: backend.videoResolution
                    variant: "mono"
                }

                IconButton {
                    visible: !root.miniMode && !root.veryCompact && backend.currentIsSmart
                    iconName: "edit-3"
                    iconSize: 14
                    buttonSize: 28
                    circular: true
                    tooltip: qsTr("Edit smart playlist (E)")
                    onClicked: root.editActivePlaylistRequested()
                }

                IconButton {
                    visible: !root.miniMode
                    iconName: backend.currentFavorite ? "star-filled" : "star"
                    iconSize: 15
                    buttonSize: 30
                    circular: true
                    active: backend.currentFavorite
                    tooltip: qsTr("Toggle favorite")
                    onClicked: backend.toggleFavorite(backend.currentChannelId)
                }
            }
        }

        Item { Layout.fillWidth: true }

        // Top-right quick utility pill (hidden in mini mode, replaced by restore button)
        GlassPanel {
            visible: !root.miniMode
            backdropSource: root.backdropSource
            implicitWidth: topActionsRow.implicitWidth + 12
            implicitHeight: 42
            cornerRadius: theme.radius > 0 ? Math.min(theme.radius, 21) : 10

            RowLayout {
                id: topActionsRow
                anchors.centerIn: parent
                spacing: 2

                IconButton {
                    iconName: "bot"
                    iconSize: 15
                    buttonSize: 34
                    circular: true
                    active: root.bezzOpen
                    tooltip: qsTr("Ask Bezz curator (J)")
                    onClicked: root.toggleBezzRequested()
                }

                IconButton {
                    visible: !root.veryCompact
                    iconName: "sparkles"
                    iconSize: 15
                    buttonSize: 32
                    circular: true
                    active: backend.ambientMode
                    tooltip: qsTr("Ambient glow (B)")
                    onClicked: backend.ambientMode = !backend.ambientMode
                }

                IconButton {
                    visible: !root.veryCompact
                    iconName: "activity"
                    iconSize: 15
                    buttonSize: 32
                    circular: true
                    active: root.statsOpen
                    tooltip: qsTr("Stream stats (I)")
                    onClicked: root.toggleStatsRequested()
                }

                IconButton {
                    iconName: "command"
                    iconSize: 15
                    buttonSize: 32
                    circular: true
                    tooltip: qsTr("Command palette (Ctrl+K)")
                    onClicked: root.openCommandPaletteRequested()
                }

                IconButton {
                    iconName: "settings"
                    iconSize: 15
                    buttonSize: 32
                    circular: true
                    tooltip: qsTr("Channel settings (S)")
                    onClicked: root.openSettingsRequested()
                }
            }
        }

        // Mini-mode expand button
        GlassPanel {
            visible: root.miniMode
            backdropSource: root.backdropSource
            implicitWidth: 36
            implicitHeight: 36
            cornerRadius: 18

            IconButton {
                anchors.centerIn: parent
                iconName: "fullscreen"
                iconSize: 15
                buttonSize: 30
                circular: true
                tooltip: qsTr("Exit mini player (P)")
                onClicked: root.toggleMiniModeRequested()
            }
        }
    }

    // VOD TIMELINE SCRUBBER PILL (Apple TV+ glass rail, hidden on live 24/7 broadcasts)
    GlassPanel {
        id: vodScrubberPill
        visible: root.showVodScrubber
        backdropSource: root.backdropSource
        anchors.horizontalCenter: transportDock.horizontalCenter
        anchors.bottom: transportDock.top
        anchors.bottomMargin: 8
        implicitWidth: Math.min(Math.max(transportDock.implicitWidth, 420), parent.width - 36)
        implicitHeight: 34
        cornerRadius: theme.radius > 0 ? Math.min(theme.radius, 17) : 10

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 10

            Text {
                text: root.formatClock(seekSlider.pressed ? seekSlider.value : backend.mediaPositionMs)
                font.family: Tokens.monoFamily
                font.pixelSize: 11
                font.weight: Font.Medium
                color: theme.foreground
            }

            Basic.Slider {
                id: seekSlider
                Layout.fillWidth: true
                implicitHeight: 24
                from: 0
                to: Math.max(1, backend.mediaDurationMs)
                value: pressed ? value : backend.mediaPositionMs
                onMoved: seekDebounce.restart()
                onPressedChanged: {
                    if (!pressed) {
                        seekDebounce.stop()
                        root.seekToMsRequested(seekSlider.value)
                    }
                }

                Timer {
                    id: seekDebounce
                    interval: 120
                    repeat: false
                    onTriggered: root.seekToMsRequested(seekSlider.value)
                }

                background: Rectangle {
                    x: seekSlider.leftPadding
                    y: seekSlider.topPadding + seekSlider.availableHeight / 2 - height / 2
                    width: seekSlider.availableWidth
                    height: seekSlider.hovered || seekSlider.pressed ? 6 : 4
                    radius: height / 2
                    color: theme.surfaceRaised
                    Behavior on height { NumberAnimation { duration: Tokens.durationMicro } }

                    // Buffered ghost bar
                    Rectangle {
                        width: Math.min(parent.width, parent.width * Math.max(seekSlider.visualPosition, backend.bufferProgress))
                        height: parent.height
                        radius: parent.radius
                        color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.22)
                    }

                    // Active playback progress fill
                    Rectangle {
                        width: seekSlider.visualPosition * parent.width
                        height: parent.height
                        radius: parent.radius
                        color: theme.accent
                    }
                }

                handle: Rectangle {
                    x: seekSlider.leftPadding + seekSlider.visualPosition * (seekSlider.availableWidth - width)
                    y: seekSlider.topPadding + seekSlider.availableHeight / 2 - height / 2
                    width: seekSlider.hovered || seekSlider.pressed ? 14 : 10
                    height: width
                    radius: width / 2
                    color: theme.foreground
                    border.width: 2
                    border.color: theme.accent
                    Behavior on width { NumberAnimation { duration: Tokens.durationMicro } }
                }
            }

            Text {
                text: root.formatClock(backend.mediaDurationMs)
                font.family: Tokens.monoFamily
                font.pixelSize: 11
                color: theme.mutedText
            }
        }
    }

    // BOTTOM FLOATING GLASS TRANSPORT DOCK
    GlassPanel {
        id: transportDock
        visible: !((root.drawerOpen || root.bezzOpen) && root.width < 760)
        backdropSource: root.backdropSource
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: {
            if (root.miniMode || !root.dockCanOffset)
                return 0
            if (root.bezzOpen && !root.drawerOpen)
                return root.rightToLeft ? 196 : -196
            if (root.drawerOpen && !root.bezzOpen)
                return root.rightToLeft ? -176 : 176
            return 0
        }
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.miniMode ? 10 : 20
        implicitWidth: Math.min(dockRow.implicitWidth + 20, parent.width - 24)
        implicitHeight: root.miniMode ? 44 : 54
        cornerRadius: theme.radius > 0 ? Math.min(theme.radius, 27) : 12

        Behavior on anchors.horizontalCenterOffset {
            NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint }
        }

        RowLayout {
            id: dockRow
            anchors.centerIn: parent
            spacing: root.miniMode ? 4 : 6
            LayoutMirroring.enabled: root.rightToLeft
            LayoutMirroring.childrenInherit: true

            IconButton {
                visible: !root.miniMode
                iconName: "guide"
                iconSize: 16
                buttonSize: 36
                circular: true
                active: root.drawerOpen
                tooltip: qsTr("Toggle channel guide (G)")
                onClicked: root.toggleGuideRequested()
            }

            Rectangle {
                visible: !root.miniMode
                implicitWidth: 1
                implicitHeight: 20
                color: theme.hairline
            }

            IconButton {
                iconName: "skip-back"
                iconSize: 15
                buttonSize: root.miniMode ? 32 : 36
                circular: true
                tooltip: qsTr("Previous channel (PgUp)")
                onClicked: backend.previousChannel()
            }

            IconButton {
                objectName: "playPauseButton"
                iconName: root.isPlaying ? "pause" : "play"
                iconSize: root.miniMode ? 15 : 17
                buttonSize: root.miniMode ? 34 : 40
                circular: true
                prominent: true
                tooltip: qsTr("Play or pause (Space)")
                onClicked: root.togglePlayPauseRequested()
            }

            IconButton {
                iconName: "skip-forward"
                iconSize: 15
                buttonSize: root.miniMode ? 32 : 36
                circular: true
                tooltip: qsTr("Next channel (PgDn)")
                onClicked: backend.nextChannel()
            }

            IconButton {
                visible: !root.miniMode && backend.currentIsSmart
                iconName: "layers"
                iconSize: 15
                buttonSize: 34
                circular: true
                active: true
                tooltip: qsTr("Next smart track (Shift+N)")
                onClicked: backend.skipSmartTrack()
            }

            Rectangle {
                implicitWidth: 1
                implicitHeight: 20
                color: theme.hairline
            }

            IconButton {
                iconName: backend.muted || backend.volume <= 0.01 ? "volume-muted" : "volume"
                iconSize: 16
                buttonSize: root.miniMode ? 32 : 36
                circular: true
                active: backend.muted
                tooltip: qsTr("Mute or unmute (M)")
                onClicked: backend.muted = !backend.muted
            }

            // Custom sleek volume slider (zero Material chrome; hides on narrow tiles where wheel-volume shines)
            Basic.Slider {
                id: volSlider
                visible: !root.miniMode && !root.compactWidth
                from: 0.0
                to: 1.0
                value: backend.muted ? 0.0 : backend.volume
                implicitWidth: 82
                implicitHeight: 28
                onMoved: {
                    if (backend.muted && value > 0.01)
                        backend.muted = false
                    backend.volume = value
                }

                background: Rectangle {
                    x: volSlider.leftPadding
                    y: volSlider.topPadding + volSlider.availableHeight / 2 - height / 2
                    width: volSlider.availableWidth
                    height: 4
                    radius: 2
                    color: theme.surfaceRaised

                    Rectangle {
                        width: volSlider.visualPosition * parent.width
                        height: parent.height
                        radius: 2
                        color: theme.accent
                    }
                }

                handle: Rectangle {
                    x: volSlider.leftPadding + volSlider.visualPosition * (volSlider.availableWidth - width)
                    y: volSlider.topPadding + volSlider.availableHeight / 2 - height / 2
                    width: 12
                    height: 12
                    radius: 6
                    color: theme.foreground
                    border.width: 1
                    border.color: theme.canvas
                }
            }

            Rectangle {
                visible: !root.miniMode
                implicitWidth: 1
                implicitHeight: 20
                color: theme.hairline
            }

            IconButton {
                visible: !root.miniMode && !root.veryCompact
                iconName: "refresh"
                iconSize: 15
                buttonSize: 36
                circular: true
                tooltip: qsTr("Reload stream (R)")
                onClicked: backend.reloadCurrent()
            }

            // Full-bleed Fill / Original Fit aspect toggle (ideal for vertical splits & non-16:9 tiles)
            Rectangle {
                id: fillPill
                visible: !root.miniMode && !root.veryCompact
                implicitWidth: fillLbl.implicitWidth + 14
                implicitHeight: 28
                radius: 14
                color: backend.fillScreen ? theme.accentSoft : (fillHover.hovered ? theme.surface2 : "transparent")
                border.width: 1
                border.color: backend.fillScreen ? theme.accent : theme.hairline

                Text {
                    id: fillLbl
                    anchors.centerIn: parent
                    text: backend.fillScreen ? qsTr("FILL") : qsTr("FIT")
                    font.family: Tokens.monoFamily
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    color: backend.fillScreen ? theme.accent : theme.foreground
                }

                HoverHandler {
                    id: fillHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    onTapped: backend.fillScreen = !backend.fillScreen
                }
                Basic.ToolTip.visible: fillHover.hovered
                Basic.ToolTip.delay: 500
                Basic.ToolTip.text: qsTr("Toggle full-bleed fill / aspect fit (Z)")
            }

            // VoD playback speed pill (cycles 1× -> 1.25× -> 1.5× -> 2× -> 0.75×)
            Rectangle {
                id: speedPill
                visible: !root.miniMode && !root.compactWidth && backend.mediaSeekable && !backend.currentLive
                implicitWidth: speedLbl.implicitWidth + 14
                implicitHeight: 28
                radius: 14
                color: backend.playbackRate !== 1.0 ? theme.accentSoft : (speedHover.hovered ? theme.surface2 : "transparent")
                border.width: 1
                border.color: backend.playbackRate !== 1.0 ? theme.accent : theme.hairline

                Text {
                    id: speedLbl
                    anchors.centerIn: parent
                    text: Number(backend.playbackRate.toFixed(2)) + "×"
                    font.family: Tokens.monoFamily
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    color: backend.playbackRate !== 1.0 ? theme.accent : theme.foreground
                }

                HoverHandler {
                    id: speedHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    onTapped: backend.cyclePlaybackRate()
                }
                Basic.ToolTip.visible: speedHover.hovered
                Basic.ToolTip.delay: 500
                Basic.ToolTip.text: qsTr("Playback speed ([ / ])")
            }

            // Closed captions toggle pill (only shown when subtitle tracks exist)
            Rectangle {
                id: ccPill
                visible: !root.miniMode && root.subtitleCount > 0
                implicitWidth: ccLbl.implicitWidth + 14
                implicitHeight: 28
                radius: 14
                color: root.activeSubtitleIndex >= 0 ? theme.accentSoft : (ccHover.hovered ? theme.surface2 : "transparent")
                border.width: 1
                border.color: root.activeSubtitleIndex >= 0 ? theme.accent : theme.hairline

                Text {
                    id: ccLbl
                    anchors.centerIn: parent
                    text: "CC"
                    font.family: Tokens.monoFamily
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    color: root.activeSubtitleIndex >= 0 ? theme.accent : theme.foreground
                }

                HoverHandler {
                    id: ccHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    onTapped: root.toggleSubtitlesRequested()
                }
                Basic.ToolTip.visible: ccHover.hovered
                Basic.ToolTip.delay: 500
                Basic.ToolTip.text: qsTr("Toggle captions (V)")
            }

            IconButton {
                visible: !root.miniMode
                iconName: "cast"
                iconSize: 15
                buttonSize: 36
                circular: true
                active: castManager.casting
                tooltip: castManager.casting
                         ? qsTr("Casting to %1 (C)").arg(castManager.activeDeviceName)
                         : qsTr("Cast to TV or screen (C)")
                onClicked: root.openCastRequested()
            }

            IconButton {
                objectName: "hudZenButton"
                visible: !root.miniMode
                iconName: "eye-off"
                iconSize: 15
                buttonSize: 36
                circular: true
                active: root.zenMode
                tooltip: qsTr("Minimize UI — player only (X)")
                onClicked: root.toggleZenModeRequested()
            }

            IconButton {
                visible: !root.miniMode && !root.veryCompact
                iconName: "pip"
                iconSize: 15
                buttonSize: 36
                circular: true
                active: root.miniMode
                tooltip: qsTr("Mini player (P)")
                onClicked: root.toggleMiniModeRequested()
            }

            IconButton {
                visible: !root.miniMode
                iconName: root.fullscreen ? "minimize" : "fullscreen"
                iconSize: 15
                buttonSize: 36
                circular: true
                active: root.fullscreen
                tooltip: qsTr("Toggle fullscreen (F)")
                onClicked: root.toggleFullscreenRequested()
            }

            IconButton {
                visible: !root.miniMode && !root.compactWidth
                iconName: "keyboard"
                iconSize: 15
                buttonSize: 34
                circular: true
                tooltip: qsTr("Keyboard shortcuts (?)")
                onClicked: root.openShortcutsRequested()
            }
        }
    }
}
