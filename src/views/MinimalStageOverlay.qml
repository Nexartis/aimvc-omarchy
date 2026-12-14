import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import "../OmarchyUI"

// Restrained Minimal & Fullscreen Overlay.
// Visible ONLY when win.minimalPresentation && !win.modalOpen.
// Respects the live stream: hides whisper chrome + switches cursor to Qt.BlankCursor
// after 2400ms of inactivity, waking on >= 2.0px pointer motion.
Item {
    id: root

    property bool active: false
    property bool minimalMode: false
    property bool fullscreenMode: false
    property bool menuOpen: false
    property bool menuOpenedByHover: false
    property bool statsOpen: false
    property bool isPlaying: false
    property bool isBuffering: false
    property Item backdropSource: null

    property bool zapOsdVisible: false
    property bool volOsdVisible: false
    property bool seekOsdVisible: false
    property string seekOsdText: ""
    property bool rightToLeft: false

    property bool awake: false
    property point lastWakePoint: Qt.point(-1000, -1000)

    readonly property alias switcherMenu: minimalChannelMenu

    readonly property bool isOcme: backend.currentIsOcme
    readonly property bool isLiveNow: backend.currentLive && backend.liveOnAir && backend.liveChannelMode !== "test"
    readonly property string activeAccentHex: {
        const _id = backend.currentChannelId
        const _len = backend.ocmeChannels.length
        void _len
        if (!_id || _id.length === 0)
            return ""
        const details = backend.channelDetails(_id)
        const raw = details && details.accentColor ? String(details.accentColor).trim() : ""
        return /^#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(raw) ? raw : ""
    }
    readonly property color channelAccent: {
        if (activeAccentHex.length === 0)
            return theme.accent
        return Qt.color(activeAccentHex.length === 9 ? activeAccentHex.slice(0, 7) : activeAccentHex)
    }

    readonly property bool pausedVisible: backend.playbackRequested && !root.isPlaying
                                          && backend.mainVideoReady && !backend.loading && !root.isBuffering
    readonly property bool controlsHovered: topRightHover.hovered || expandMouse.containsMouse
                                          || whisperHover.hovered || whisperPlayBtn.hovered
                                          || whisperMuteBtn.hovered || minimalChannelMenu.anyHovered
    readonly property bool controlsVisible: root.active && (
        root.awake
        || root.menuOpen
        || root.pausedVisible
        || root.controlsHovered
        || !backend.autoHideHud
    )
    readonly property bool shouldBlankCursor: root.active
                                              && !root.controlsVisible
                                              && !root.menuOpen
                                              && backend.autoHideHud
                                              && (root.isPlaying || (backend.playbackRequested && !root.pausedVisible))

    signal togglePlayRequested()
    signal toggleExpandRequested()
    signal toggleFullscreenRequested()
    signal menuOpenChangedRequested(bool open, bool byHover)

    function wakeOverlay() {
        if (!root.active)
            return
        root.awake = true
        if (backend.autoHideHud && !root.menuOpen && !root.controlsHovered)
            idleHideTimer.restart()
    }

    visible: root.active

    onActiveChanged: {
        if (active) {
            lastWakePoint = Qt.point(-1000, -1000)
            wakeOverlay()
        } else {
            idleHideTimer.stop()
            awake = false
        }
    }

    onMenuOpenChanged: {
        if (menuOpen) {
            idleHideTimer.stop()
            awake = true
        } else if (root.active && backend.autoHideHud && !root.controlsHovered) {
            idleHideTimer.restart()
        }
    }

    onControlsHoveredChanged: {
        if (controlsHovered) {
            idleHideTimer.stop()
            if (root.active)
                root.awake = true
        } else if (root.active && backend.autoHideHud && !root.menuOpen) {
            idleHideTimer.restart()
        }
    }

    Timer {
        id: idleHideTimer
        interval: Tokens.minimalIdleHideMs
        repeat: false
        onTriggered: {
            if (root.active && backend.autoHideHud && !root.menuOpen
                    && !root.controlsHovered && !root.pausedVisible) {
                root.awake = false
            }
        }
    }

    // Background click / double-click surface + idle cursor shape
    MouseArea {
        id: stageMouse
        anchors.fill: parent
        z: 1
        enabled: root.active
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: root.shouldBlankCursor ? Qt.BlankCursor : Qt.ArrowCursor
        onPositionChanged: function(mouse) {
            const dx = mouse.x - root.lastWakePoint.x
            const dy = mouse.y - root.lastWakePoint.y
            if (root.lastWakePoint.x < -500 || (dx * dx + dy * dy >= 4.0)) {
                root.lastWakePoint = Qt.point(mouse.x, mouse.y)
                root.wakeOverlay()
            }
        }
        onClicked: {
            if (root.menuOpen) {
                minimalChannelMenu.closeMenu()
                return
            }
            root.wakeOverlay()
            root.togglePlayRequested()
        }
        onDoubleClicked: {
            root.wakeOverlay()
            root.toggleFullscreenRequested()
        }
    }

    // Subtle edge gradient scrims only while controls are awake
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: Math.min(96, parent.height * 0.22)
        z: 2
        opacity: root.controlsVisible ? 0.72 : 0.0
        visible: opacity > 0.01
        Behavior on opacity { enabled: !Tokens.reducedMotion; NumberAnimation { duration: Tokens.hudFadeMs; easing.type: Easing.OutCubic } }
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#a0040308" }
            GradientStop { position: 1.0; color: "#00040308" }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.min(120, parent.height * 0.28)
        z: 2
        opacity: root.controlsVisible ? 0.76 : 0.0
        visible: opacity > 0.01
        Behavior on opacity { enabled: !Tokens.reducedMotion; NumberAnimation { duration: Tokens.hudFadeMs; easing.type: Easing.OutCubic } }
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00040308" }
            GradientStop { position: 1.0; color: "#b8040308" }
        }
    }

    // =========================================================================
    // TOP-RIGHT CORNER: TopRightChannelMenu + Expand to Full App (X) + Fullscreen (F)
    // =========================================================================
    Item {
        id: topRightCluster
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 16
        anchors.rightMargin: 16
        implicitWidth: topRightRow.implicitWidth
        implicitHeight: topRightRow.implicitHeight
        z: 25
        opacity: root.controlsVisible ? 1.0 : 0.0
        visible: opacity > 0.01
        Behavior on opacity { enabled: !Tokens.reducedMotion; NumberAnimation { duration: Tokens.hudFadeMs; easing.type: Easing.OutCubic } }

        HoverHandler {
            id: topRightHover
            blocking: false
        }

        RowLayout {
            id: topRightRow
            spacing: 8

            TopRightChannelMenu {
                id: minimalChannelMenu
                displayMode: "popover"
                controlledExternally: true
                isActiveTrigger: root.active
                isActiveList: root.active
                open: root.menuOpen
                openedByHover: root.menuOpenedByHover
                compactTrigger: root.width < 520
                compactHeight: false
                showAllChannelsFooter: false
                maxListHeight: Math.max(180, root.height - 132)
                backdropSource: root.backdropSource
                onOpenRequested: function(byHover) {
                    root.menuOpenChangedRequested(true, byHover)
                }
                onCloseRequested: root.menuOpenChangedRequested(false, false)
            }

            // Expand to Full App (X)
            Rectangle {
                id: expandBtn
                objectName: "minimalExpandBtn"
                visible: root.minimalMode
                implicitHeight: 34
                implicitWidth: expandRow.implicitWidth + (root.width >= 480 ? 18 : 12)
                radius: 17
                color: expandMouse.pressed
                       ? Qt.darker(theme.accent, 1.12)
                       : (expandMouse.containsMouse
                          ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.28)
                          : Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.84))
                border.width: 1
                border.color: expandMouse.containsMouse ? theme.accent : Qt.rgba(1, 1, 1, 0.20)

                RowLayout {
                    id: expandRow
                    anchors.centerIn: parent
                    spacing: 6

                    Icon {
                        name: "external-link"
                        size: 13
                        color: theme.foreground
                    }

                    Text {
                        visible: root.width >= 480
                        textFormat: Text.PlainText
                        text: qsTr("Full App")
                        font.family: Tokens.sansFamily
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        color: theme.foreground
                    }
                }

                MouseArea {
                    id: expandMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleExpandRequested()
                }

                Basic.ToolTip.visible: expandMouse.containsMouse
                Basic.ToolTip.delay: 350
                Basic.ToolTip.text: qsTr("Expand to full app (X)")
            }

            // Exit Fullscreen (F) when in fullscreen
            IconButton {
                visible: root.fullscreenMode
                iconName: "minimize"
                iconSize: 14
                buttonSize: 34
                circular: true
                tooltip: qsTr("Exit Fullscreen (F)")
                onClicked: root.toggleFullscreenRequested()
            }
        }
    }

    // =========================================================================
    // BOTTOM-CENTER: Restrained Minimal Whisper Pill (Play/Pause + Mute + CH · Title)
    // =========================================================================
    GlassPanel {
        id: minimalWhisperPill
        objectName: "minimalWhisperPill"
        backdropSource: root.backdropSource
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: 18
        implicitWidth: Math.min(whisperRow.implicitWidth + 20, Math.max(180, root.width - 36))
        implicitHeight: 40
        cornerRadius: 20
        elevated: true
        liquidRim: true
        fillColor: Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.80)
        borderColor: Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.36)
        opacity: root.controlsVisible ? 1.0 : 0.0
        visible: opacity > 0.01
        z: 10
        Behavior on opacity { enabled: !Tokens.reducedMotion; NumberAnimation { duration: Tokens.hudFadeMs; easing.type: Easing.OutCubic } }

        HoverHandler {
            id: whisperHover
            blocking: false
        }

        // Absorb stray clicks/double-clicks on channel label text so they don't leak to stageMouse
        MouseArea {
            id: whisperBgMouse
            anchors.fill: parent
            z: 0
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: Qt.ArrowCursor
            onClicked: function(mouse) {
                root.wakeOverlay()
                mouse.accepted = true
            }
            onDoubleClicked: function(mouse) {
                mouse.accepted = true
            }
        }

        RowLayout {
            id: whisperRow
            z: 1
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 12
            spacing: 6

            IconButton {
                id: whisperPlayBtn
                iconName: root.isPlaying ? "pause" : "play"
                iconSize: 13
                buttonSize: 28
                circular: true
                prominent: true
                tooltip: root.isPlaying ? qsTr("Pause (Space)") : qsTr("Play (Space)")
                onClicked: root.togglePlayRequested()
            }

            IconButton {
                id: whisperMuteBtn
                iconName: backend.muted ? "volume-muted" : "volume"
                iconSize: 13
                buttonSize: 28
                circular: true
                active: backend.muted
                tooltip: backend.muted ? qsTr("Unmute player (M)") : qsTr("Mute player (M)")
                onClicked: backend.muted = !backend.muted
            }

            Rectangle {
                implicitWidth: 1
                implicitHeight: 14
                color: Qt.rgba(1, 1, 1, 0.14)
            }

            Rectangle {
                visible: root.isLiveNow
                implicitWidth: 6
                implicitHeight: 6
                radius: 3
                color: Tokens.liveGreen
            }

            Text {
                Layout.fillWidth: true
                Layout.maximumWidth: Math.max(80, root.width - 150)
                textFormat: Text.PlainText
                text: {
                    const num = backend.currentDisplayNumber
                    const title = backend.currentTitle.length > 0 ? backend.currentTitle : "Omarchy Rocks"
                    return num.length > 0 ? (num + " · " + title) : title
                }
                font.family: Tokens.sansFamily
                font.pixelSize: 12
                font.weight: Font.Medium
                color: theme.foreground
                elide: Text.ElideRight
            }
        }
    }

    // =========================================================================
    // TRANSIENT OSDs & FLOATING STATS (Rendered strictly when !fullAppChromeActive)
    // =========================================================================

    // Channel Zap OSD banner
    GlassPanel {
        id: zapOsd
        backdropSource: root.backdropSource
        anchors.top: parent.top
        anchors.left: root.rightToLeft ? undefined : parent.left
        anchors.right: root.rightToLeft ? parent.right : undefined
        anchors.topMargin: 18
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        implicitWidth: Math.min(zapRow.implicitWidth + 28, Math.max(220, root.width - 36))
        implicitHeight: 54
        fillColor: theme.glassFillStrong
        borderColor: theme.accentGlow
        cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 12
        opacity: (root.active && root.zapOsdVisible) ? 1.0 : 0.0
        visible: opacity > 0.01
        z: 18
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
                          ? (backend.currentDisplayNumber.length > 0
                             ? backend.currentDisplayNumber
                             : ("CH " + String(backend.currentIndex + 1).padStart(2, "0")))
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
                text: backend.currentLive ? qsTr("LIVE") : backend.currentBadge
                variant: backend.currentLive ? "live" : "subtle"
                pulsing: false
            }
        }
    }

    // Player Volume OSD pill
    GlassPanel {
        id: volOsd
        readonly property int volPct: Math.round((backend.muted ? 0.0 : backend.volume) * 100)
        readonly property bool isUnity: !backend.muted && volPct >= 99
        backdropSource: root.backdropSource
        anchors.centerIn: parent
        implicitWidth: Math.min(256, Math.max(180, root.width - 24))
        implicitHeight: 58
        fillColor: theme.glassFillStrong
        borderColor: backend.muted ? theme.liveColor : (isUnity ? theme.glassBorder : theme.accentGlow)
        cornerRadius: 14
        opacity: (root.active && root.volOsdVisible) ? 1.0 : 0.0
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

    // VoD Seek OSD pill
    GlassPanel {
        backdropSource: root.backdropSource
        anchors.centerIn: parent
        implicitWidth: seekOsdLabel.implicitWidth + 32
        implicitHeight: 42
        fillColor: theme.glassFillStrong
        borderColor: theme.accentGlow
        cornerRadius: 21
        opacity: (root.active && root.seekOsdVisible) ? 1.0 : 0.0
        visible: opacity > 0.01
        z: 19
        Behavior on opacity { NumberAnimation { duration: Tokens.durationMicro } }

        Text {
            id: seekOsdLabel
            anchors.centerIn: parent
            text: root.seekOsdText
            font.family: Tokens.monoFamily
            font.pixelSize: 14
            font.weight: Font.Bold
            color: theme.foreground
        }
    }

    // Floating Stream Telemetry ("Stats for Nerds") in Minimal / Fullscreen Mode
    StatsOverlay {
        id: statsOverlay
        objectName: "statsOverlay"
        z: 17
        docked: false
        backdropSource: root.backdropSource
        shown: root.active && root.statsOpen && !root.menuOpen
        anchors.top: parent.top
        anchors.right: root.rightToLeft ? undefined : parent.right
        anchors.left: root.rightToLeft ? parent.left : undefined
        anchors.topMargin: 64
        anchors.rightMargin: 18
        anchors.leftMargin: 18
    }

    // Background non-blocking pointer motion tracker (>= 2.0px deadband) kept at z: 0
    // so controls at z: 10..25 receive hover enter/exit events uninterrupted.
    Item {
        id: motionTracker
        anchors.fill: parent
        z: 0

        HoverHandler {
            id: motionHover
            enabled: root.active
            blocking: false
            onPointChanged: {
                const p = point.position
                if (!hovered && (p.x <= 0 || p.y <= 0 || p.x >= motionTracker.width || p.y >= motionTracker.height))
                    return
                const dx = p.x - root.lastWakePoint.x
                const dy = p.y - root.lastWakePoint.y
                if (root.lastWakePoint.x < -500 || (dx * dx + dy * dy >= 4.0)) {
                    root.lastWakePoint = Qt.point(p.x, p.y)
                    root.wakeOverlay()
                }
            }
        }
    }
}
