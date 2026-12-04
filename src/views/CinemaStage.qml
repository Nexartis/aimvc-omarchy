import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtMultimedia
import OmarchyUI

// Full-bleed cinema playback stage with ambient backlight glow, lazy-loaded
// hardware-accelerated MediaPlayer, and the flagship AIMVC Broadcast Hero.
Item {
    id: root

    property bool rightToLeft: false
    property bool miniMode: false
    property bool isPlaying: false
    property bool isBuffering: false
    property int subtitleCount: 0
    property int activeSubtitleIndex: -1

    signal watchFirstRequested()
    signal openGuideRequested()
    signal openBezzRequested()
    signal openCommandPaletteRequested()
    signal openSettingsRequested()
    signal tuneIndexRequested(int index)
    signal editPlaylistRequested(string channelId)
    signal volumeWheelAdjusted()
    signal seekFeedbackRequested(string label)
    signal stageClicked()
    signal stageDoubleClicked()

    // Forwarded to the lazy MediaPlayer inside the Loader.
    signal togglePlayPauseSignal()
    signal playSignal()
    signal pauseSignal()
    signal seekToMsSignal(double posMs)
    signal seekDeltaMsSignal(double deltaMs)
    signal toggleSubtitlesSignal()

    Rectangle {
        anchors.fill: parent
        color: theme.canvas
    }

    // Flagship AIMVC Moon Astronaut atmospheric backdrop (idle landing only).
    Item {
        anchors.fill: parent
        visible: !backend.playbackRequested && !root.miniMode
        clip: true

        Image {
            anchors.fill: parent
            source: "qrc:/brand/aimvc-moon-hero.jpg"
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            opacity: theme.light ? 0.14 : 0.34
        }

        // Cinematic gradient vignette ensuring razor-sharp foreground contrast
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(theme.canvas.r, theme.canvas.g, theme.canvas.b, theme.light ? 0.80 : 0.72) }
                GradientStop { position: 0.45; color: Qt.rgba(theme.canvas.r, theme.canvas.g, theme.canvas.b, theme.light ? 0.72 : 0.52) }
                GradientStop { position: 1.0; color: Qt.rgba(theme.canvas.r, theme.canvas.g, theme.canvas.b, theme.light ? 0.94 : 0.96) }
            }
        }
    }

    // Silky atmospheric ambient nebula backdrop (softly blurred via MultiEffect).
    Item {
        id: ambientOrbsSource
        anchors.fill: parent
        visible: false

        Rectangle {
            width: Math.min(parent.width, parent.height) * 0.84
            height: width
            radius: width / 2
            x: -width * 0.22
            y: -height * 0.26
            color: theme.accent
            opacity: backend.playbackRequested ? 0.18 : (theme.light ? 0.22 : 0.34)
        }

        Rectangle {
            width: Math.min(parent.width, parent.height) * 0.72
            height: width
            radius: width / 2
            x: parent.width - width * 0.72
            y: parent.height - height * 0.62
            color: theme.colors.cyan || theme.colors.magenta || theme.accent
            opacity: backend.playbackRequested ? 0.14 : (theme.light ? 0.16 : 0.24)
        }
    }

    ShaderEffectSource {
        id: ambientNebulaTex
        visible: false
        sourceItem: ambientOrbsSource
        live: backend.ambientMode && !backend.playbackRequested
        textureSize: Qt.size(240, 140)
    }

    MultiEffect {
        anchors.fill: parent
        source: ambientNebulaTex
        visible: backend.ambientMode
        blurEnabled: true
        blur: 1.0
        blurMax: 64
        opacity: backend.playbackRequested ? 0.35 : 0.85
        Behavior on opacity { NumberAnimation { duration: Tokens.durationSlow } }
    }

    // Live video layer (lazy-loaded so offscreen startup and tests stay fast).
    Loader {
        id: playerLoader
        anchors.fill: parent
        active: backend.playbackRequested && backend.activeStreamUrl.toString().length > 0

        sourceComponent: Item {
            id: videoLayer
            anchors.fill: parent

            MediaPlayer {
                id: mediaPlayer
                source: backend.activeStreamUrl
                playbackRate: backend.currentLive ? 1.0 : backend.playbackRate
                audioOutput: AudioOutput {
                    volume: backend.volume
                    muted: backend.muted
                }
                videoOutput: stageVideoOutput

                function publishTelemetry() {
                    let res = ""
                    const sz = metaData.value(MediaMetaData.Resolution)
                    if (sz && sz.width > 0 && sz.height > 0)
                        res = sz.width + "×" + sz.height
                    const vc = String(metaData.stringValue(MediaMetaData.VideoCodec) || "")
                    const ac = String(metaData.stringValue(MediaMetaData.AudioCodec) || "")
                    backend.updateMediaTelemetry(res, vc, ac, bufferProgress)
                }

                function performSeek(targetMs) {
                    if (!seekable || duration <= 0)
                        return
                    const clamped = Math.max(0, Math.min(duration, Math.round(targetMs)))
                    position = clamped
                    backend.updateMediaTimeline(clamped, duration, seekable, true)
                }

                onSourceChanged: {
                    root.subtitleCount = 0
                    root.activeSubtitleIndex = -1
                    backend.updateMediaTimeline(0, 0, false, false)
                    if (source.toString().length > 0)
                        play()
                }
                onPlaybackStateChanged: {
                    const playingNow = (playbackState === MediaPlayer.PlayingState)
                    root.isPlaying = playingNow
                    backend.playing = playingNow
                    if (playingNow)
                        stallWatchdog.stop()
                }
                onPositionChanged: {
                    backend.updateMediaTimeline(position, duration, seekable, false)
                }
                onDurationChanged: {
                    backend.updateMediaTimeline(position, duration, seekable, false)
                }
                onSeekableChanged: {
                    backend.updateMediaTimeline(position, duration, seekable, false)
                }
                onTracksChanged: {
                    root.subtitleCount = subtitleTracks ? subtitleTracks.length : 0
                    root.activeSubtitleIndex = activeSubtitleTrack
                }
                onActiveSubtitleTrackChanged: {
                    root.activeSubtitleIndex = activeSubtitleTrack
                }
                onMediaStatusChanged: {
                    const stalled = (mediaStatus === MediaPlayer.StalledMedia)
                    const bufferingNow = (mediaStatus === MediaPlayer.BufferingMedia
                                          || mediaStatus === MediaPlayer.StalledMedia
                                          || mediaStatus === MediaPlayer.LoadingMedia)
                    root.isBuffering = bufferingNow && !backend.loading && backend.errorText.length === 0
                    if (stalled && playbackState === MediaPlayer.PlayingState)
                        stallWatchdog.restart()
                    else
                        stallWatchdog.stop()
                    if (mediaStatus === MediaPlayer.EndOfMedia)
                        backend.handleMediaEnded()
                }
                onMetaDataChanged: publishTelemetry()
                onBufferProgressChanged: publishTelemetry()
                onErrorOccurred: function(err, errStr) {
                    stallWatchdog.stop()
                    root.isBuffering = false
                    if (err !== MediaPlayer.NoError)
                        backend.reportPlaybackError(errStr)
                }
                Component.onCompleted: {
                    if (source.toString().length > 0)
                        play()
                }
                Component.onDestruction: {
                    stallWatchdog.stop()
                    root.isPlaying = false
                    root.isBuffering = false
                    root.subtitleCount = 0
                    root.activeSubtitleIndex = -1
                    backend.playing = false
                }
            }

            // Recover automatically if a network stream stays stalled for 14 seconds.
            Timer {
                id: stallWatchdog
                interval: 14000
                repeat: false
                onTriggered: {
                    if (mediaPlayer.mediaStatus === MediaPlayer.StalledMedia)
                        backend.reportPlaybackError(qsTr("Stream stalled — reconnecting"))
                }
            }

            Connections {
                target: root
                function onTogglePlayPauseSignal() {
                    if (mediaPlayer.playbackState === MediaPlayer.PlayingState)
                        mediaPlayer.pause()
                    else
                        mediaPlayer.play()
                }
                function onPlaySignal() { mediaPlayer.play() }
                function onPauseSignal() { mediaPlayer.pause() }
                function onSeekToMsSignal(posMs) { mediaPlayer.performSeek(posMs) }
                function onSeekDeltaMsSignal(deltaMs) {
                    if (!mediaPlayer.seekable || mediaPlayer.duration <= 0)
                        return
                    mediaPlayer.performSeek(mediaPlayer.position + deltaMs)
                    const secs = Math.round(deltaMs / 1000)
                    root.seekFeedbackRequested((secs >= 0 ? "+" : "") + secs + "s")
                }
                function onToggleSubtitlesSignal() {
                    const count = mediaPlayer.subtitleTracks ? mediaPlayer.subtitleTracks.length : 0
                    if (count <= 0)
                        return
                    const nextTrack = mediaPlayer.activeSubtitleTrack + 1 >= count ? -1 : mediaPlayer.activeSubtitleTrack + 1
                    mediaPlayer.activeSubtitleTrack = nextTrack
                    backend.showToast(nextTrack < 0 ? qsTr("Captions off") : qsTr("Captions on (track %1)").arg(nextTrack + 1))
                }
            }

            Connections {
                target: backend
                function onExternalPlayPauseRequested() {
                    if (mediaPlayer.playbackState === MediaPlayer.PlayingState)
                        mediaPlayer.pause()
                    else
                        mediaPlayer.play()
                }
                function onExternalPlayRequested() { mediaPlayer.play() }
                function onExternalPauseRequested() { mediaPlayer.pause() }
                function onExternalSeekRequested(posMs) { mediaPlayer.performSeek(posMs) }
                function onExternalSeekDeltaRequested(deltaMs) { mediaPlayer.performSeek(mediaPlayer.position + deltaMs) }
            }

            ShaderEffectSource {
                id: ambientVideoSource
                visible: false
                sourceItem: stageVideoOutput
                live: backend.ambientMode && stageVideoOutput.visible
                textureSize: Qt.size(160, 90)
            }

            MultiEffect {
                anchors.fill: parent
                anchors.margins: -36
                source: ambientVideoSource
                visible: backend.ambientMode
                blurEnabled: true
                blur: 1.0
                blurMax: 32
                saturation: 0.35
                opacity: 0.42
            }

            VideoOutput {
                id: stageVideoOutput
                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectFit
            }
        }
    }

    // Click / double-click + smooth scroll-wheel volume surfing surface.
    MouseArea {
        anchors.fill: parent
        enabled: backend.playbackRequested
        acceptedButtons: Qt.LeftButton
        onClicked: root.stageClicked()
        onDoubleClicked: root.stageDoubleClicked()
    }

    WheelHandler {
        enabled: backend.playbackRequested
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: function(event) {
            const dy = event.angleDelta.y
            if (Math.abs(dy) < 15)
                return
            const step = dy > 0 ? 0.05 : -0.05
            if (backend.muted && step > 0)
                backend.muted = false
            backend.volume = Math.max(0.0, Math.min(1.0, backend.volume + step))
            root.volumeWheelAdjusted()
        }
    }

    // Flagship AIMVC Broadcast Hero (fluidly scales from 440px quarter-tile up to 4K cinema).
    Flickable {
        id: heroOverlay
        anchors.fill: parent
        visible: !backend.playbackRequested && !root.miniMode
        contentWidth: heroOverlay.width
        contentHeight: Math.max(heroOverlay.height, heroCol.implicitHeight + 96)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height + 2

        ColumnLayout {
            id: heroCol
            x: (heroOverlay.width - width) / 2
            y: Math.max(58, (heroOverlay.height - implicitHeight) / 2)
            width: Math.min(Tokens.px(820), Math.max(280, heroOverlay.width - 40))
            spacing: heroOverlay.height < 520 ? Tokens.spaceMd : Tokens.spaceLg
            LayoutMirroring.enabled: root.rightToLeft
            LayoutMirroring.childrenInherit: true

            // Top AIMVC vector brand lockup
            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spaceMd

                Item {
                    implicitWidth: Tokens.px(116)
                    implicitHeight: Tokens.px(30)

                    Image {
                        id: aimvcMarkImg
                        anchors.fill: parent
                        source: "qrc:/brand/aimvc-horizontal.svg"
                        sourceSize.width: 320
                        sourceSize.height: 80
                        fillMode: Image.PreserveAspectFit
                        visible: false
                    }

                    MultiEffect {
                        anchors.fill: parent
                        source: aimvcMarkImg
                        colorization: 1.0
                        colorizationColor: theme.foreground
                    }
                }

                Rectangle {
                    visible: heroCol.width >= 440
                    implicitWidth: 1
                    implicitHeight: Tokens.px(18)
                    color: theme.hairlineStrong
                }

                Text {
                    visible: heroCol.width >= 440
                    Layout.fillWidth: true
                    text: "OMARCHYTV EDITION"
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontCaption
                    font.weight: Font.Light
                    font.letterSpacing: 3.2
                    color: theme.secondaryText
                    elide: Text.ElideRight
                }
            }

            // Flagship Broadcast Hero Card
            GlassPanel {
                id: featuredPanel
                readonly property int cardPad: heroCol.width < 460 ? Tokens.spaceLg : Tokens.spaceXl
                Layout.fillWidth: true
                implicitHeight: featuredCol.implicitHeight + cardPad * 2
                fillColor: theme.glassFillStrong
                borderColor: theme.glassBorder
                cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 16

                ColumnLayout {
                    id: featuredCol
                    anchors.fill: parent
                    anchors.margins: featuredPanel.cardPad
                    spacing: heroCol.width < 460 ? Tokens.spaceSm : Tokens.spaceMd

                    // Broadcast status ribbon
                    Flow {
                        Layout.fillWidth: true
                        spacing: Tokens.spaceSm

                        PillBadge {
                            text: backend.liveOnAir ? qsTr("NOW STREAMING") : qsTr("READY")
                            variant: "live"
                            pulsing: backend.liveOnAir
                        }

                        PillBadge {
                            text: "24/7 LIVE"
                            variant: "mono"
                        }

                        PillBadge {
                            visible: backend.smartChannelCount > 0
                            text: qsTr("%Ln archives", "", backend.smartChannelCount)
                            variant: "mono"
                        }

                        PillBadge {
                            visible: backend.mvcOrigin.length > 0
                            text: "DEV ORIGIN"
                            variant: "mono"
                        }
                    }

                    // Stacked iconic musicvideochannel.ai broadcast headline
                    Text {
                        Layout.fillWidth: true
                        text: "AI MUSIC\nVIDEO CHANNEL"
                        font.family: Tokens.sansFamily
                        font.pixelSize: Math.round(Math.max(24, Math.min(54, heroCol.width * 0.068)) * Math.min(1.25, Tokens.uiScale))
                        font.weight: Font.ExtraBold
                        font.letterSpacing: -1.2
                        lineHeight: 0.92
                        color: theme.foreground
                    }

                    // Live Now-Playing show + track intelligence from musicvideochannel.ai
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text {
                            Layout.fillWidth: true
                            text: backend.liveShowTitle.length > 0
                                      ? (qsTr("ON AIR · ") + backend.liveShowTitle)
                                      : qsTr("24/7 independent AI music videos, curated live around the clock.")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontSubtitle
                            font.weight: backend.liveShowTitle.length > 0 ? Font.Medium : Font.Light
                            color: theme.foreground
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }

                        Text {
                            visible: backend.liveTrackTitle.length > 0
                                     && (backend.liveTrackTitle !== backend.liveShowTitle || backend.liveTrackCreator.length > 0)
                            Layout.fillWidth: true
                            text: "♫  " + backend.liveTrackTitle
                                  + (backend.liveTrackCreator.length > 0 ? ("  ·  " + backend.liveTrackCreator) : "")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBodySmall
                            font.weight: Font.Light
                            color: theme.secondaryText
                            elide: Text.ElideRight
                        }

                        // Subtle live broadcast progress bar
                        Rectangle {
                            visible: backend.liveProgress > 0.01
                            Layout.fillWidth: true
                            Layout.topMargin: 4
                            implicitHeight: 2
                            radius: 1
                            color: theme.hairline

                            Rectangle {
                                width: parent.width * backend.liveProgress
                                height: parent.height
                                radius: 1
                                color: theme.accent
                            }
                        }
                    }

                    // Primary Broadcast & Personal Archive CTAs
                    Flow {
                        Layout.fillWidth: true
                        Layout.topMargin: Tokens.spaceXs
                        spacing: Tokens.spaceSm

                        ActionButton {
                            objectName: "heroWatchButton"
                            variant: "primary"
                            iconName: "play"
                            text: qsTr("Watch Live")
                            shortcutHint: "Enter"
                            enabled: backend.totalChannelCount > 0
                            onClicked: root.watchFirstRequested()
                        }

                        ActionButton {
                            variant: "subtle"
                            iconName: "guide"
                            text: qsTr("My Archive & Guide")
                            shortcutHint: "G"
                            onClicked: root.openGuideRequested()
                        }

                        ActionButton {
                            variant: "subtle"
                            iconName: "bot"
                            text: qsTr("Ask Bezz")
                            shortcutHint: "J"
                            onClicked: root.openBezzRequested()
                        }

                        ActionButton {
                            variant: "ghost"
                            iconName: "command"
                            text: qsTr("Commands")
                            shortcutHint: "Ctrl+K"
                            onClicked: root.openCommandPaletteRequested()
                        }
                    }
                }
            }

            // Personal VoD Archive & Up Next quick strip
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm
                visible: backend.totalChannelCount > 1

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Tokens.spaceSm

                    Text {
                        text: qsTr("PERSONAL ARCHIVE & CHANNELS")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.px(10)
                        font.weight: Font.Medium
                        font.letterSpacing: 2.2
                        color: theme.mutedText
                    }

                    Item { Layout.fillWidth: true }

                    Text {
                        visible: backend.smartChannelCount > 0 && heroCol.width >= 480
                        text: qsTr("Double-click any archive playlist to edit")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.px(10)
                        color: theme.mutedText
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: heroCol.width < 460 ? 1 : (heroCol.width < 640 ? 2 : 3)
                    columnSpacing: Tokens.spaceMd
                    rowSpacing: Tokens.spaceSm

                    Repeater {
                        model: Math.min(3, backend.totalChannelCount)

                        Rectangle {
                            required property int index
                            readonly property var ch: backend.channels[index]

                            Layout.fillWidth: true
                            implicitHeight: Tokens.px(74)
                            radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                            color: cardMouse.containsMouse ? theme.surfaceRaised : theme.glassFill
                            border.width: 1
                            border.color: cardMouse.containsMouse ? theme.accentGlow : theme.hairline
                            scale: cardMouse.pressed ? 0.98 : (cardMouse.containsMouse ? 1.012 : 1.0)

                            Behavior on color { ColorAnimation { duration: Tokens.durationMicro } }
                            Behavior on border.color { ColorAnimation { duration: Tokens.durationMicro } }
                            Behavior on scale { NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic } }

                            MouseArea {
                                id: cardMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.tuneIndexRequested(index)
                                onDoubleClicked: {
                                    if (ch.kind === "smart")
                                        root.editPlaylistRequested(ch.id)
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: Tokens.spaceMd
                                spacing: Tokens.spaceSm

                                Rectangle {
                                    implicitWidth: Tokens.px(36)
                                    implicitHeight: Tokens.px(36)
                                    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                                    color: ch.live ? theme.accentSoft : theme.surface2

                                    Icon {
                                        anchors.centerIn: parent
                                        name: ch.live ? "radio" : (ch.kind === "smart" ? "layers" : "film")
                                        size: Tokens.px(16)
                                        color: ch.live ? theme.accent : theme.secondaryText
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Text {
                                        Layout.fillWidth: true
                                        text: ch.title
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontBody
                                        font.weight: Font.DemiBold
                                        color: theme.foreground
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: ch.subtitle.length > 0 ? ch.subtitle : ch.category
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontCaption
                                        color: theme.mutedText
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Loading / mid-stream buffering glass pill overlay
    GlassPanel {
        anchors.centerIn: parent
        visible: (backend.loading || root.isBuffering) && backend.errorText.length === 0
        implicitWidth: Math.min(loadingRow.implicitWidth + 44, parent.width - 32)
        implicitHeight: Tokens.px(54)
        fillColor: theme.glassFillStrong
        borderColor: theme.glassBorder
        cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 14

        RowLayout {
            id: loadingRow
            anchors.centerIn: parent
            spacing: Tokens.spaceMd

            Icon {
                name: "refresh"
                size: 18
                color: theme.accent

                RotationAnimator on rotation {
                    from: 0
                    to: 360
                    duration: 1100
                    loops: Animation.Infinite
                    running: backend.loading || root.isBuffering
                }
            }

            Text {
                Layout.maximumWidth: Math.max(120, root.width - 110)
                text: {
                    if (backend.loading)
                        return backend.statusText.length > 0 ? backend.statusText : qsTr("Connecting to channel...")
                    const pct = Math.round(backend.bufferProgress * 100)
                    return pct > 0 && pct < 100 ? qsTr("Buffering %1%...").arg(pct) : qsTr("Buffering stream...")
                }
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontSubtitle
                font.weight: Font.Medium
                color: theme.foreground
                elide: Text.ElideRight
            }
        }
    }

    // Playback / session error overlay
    GlassPanel {
        anchors.centerIn: parent
        visible: backend.errorText.length > 0
        width: Math.min(Tokens.px(460), parent.width - 40)
        implicitHeight: errCol.implicitHeight + 48
        fillColor: theme.glassFillStrong
        borderColor: Qt.rgba(theme.liveColor.r, theme.liveColor.g, theme.liveColor.b, 0.55)
        cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 14

        ColumnLayout {
            id: errCol
            anchors.fill: parent
            anchors.margins: Tokens.spaceXl
            spacing: Tokens.spaceMd

            RowLayout {
                spacing: Tokens.spaceSm
                Icon {
                    name: "alert"
                    size: 20
                    color: theme.liveColor
                }
                Text {
                    text: qsTr("Stream unavailable")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontTitle
                    font.weight: Font.DemiBold
                    color: theme.foreground
                }
            }

            Text {
                Layout.fillWidth: true
                text: backend.errorText
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontBody
                color: theme.secondaryText
                wrapMode: Text.Wrap
            }

            Flow {
                Layout.fillWidth: true
                Layout.topMargin: Tokens.spaceXs
                spacing: Tokens.spaceSm

                ActionButton {
                    variant: "primary"
                    iconName: "refresh"
                    text: qsTr("Retry")
                    onClicked: backend.reloadCurrent()
                }

                ActionButton {
                    visible: backend.currentIsSmart
                    variant: "subtle"
                    iconName: "skip-forward"
                    text: qsTr("Skip track")
                    onClicked: backend.skipSmartTrack()
                }

                ActionButton {
                    variant: "subtle"
                    iconName: "settings"
                    text: qsTr("Channel settings")
                    onClicked: root.openSettingsRequested()
                }
            }
        }
    }
}
