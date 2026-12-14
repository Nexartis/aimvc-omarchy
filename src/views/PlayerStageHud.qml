import QtQuick
import QtQuick.Layouts
import "../OmarchyUI"

// Unified Auto-Hiding Liquid Glass Player Stage HUD.
// Replaces both ViewfinderHud and FloatingHud so ALL video controls live strictly
// on the player in every view (Launch Stage, Edge-to-Edge Cinema, Fullscreen, Zen).
// Appears on pointer motion over the stage and dissolves cleanly with Qt.BlankCursor when idle.
Item {
    id: root

    property Item backdropSource: null
    property bool hudVisible: true
    property bool isPlaying: false
    property bool launchStageActive: false
    property bool fullscreenMode: false
    property bool drawerOpen: false
    property real rightClearance: 68
    property bool isCastActive: false

    readonly property bool controlsHovered: topWhisperHover.hovered || bottomCapsuleHover.hovered

    readonly property bool isOcme: backend.currentIsOcme
    readonly property bool isLiveNow: backend.currentLive && backend.liveOnAir && backend.liveChannelMode !== "test"
    readonly property string currentAccentHex: {
        const _id = backend.currentChannelId
        const _len = backend.ocmeChannels.length
        void _len
        if (!_id || _id.length === 0)
            return ""
        const details = backend.channelDetails(_id)
        const raw = details && details.accentColor ? String(details.accentColor).trim() : ""
        return /^#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(raw) ? raw : ""
    }
    readonly property bool hasChannelAccent: currentAccentHex.length > 0
    readonly property color channelAccent: {
        if (!hasChannelAccent)
            return theme.accent
        return Qt.color(currentAccentHex.length === 9 ? currentAccentHex.slice(0, 7) : currentAccentHex)
    }
    readonly property var showrunner: backend.liveShowrunner || ({})
    readonly property bool hasShowrunner: isOcme && ((showrunner.name && showrunner.name.length > 0)
                                                     || (showrunner.domain && showrunner.domain.length > 0))
    readonly property bool didVerified: !!(showrunner.didVerified)

    readonly property string activeHeadline: {
        if (isOcme && backend.liveShowTitle.length > 0)
            return backend.liveShowTitle
        if (backend.currentIsSmart && backend.currentSmartTrackTitle.length > 0)
            return backend.currentSmartTrackTitle
        return backend.currentTitle
    }

    readonly property string aspectLabel: {
        if (backend.aspectMode === 1)
            return qsTr("Fill")
        if (backend.aspectMode === 2)
            return qsTr("Matte")
        return qsTr("Ambient")
    }

    readonly property real progressRatio: {
        if (isLiveNow && backend.liveProgress > 0)
            return Math.max(0.0, Math.min(1.0, backend.liveProgress))
        if (backend.mediaDurationMs > 0)
            return Math.max(0.0, Math.min(1.0, backend.mediaPositionMs / backend.mediaDurationMs))
        return 0.0
    }

    function fmtMs(ms) {
        const s = Math.max(0, Math.floor(ms / 1000))
        const h = Math.floor(s / 3600)
        const m = Math.floor((s % 3600) / 60)
        const sec = s % 60
        const pad = function(n) { return n < 10 ? ("0" + n) : String(n) }
        return h > 0 ? (h + ":" + pad(m) + ":" + pad(sec)) : (m + ":" + pad(sec))
    }

    readonly property string startClockLabel: {
        if (isLiveNow && backend.liveSlotStartTime.length > 0)
            return backend.liveSlotStartTime
        if (backend.mediaDurationMs > 0)
            return fmtMs(backend.mediaPositionMs)
        return isLiveNow ? qsTr("LIVE") : "0:00"
    }

    readonly property string endClockLabel: {
        if (isLiveNow && backend.liveSlotEndTime.length > 0) {
            const pct = Math.round(progressRatio * 100)
            return pct > 0 ? (backend.liveSlotEndTime + " · " + pct + "%") : backend.liveSlotEndTime
        }
        if (backend.mediaDurationMs > 0)
            return fmtMs(backend.mediaDurationMs)
        return ""
    }

    signal togglePlayRequested()
    signal previousRequested()
    signal nextRequested()
    signal seekToMsRequested(real ms)
    signal toggleLaunchStageRequested()
    signal openExplorerRequested()
    signal openCastRequested()
    signal toggleCompactRequested()
    signal toggleFullscreenRequested()

    // Subtle cinema gradient vignettes for guaranteed Liquid Glass legibility over bright frames.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: Math.min(110, parent.height * 0.24)
        opacity: root.hudVisible ? 0.85 : 0.0
        visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#a8040308" }
            GradientStop { position: 1.0; color: "#00040308" }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.min(200, parent.height * 0.42)
        opacity: root.hudVisible ? 0.92 : 0.0
        visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00040308" }
            GradientStop { position: 0.55; color: "#78040308" }
            GradientStop { position: 1.0; color: "#cc040308" }
        }
    }

    // =====================================================================
    // TOP WHISPER BAR (Restrained: CH · LIVE · Channel Name + Domain / Morph / Aspect)
    // =====================================================================
    Item {
        id: topWhisperWrap
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 18
        anchors.rightMargin: root.rightClearance
        anchors.topMargin: 16
        height: 32
        opacity: root.hudVisible ? 1.0 : 0.0
        visible: opacity > 0.01

        Behavior on opacity { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
        Behavior on anchors.rightMargin { NumberAnimation { duration: 320; easing.type: Easing.OutExpo } }

        HoverHandler {
            id: topWhisperHover
            blocking: false
        }

        RowLayout {
            anchors.fill: parent
            spacing: 10

            // Left: Minimal Liquid Glass Live Whisper Chip
            GlassPanel {
                backdropSource: root.backdropSource
                cornerRadius: 16
                elevated: false
                implicitHeight: 30
                implicitWidth: Math.min(topWhisperWrap.width * 0.58, liveWhisperRow.implicitWidth + 22)
                fillColor: Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.72)
                borderColor: root.hasChannelAccent
                             ? Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.45)
                             : Qt.rgba(1, 1, 1, 0.16)

                RowLayout {
                    id: liveWhisperRow
                    anchors.fill: parent
                    anchors.leftMargin: 11
                    anchors.rightMargin: 11
                    spacing: 8

                    Text {
                        visible: backend.currentDisplayNumber.length > 0
                        textFormat: Text.PlainText
                        text: backend.currentDisplayNumber
                        font.family: Tokens.monoFamily
                        font.pixelSize: Tokens.fontMeta
                        font.weight: Font.Bold
                        color: root.hasChannelAccent ? Qt.lighter(root.channelAccent, 1.18) : theme.accentBright
                    }

                    RowLayout {
                        visible: root.isLiveNow
                        spacing: 5

                        Rectangle {
                            implicitWidth: 6
                            implicitHeight: 6
                            radius: 3
                            color: Tokens.liveGreen

                            SequentialAnimation on opacity {
                                running: root.isLiveNow && root.hudVisible
                                loops: Animation.Infinite
                                NumberAnimation { to: 0.35; duration: 950; easing.type: Easing.InOutSine }
                                NumberAnimation { to: 1.0; duration: 950; easing.type: Easing.InOutSine }
                            }
                        }

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("LIVE")
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontMicro
                            font.weight: Font.Bold
                            color: Tokens.liveGreen
                        }
                    }

                    Rectangle {
                        implicitWidth: 1
                        implicitHeight: 11
                        color: Qt.rgba(1, 1, 1, 0.16)
                    }

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: backend.currentTitle
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        font.weight: Font.Medium
                        color: theme.foreground
                        elide: Text.ElideRight
                    }

                    AnimatedEq {
                        visible: root.isPlaying
                        running: root.isPlaying && root.hudVisible
                        muted: backend.muted
                        barColor: root.hasChannelAccent ? Qt.lighter(root.channelAccent, 1.18) : theme.accentBright
                        scaleFactor: 0.68
                        bassLevel: backend.audioMeter.active ? backend.audioMeter.bassLevel : -1.0
                        midLevel: backend.audioMeter.active ? backend.audioMeter.midLevel : -1.0
                        highLevel: backend.audioMeter.active ? backend.audioMeter.highLevel : -1.0
                    }
                }
            }

            Item { Layout.fillWidth: true }

            // Right: Broadcaster Domain External Link + Aspect Mode + Launch Stage Morph
            GlassPanel {
                visible: root.isOcme && backend.currentDomain.length > 0 && topWhisperWrap.width >= 520
                backdropSource: root.backdropSource
                cornerRadius: 15
                elevated: false
                implicitHeight: 28
                implicitWidth: domRow.implicitWidth + 18
                fillColor: Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.72)
                borderColor: domMouse.containsMouse ? theme.accent : Qt.rgba(1, 1, 1, 0.16)

                RowLayout {
                    id: domRow
                    anchors.centerIn: parent
                    spacing: 5

                    Text {
                        textFormat: Text.PlainText
                        text: backend.currentDomain
                        font.family: Tokens.monoFamily
                        font.pixelSize: Tokens.fontMeta
                        color: domMouse.containsMouse ? theme.foreground : theme.secondaryText
                    }

                    Text {
                        textFormat: Text.PlainText
                        text: "↗"
                        font.family: Tokens.monoFamily
                        font.pixelSize: Tokens.fontMeta
                        color: theme.accentBright
                    }
                }

                MouseArea {
                    id: domMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.openExternalEcosystemUrl(backend.currentPublicOrigin)
                }
            }

            // Smart Aspect Mode Chip (Ambient Fit / Cinema Fill / Studio Matte)
            GlassPanel {
                visible: !root.launchStageActive && topWhisperWrap.width >= 420
                backdropSource: root.backdropSource
                cornerRadius: 15
                elevated: false
                implicitHeight: 28
                implicitWidth: aspectLbl.implicitWidth + 20
                fillColor: Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.72)
                borderColor: aspectMouse.containsMouse ? theme.accent : Qt.rgba(1, 1, 1, 0.16)

                Text {
                    id: aspectLbl
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: root.aspectLabel
                    font.family: Tokens.monoFamily
                    font.pixelSize: Tokens.fontMeta
                    font.weight: Font.Medium
                    color: aspectMouse.containsMouse ? theme.foreground : theme.secondaryText
                }

                MouseArea {
                    id: aspectMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.cycleAspectMode()
                }
            }

            // Launch Stage <-> Edge-to-Edge Cinema Morph Pill
            GlassPanel {
                visible: !root.fullscreenMode
                backdropSource: root.backdropSource
                cornerRadius: 15
                elevated: false
                implicitHeight: 28
                implicitWidth: morphRow.implicitWidth + 18
                fillColor: root.launchStageActive
                           ? theme.accentSoft
                           : Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.72)
                borderColor: (root.launchStageActive || morphMouse.containsMouse) ? theme.accent : Qt.rgba(1, 1, 1, 0.16)

                RowLayout {
                    id: morphRow
                    anchors.centerIn: parent
                    spacing: 5

                    Icon {
                        name: root.launchStageActive ? "fullscreen" : "home"
                        size: 12
                        color: root.launchStageActive ? theme.accentBright : theme.foreground
                    }

                    Text {
                        visible: topWhisperWrap.width >= 560
                        textFormat: Text.PlainText
                        text: root.launchStageActive ? qsTr("Cinema") : qsTr("Stage")
                        font.family: Tokens.sansFamily
                        font.pixelSize: 10
                        font.weight: Font.Medium
                        color: root.launchStageActive ? theme.accentBright : theme.foreground
                    }
                }

                MouseArea {
                    id: morphMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleLaunchStageRequested()
                }
            }
        }
    }

    // =====================================================================
    // BOTTOM-CENTER FLOATING LIQUID GLASS PLAYER CAPSULE (All Video Controls)
    // =====================================================================
    Item {
        id: capsuleHost
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 18
        anchors.rightMargin: root.rightClearance
        anchors.bottomMargin: 18
        implicitHeight: playerCapsule.implicitHeight
        opacity: root.hudVisible ? 1.0 : 0.0
        visible: opacity > 0.01

        Behavior on opacity { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
        Behavior on anchors.rightMargin { NumberAnimation { duration: 320; easing.type: Easing.OutExpo } }

        GlassPanel {
            id: playerCapsule
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(Tokens.px(652), parent.width)
            implicitHeight: capsuleCol.implicitHeight + 22
            backdropSource: root.backdropSource
            cornerRadius: 20
            elevated: true
            liquidRim: true
            rimOpacity: theme.light ? 0.42 : 0.18
            blurAmount: 0.72
            backdropBlurMax: 48
            backdropSaturation: 0.26
            fillColor: Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.80)
            borderColor: Qt.rgba(1, 1, 1, 0.18)

            HoverHandler {
                id: bottomCapsuleHover
                blocking: false
            }

            ColumnLayout {
                id: capsuleCol
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                anchors.topMargin: 11
                anchors.bottomMargin: 11
                spacing: 8

                // Row 1: Show Title + Clickable Verified Showrunner + Up Next Whisper
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 2

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: root.activeHeadline
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontSubtitle
                            font.weight: Font.DemiBold
                            color: theme.foreground
                            elide: Text.ElideRight
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 6

                            Text {
                                visible: root.hasShowrunner
                                Layout.fillWidth: true
                                Layout.minimumWidth: 40
                                textFormat: Text.PlainText
                                text: (root.showrunner.name || root.showrunner.label || "")
                                      + (root.showrunner.domain ? (" · " + root.showrunner.domain) : "")
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                color: srMouse.containsMouse ? theme.foreground : theme.secondaryText
                                elide: Text.ElideRight

                                MouseArea {
                                    id: srMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.openExplorerRequested()
                                }
                            }

                            RowLayout {
                                visible: root.hasShowrunner && root.didVerified
                                spacing: 3

                                Icon {
                                    name: "check"
                                    size: 11
                                    color: Tokens.liveGreen
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("Verified")
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 9
                                    font.weight: Font.Medium
                                    color: Tokens.liveGreen
                                }
                            }

                            Text {
                                visible: !root.hasShowrunner && backend.currentSubtitle.length > 0
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: backend.currentSubtitle
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                color: theme.secondaryText
                                elide: Text.ElideRight
                            }
                        }
                    }

                    // Up Next whisper (right side of capsule when room permits)
                    ColumnLayout {
                        visible: root.isOcme && backend.liveNextSlotTitle.length > 0 && playerCapsule.width >= 480
                        Layout.maximumWidth: Math.min(185, playerCapsule.width * 0.34)
                        Layout.minimumWidth: 0
                        spacing: 1

                        Text {
                            Layout.alignment: Qt.AlignRight
                            textFormat: Text.PlainText
                            text: qsTr("UP NEXT")
                            font.family: Tokens.monoFamily
                            font.pixelSize: 9
                            font.letterSpacing: 0.6
                            color: theme.mutedText
                        }

                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignRight
                            textFormat: Text.PlainText
                            text: (backend.liveNextSlotTime.length > 0 ? (backend.liveNextSlotTime + " · ") : "")
                                  + backend.liveNextSlotTitle
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            color: theme.secondaryText
                            elide: Text.ElideRight
                        }
                    }
                }

                // Row 2: Thin Liquid Progress / EPG Track
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        textFormat: Text.PlainText
                        text: root.startClockLabel
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        color: theme.mutedText
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 40
                        implicitHeight: 12

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: progMouse.containsMouse && backend.mediaSeekable && !backend.currentLive ? 5 : 3
                            radius: 2
                            color: Qt.rgba(1, 1, 1, 0.16)
                            Behavior on height { NumberAnimation { duration: 120 } }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                width: Math.max(0, Math.min(parent.width, parent.width * root.progressRatio))
                                radius: 2
                                color: theme.accent
                                Behavior on width { SmoothedAnimation { velocity: 600; duration: 280 } }
                            }
                        }

                        MouseArea {
                            id: progMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: backend.mediaSeekable && backend.mediaDurationMs > 0 && !backend.currentLive
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: function(mouse) {
                                if (width > 0 && backend.mediaDurationMs > 0) {
                                    const frac = Math.max(0.0, Math.min(1.0, mouse.x / width))
                                    root.seekToMsRequested(frac * backend.mediaDurationMs)
                                }
                            }
                        }
                    }

                    Text {
                        visible: root.endClockLabel.length > 0
                        textFormat: Text.PlainText
                        text: root.endClockLabel
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        color: theme.mutedText
                    }
                }

                // Row 3: Clean Video Transport Controls (ONLY home for media controls!)
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    // Left: Volume
                    VolumeControl {
                        visible: playerCapsule.width >= 430
                        volume: backend.volume
                        muted: backend.muted
                        compact: playerCapsule.width < 540
                        onMuteToggled: backend.muted = !backend.muted
                        onVolumeEdited: function(v) {
                            if (backend.muted && v > 0)
                                backend.muted = false
                            backend.volume = v
                        }
                    }

                    IconButton {
                        visible: playerCapsule.width < 430
                        iconName: backend.muted ? "volume-muted" : "volume"
                        iconSize: 15
                        buttonSize: 30
                        circular: true
                        tooltip: qsTr("Mute (M)")
                        onClicked: backend.muted = !backend.muted
                    }

                    Item { Layout.fillWidth: true }

                    // Center: Prev · Play/Pause · Next
                    IconButton {
                        iconName: "skip-back"
                        iconSize: 15
                        buttonSize: 32
                        circular: true
                        tooltip: backend.currentIsSmart ? qsTr("Previous Track") : qsTr("Previous Channel")
                        onClicked: root.previousRequested()
                    }

                    Rectangle {
                        implicitWidth: 38
                        implicitHeight: 38
                        radius: 19
                        color: theme.accent
                        scale: playMouse.pressed ? 0.92 : (playMouse.containsMouse ? 1.05 : 1.0)
                        Behavior on scale { NumberAnimation { duration: 110 } }

                        Icon {
                            anchors.centerIn: parent
                            name: root.isPlaying ? "pause" : "play"
                            size: 16
                            color: theme.accentForeground
                        }

                        MouseArea {
                            id: playMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.togglePlayRequested()
                        }
                    }

                    IconButton {
                        iconName: "skip-forward"
                        iconSize: 15
                        buttonSize: 32
                        circular: true
                        tooltip: backend.currentIsSmart ? qsTr("Next Track") : qsTr("Next Channel")
                        onClicked: root.nextRequested()
                    }

                    Item { Layout.fillWidth: true }

                    // Right: Cast · PiP · Fullscreen
                    IconButton {
                        iconName: "cast"
                        iconSize: 15
                        buttonSize: 30
                        circular: true
                        active: root.isCastActive
                        tooltip: qsTr("Cast to TV or Device (C)")
                        onClicked: root.openCastRequested()
                    }

                    IconButton {
                        iconName: "pip"
                        iconSize: 15
                        buttonSize: 30
                        circular: true
                        tooltip: qsTr("Compact Picture-in-Picture (P)")
                        onClicked: root.toggleCompactRequested()
                    }

                    IconButton {
                        iconName: root.fullscreenMode ? "minimize" : "fullscreen"
                        iconSize: 15
                        buttonSize: 30
                        circular: true
                        tooltip: root.fullscreenMode ? qsTr("Exit Fullscreen (F)") : qsTr("Fullscreen (F)")
                        onClicked: root.toggleFullscreenRequested()
                    }
                }
            }
        }
    }
}
