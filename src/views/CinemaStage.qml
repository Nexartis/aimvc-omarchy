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
    signal openCastRequested()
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

    // Living GPU-textured Mandelbrot micro-detail gradient swirl backdrop (idle canvas).
    // qmllint disable import unresolved-type
    FractalBackdrop {
        id: fractalSwirl
        anchors.fill: parent
        visible: !backend.playbackRequested && !root.miniMode
        running: visible && backend.ambientMode
        baseColor: theme.canvas
        accentColor: theme.accent
        secondaryColor: theme.colors.cyan || theme.colors.magenta || theme.accent
        lightMode: theme.light
        intensity: backend.ambientMode ? 1.0 : 0.45
    }
    // qmllint enable import unresolved-type

    // Subtle AIMVC Moon Astronaut atmospheric texture blended delicately over the swirl.
    Item {
        anchors.fill: parent
        visible: !backend.playbackRequested && !root.miniMode
        clip: true

        Image {
            anchors.fill: parent
            source: "qrc:/brand/aimvc-moon-hero.jpg"
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            opacity: theme.light ? 0.08 : 0.16
        }

        // Cinematic bottom-weighted readability scrim so floating TV typography pops effortlessly.
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(theme.canvas.r, theme.canvas.g, theme.canvas.b, theme.light ? 0.36 : 0.28) }
                GradientStop { position: 0.48; color: Qt.rgba(theme.canvas.r, theme.canvas.g, theme.canvas.b, theme.light ? 0.24 : 0.18) }
                GradientStop { position: 1.0; color: Qt.rgba(theme.canvas.r, theme.canvas.g, theme.canvas.b, theme.light ? 0.86 : 0.88) }
            }
        }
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
                onPositionChanged: function(pos) {
                    backend.updateMediaTimeline(pos, duration, seekable, false)
                }
                onDurationChanged: function(dur) {
                    backend.updateMediaTimeline(position, dur, seekable, false)
                }
                onSeekableChanged: function(isSeekable) {
                    backend.updateMediaTimeline(position, duration, isSeekable, false)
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
                fillMode: backend.fillScreen ? VideoOutput.PreserveAspectCrop : VideoOutput.PreserveAspectFit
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

    // TV-First Minimal Floating Landing Canvas (adapts smoothly to vertical splits,
    // square quarter-tiles, mobile portraits, desktop monitors, and 4K TVs).
    Flickable {
        id: heroOverlay
        anchors.fill: parent
        opacity: (!backend.playbackRequested && !root.miniMode) ? 1.0 : 0.0
        visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutCubic } }
        readonly property bool portraitLike: height > width * 1.08 || width < 560
        readonly property bool tightTile: height < 460
        readonly property int safeMargin: width < 520 ? 18 : 28
        contentWidth: heroOverlay.width
        contentHeight: Math.max(heroOverlay.height, heroCol.implicitHeight + safeMargin * 2 + 56)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height + 2

        ColumnLayout {
            id: heroCol
            x: (heroOverlay.width - width) / 2
            y: heroOverlay.tightTile
               ? 72
               : Math.max(74, heroOverlay.height - implicitHeight - (heroOverlay.portraitLike ? 28 : 42))
            width: Math.min(Tokens.px(940), Math.max(260, heroOverlay.width - heroOverlay.safeMargin * 2))
            spacing: heroOverlay.tightTile ? Tokens.spaceMd : Tokens.spaceLg
            LayoutMirroring.enabled: root.rightToLeft
            LayoutMirroring.childrenInherit: true

            // Minimal floating TV brand & live status eyebrow (no heavy boxed chrome)
            Flow {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                Item {
                    implicitWidth: Tokens.px(96)
                    implicitHeight: Tokens.px(25)

                    Image {
                        id: aimvcMarkImg
                        anchors.fill: parent
                        source: "qrc:/brand/aimvc-horizontal.svg"
                        sourceSize.width: 280
                        sourceSize.height: 70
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

                PillBadge {
                    text: backend.liveOnAir ? qsTr("NOW STREAMING") : qsTr("READY")
                    variant: "live"
                    pulsing: backend.liveOnAir
                }

                PillBadge {
                    visible: heroCol.width >= 380
                    text: "24/7 LIVE"
                    variant: "mono"
                }

                PillBadge {
                    visible: backend.smartChannelCount > 0 && heroCol.width >= 420
                    text: qsTr("%Ln archives", "", backend.smartChannelCount)
                    variant: "mono"
                }

                PillBadge {
                    visible: backend.mvcOrigin.length > 0
                    text: "DEV ORIGIN"
                    variant: "mono"
                }
            }

            // Frameless editorial TV headline floating directly over the fractal swirl
            ColumnLayout {
                Layout.fillWidth: true
                spacing: heroOverlay.tightTile ? 6 : 10

                Text {
                    Layout.fillWidth: true
                    text: "AI MUSIC\nVIDEO CHANNEL"
                    font.family: Tokens.sansFamily
                    font.pixelSize: Math.round(Math.max(28, Math.min(62, heroCol.width * (heroOverlay.portraitLike ? 0.095 : 0.066))) * Math.min(1.22, Tokens.uiScale))
                    font.weight: Font.ExtraBold
                    font.letterSpacing: -1.4
                    lineHeight: 0.92
                    color: theme.foreground
                }

                Text {
                    Layout.fillWidth: true
                    Layout.maximumWidth: Tokens.px(640)
                    text: backend.liveShowTitle.length > 0
                              ? (qsTr("ON AIR · ") + backend.liveShowTitle)
                              : qsTr("24/7 independent AI music videos, curated live around the clock.")
                    font.family: Tokens.sansFamily
                    font.pixelSize: heroOverlay.tightTile ? Tokens.fontBody : Tokens.fontSubtitle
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
                    Layout.maximumWidth: Tokens.px(640)
                    text: "♫  " + backend.liveTrackTitle
                          + (backend.liveTrackCreator.length > 0 ? ("  ·  " + backend.liveTrackCreator) : "")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    font.weight: Font.Light
                    color: theme.secondaryText
                    elide: Text.ElideRight
                }

                // Subtle 2px live broadcast progress hairline
                Rectangle {
                    visible: backend.liveProgress > 0.01
                    Layout.fillWidth: true
                    Layout.maximumWidth: Tokens.px(420)
                    Layout.topMargin: 2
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

            // Touch & mouse friendly floating Liquid Glass action pills
            Flow {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                ActionButton {
                    objectName: "heroWatchButton"
                    variant: "primary"
                    iconName: "play"
                    text: qsTr("Watch Live")
                    shortcutHint: heroOverlay.portraitLike ? "" : "Enter"
                    enabled: backend.totalChannelCount > 0
                    onClicked: root.watchFirstRequested()
                }

                ActionButton {
                    variant: "subtle"
                    iconName: "guide"
                    text: qsTr("Channels")
                    shortcutHint: heroOverlay.portraitLike ? "" : "G"
                    onClicked: root.openGuideRequested()
                }

                ActionButton {
                    variant: "subtle"
                    iconName: "bot"
                    text: qsTr("Ask Bezz")
                    shortcutHint: heroOverlay.portraitLike ? "" : "J"
                    onClicked: root.openBezzRequested()
                }

                ActionButton {
                    variant: "subtle"
                    iconName: "cast"
                    text: qsTr("Cast")
                    shortcutHint: heroOverlay.portraitLike ? "" : "C"
                    onClicked: root.openCastRequested()
                }
            }

            // Bottom contextual floating channel & archive strip
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: heroOverlay.tightTile ? 0 : Tokens.spaceXs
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
                        visible: backend.smartChannelCount > 0 && heroCol.width >= 500
                        text: qsTr("Double-click any archive playlist to edit")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.px(10)
                        color: theme.mutedText
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: heroCol.width < 520 ? 1 : (heroCol.width < 760 ? 2 : 3)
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
