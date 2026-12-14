import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import "../OmarchyUI"

// Dedicated 66px (or 78px when VoD seekable) non-overlapping bottom transport & broadcast info bar.
// Slides cleanly to 0px over 240ms OutCubic when entering Minimal / Fullscreen / Detached PiP.
Item {
    id: root

    property bool active: true
    property bool isPlaying: false
    property int subtitleCount: 0
    property int activeSubtitleIndex: -1
    property bool statsOpen: false
    property bool isCastActive: false

    readonly property bool vodSeekable: backend.mediaSeekable && backend.mediaDurationMs > 0 && !backend.currentLive
    readonly property int expandedHeight: vodSeekable ? 78 : 66
    readonly property int targetHeight: active ? expandedHeight : 0
    property real animatedHeight: targetHeight
    Behavior on animatedHeight {
        enabled: !Tokens.reducedMotion
        NumberAnimation { duration: Tokens.chromeTransitionMs; easing.type: Easing.OutCubic }
    }

    implicitHeight: animatedHeight
    Layout.preferredHeight: animatedHeight
    Layout.minimumHeight: animatedHeight
    Layout.maximumHeight: animatedHeight
    visible: animatedHeight > 0.5
    clip: true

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

    readonly property var showrunner: backend.liveShowrunner || ({})
    readonly property bool hasShowrunner: !!(isOcme && ((showrunner.name && showrunner.name.length > 0)
                                                        || (showrunner.domain && showrunner.domain.length > 0)))
    readonly property bool didVerified: !!(showrunner.didVerified)
    readonly property string activeHeadline: {
        if (isOcme && backend.liveShowTitle.length > 0)
            return backend.liveShowTitle
        if (backend.currentIsSmart && backend.currentSmartTrackTitle.length > 0)
            return backend.currentSmartTrackTitle
        return backend.currentTitle.length > 0 ? backend.currentTitle : "Omarchy Rocks"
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

    signal togglePlayRequested()
    signal previousRequested()
    signal nextRequested()
    signal seekToMsRequested(real ms)
    signal toggleSubtitlesRequested()
    signal toggleStatsRequested()
    signal openExplorerRequested()
    signal openCastRequested()
    signal toggleCompactRequested()
    signal toggleFullscreenRequested()

    Rectangle {
        anchors.fill: parent
        color: theme.railBg

        // Top hairline divider
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: theme.hairline
            z: 2
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            opacity: root.active ? 1.0 : 0.0
            Behavior on opacity {
                enabled: !Tokens.reducedMotion
                NumberAnimation { duration: Tokens.hudFadeMs; easing.type: Easing.OutCubic }
            }

            // Top Edge Scrubber (VoD seekable) OR subtle Live Progress filament
            Item {
                Layout.fillWidth: true
                implicitHeight: root.vodSeekable ? 18 : 3

                // Subtle live slot progress filament
                Rectangle {
                    visible: !root.vodSeekable
                    anchors.fill: parent
                    color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.08)

                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: Math.max(0, Math.min(parent.width, parent.width * root.progressRatio))
                        color: root.channelAccent
                        Behavior on width { SmoothedAnimation { velocity: 600; duration: 280 } }
                    }
                }

                // VoD Seekable Scrubber Bar
                RowLayout {
                    visible: root.vodSeekable
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8

                    Text {
                        textFormat: Text.PlainText
                        text: root.fmtMs(vodScrubber.pressed ? vodScrubber.value : backend.mediaPositionMs)
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        color: theme.secondaryText
                    }

                    Basic.Slider {
                        id: vodScrubber
                        Layout.fillWidth: true
                        implicitHeight: 16
                        from: 0
                        to: Math.max(1, backend.mediaDurationMs)
                        Binding {
                            target: vodScrubber
                            property: "value"
                            value: backend.mediaPositionMs
                            when: !vodScrubber.pressed
                        }
                        onMoved: vodSeekDebounce.restart()
                        onPressedChanged: {
                            if (!pressed) {
                                vodSeekDebounce.stop()
                                root.seekToMsRequested(vodScrubber.value)
                            }
                        }

                        Timer {
                            id: vodSeekDebounce
                            interval: 100
                            repeat: false
                            onTriggered: root.seekToMsRequested(vodScrubber.value)
                        }

                        background: Rectangle {
                            x: vodScrubber.leftPadding
                            y: vodScrubber.topPadding + vodScrubber.availableHeight / 2 - height / 2
                            width: vodScrubber.availableWidth
                            height: (vodScrubber.hovered || vodScrubber.pressed) ? 5 : 3
                            radius: height / 2
                            color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.18)
                            Behavior on height { NumberAnimation { duration: Tokens.durationMicro } }

                            Rectangle {
                                width: Math.min(parent.width, parent.width * Math.max(vodScrubber.visualPosition, backend.bufferProgress))
                                height: parent.height
                                radius: parent.radius
                                color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.24)
                            }

                            Rectangle {
                                width: vodScrubber.visualPosition * parent.width
                                height: parent.height
                                radius: parent.radius
                                color: root.channelAccent
                            }
                        }

                        handle: Rectangle {
                            x: vodScrubber.leftPadding + vodScrubber.visualPosition * (vodScrubber.availableWidth - width)
                            y: vodScrubber.topPadding + vodScrubber.availableHeight / 2 - height / 2
                            width: (vodScrubber.hovered || vodScrubber.pressed) ? 12 : 8
                            height: width
                            radius: width / 2
                            color: theme.foreground
                            border.width: 1.5
                            border.color: root.channelAccent
                            Behavior on width { NumberAnimation { duration: Tokens.durationMicro } }
                        }
                    }

                    Text {
                        textFormat: Text.PlainText
                        text: root.fmtMs(backend.mediaDurationMs)
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        color: theme.mutedText
                    }
                }
            }

            // Main Transport & Broadcast Info Row
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: root.width < 560 ? 8 : 14
                Layout.rightMargin: root.width < 560 ? 8 : 14
                spacing: root.width < 560 ? 6 : 10

                // 1. Left: Broadcast Headline + Showrunner / Verified + Up Next
                RowLayout {
                    visible: root.width >= 560
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.maximumWidth: Math.max(140, Math.round(root.width * 0.36))
                    spacing: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 1

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: root.activeHeadline
                            font.family: Tokens.sansFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: theme.foreground
                            elide: Text.ElideRight
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 5

                            Text {
                                visible: root.hasShowrunner
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                textFormat: Text.PlainText
                                text: (root.showrunner.name || root.showrunner.label || "")
                                      + (root.showrunner.domain ? (" · " + root.showrunner.domain) : "")
                                font.family: Tokens.sansFamily
                                font.pixelSize: 10
                                color: srInfoMouse.containsMouse ? theme.foreground : theme.secondaryText
                                elide: Text.ElideRight

                                MouseArea {
                                    id: srInfoMouse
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
                                    size: 10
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
                                visible: !root.hasShowrunner
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                textFormat: Text.PlainText
                                text: backend.currentSubtitle.length > 0
                                      ? backend.currentSubtitle
                                      : (backend.currentIsSmart ? qsTr("Smart Playlist") : qsTr("Live Broadcast"))
                                font.family: Tokens.sansFamily
                                font.pixelSize: 10
                                color: theme.mutedText
                                elide: Text.ElideRight
                            }
                        }
                    }

                    // UP NEXT whisper (wide windows)
                    ColumnLayout {
                        visible: root.isOcme && backend.liveNextSlotTitle.length > 0 && root.width >= 1040
                        Layout.maximumWidth: 168
                        Layout.minimumWidth: 0
                        spacing: 1

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("UP NEXT")
                            font.family: Tokens.monoFamily
                            font.pixelSize: 9
                            font.letterSpacing: 0.6
                            color: theme.mutedText
                        }

                        Text {
                            Layout.fillWidth: true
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

                Item { Layout.fillWidth: true; Layout.minimumWidth: 2 }

                // 2. Center: Prev · Play/Pause · Next + VolumeControl
                RowLayout {
                    spacing: root.width < 560 ? 4 : 8

                    IconButton {
                        iconName: "skip-back"
                        iconSize: 14
                        buttonSize: 30
                        circular: true
                        tooltip: backend.currentIsSmart ? qsTr("Previous track (Shift+P)") : qsTr("Previous channel (↑)")
                        onClicked: root.previousRequested()
                    }

                    IconButton {
                        id: playPauseBtn
                        objectName: "bottomDockPlayBtn"
                        iconName: root.isPlaying ? "pause" : "play"
                        iconSize: 15
                        buttonSize: 36
                        circular: true
                        prominent: true
                        tooltip: root.isPlaying ? qsTr("Pause (Space)") : qsTr("Play (Space)")
                        onClicked: root.togglePlayRequested()
                    }

                    IconButton {
                        iconName: "skip-forward"
                        iconSize: 14
                        buttonSize: 30
                        circular: true
                        tooltip: backend.currentIsSmart ? qsTr("Next track (Shift+N)") : qsTr("Next channel (↓)")
                        onClicked: root.nextRequested()
                    }

                    VolumeControl {
                        compact: root.width < 900
                        showSlider: root.width >= 760
                        sliderWidth: root.width >= 1080 ? 78 : 58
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
                }

                Item { Layout.fillWidth: true; Layout.minimumWidth: 2 }

                // 3. Right: Contextual Rate / Captions · Stats (I) · Aspect (Z) · Cast (C) · PiP (P) · Fullscreen (F)
                RowLayout {
                    spacing: root.width < 560 ? 3 : 5

                    // VoD playback speed chip
                    Rectangle {
                        visible: root.vodSeekable && root.width >= 720
                        implicitWidth: rateLbl.implicitWidth + 12
                        implicitHeight: 26
                        radius: 13
                        color: rateMouse.containsMouse ? theme.surface2 : theme.surface1
                        border.width: 1
                        border.color: rateMouse.containsMouse ? theme.accent : theme.hairline

                        Text {
                            id: rateLbl
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: backend.playbackRate.toFixed(backend.playbackRate % 1 === 0 ? 0 : 2) + "×"
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            font.weight: Font.Medium
                            color: theme.secondaryText
                        }

                        MouseArea {
                            id: rateMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.cyclePlaybackRate()
                        }

                        Basic.ToolTip.visible: rateMouse.containsMouse
                        Basic.ToolTip.delay: 350
                        Basic.ToolTip.text: qsTr("VoD playback speed ([ / ])")
                    }

                    // Captions toggle chip
                    Rectangle {
                        visible: root.subtitleCount > 0 && root.width >= 680
                        implicitWidth: ccLbl.implicitWidth + 12
                        implicitHeight: 26
                        radius: 13
                        color: root.activeSubtitleIndex >= 0
                               ? theme.accentSoft
                               : (ccMouse.containsMouse ? theme.surface2 : theme.surface1)
                        border.width: 1
                        border.color: root.activeSubtitleIndex >= 0 ? theme.accent : theme.hairline

                        Text {
                            id: ccLbl
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: "CC"
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            color: root.activeSubtitleIndex >= 0 ? theme.accentBright : theme.secondaryText
                        }

                        MouseArea {
                            id: ccMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.toggleSubtitlesRequested()
                        }

                        Basic.ToolTip.visible: ccMouse.containsMouse
                        Basic.ToolTip.delay: 350
                        Basic.ToolTip.text: qsTr("Toggle closed captions (V)")
                    }

                    // Stats for Nerds (I)
                    IconButton {
                        objectName: "bottomDockStatsBtn"
                        iconName: "activity"
                        iconSize: 14
                        buttonSize: 28
                        circular: true
                        active: root.statsOpen
                        tooltip: qsTr("Stream telemetry (I)")
                        onClicked: root.toggleStatsRequested()
                    }

                    // Aspect cycle (Z)
                    Rectangle {
                        visible: root.width >= 880
                        implicitWidth: aspectChipLbl.implicitWidth + 14
                        implicitHeight: 26
                        radius: 13
                        color: aspectChipMouse.containsMouse ? theme.surface2 : theme.surface1
                        border.width: 1
                        border.color: aspectChipMouse.containsMouse ? theme.accent : theme.hairline

                        Text {
                            id: aspectChipLbl
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: root.aspectLabel
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            font.weight: Font.Medium
                            color: aspectChipMouse.containsMouse ? theme.foreground : theme.secondaryText
                        }

                        MouseArea {
                            id: aspectChipMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.cycleAspectMode()
                        }

                        Basic.ToolTip.visible: aspectChipMouse.containsMouse
                        Basic.ToolTip.delay: 350
                        Basic.ToolTip.text: qsTr("Aspect mode: %1 (Z)").arg(root.aspectLabel)
                    }

                    IconButton {
                        visible: root.width >= 500 && root.width < 880
                        iconName: "tv"
                        iconSize: 14
                        buttonSize: 28
                        circular: true
                        tooltip: qsTr("Aspect mode: %1 (Z)").arg(root.aspectLabel)
                        onClicked: backend.cycleAspectMode()
                    }

                    // Cast (C)
                    IconButton {
                        visible: root.width >= 520
                        iconName: "cast"
                        iconSize: 14
                        buttonSize: 28
                        circular: true
                        active: root.isCastActive
                        tooltip: qsTr("Cast to TV or screen (C)")
                        onClicked: root.openCastRequested()
                    }

                    // Detached PiP (P)
                    IconButton {
                        iconName: "pip"
                        iconSize: 14
                        buttonSize: 28
                        circular: true
                        tooltip: qsTr("Toggle floating PiP window (P)")
                        onClicked: root.toggleCompactRequested()
                    }

                    // Fullscreen (F)
                    IconButton {
                        iconName: "fullscreen"
                        iconSize: 14
                        buttonSize: 28
                        circular: true
                        tooltip: qsTr("Toggle fullscreen (F)")
                        onClicked: root.toggleFullscreenRequested()
                    }
                }
            }
        }
    }
}
