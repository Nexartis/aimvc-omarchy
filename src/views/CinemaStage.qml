import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtMultimedia
import OmarchyUI

// Full-bleed cinema playback stage with ambient backlight glow, lazy-loaded
// hardware-accelerated MediaPlayer, and an editorial landing hero.
Item {
    id: root

    property bool rightToLeft: false
    property bool miniMode: false
    property bool isPlaying: false

    signal watchFirstRequested()
    signal openGuideRequested()
    signal openBezzRequested()
    signal openCommandPaletteRequested()
    signal openSettingsRequested()
    signal tuneIndexRequested(int index)
    signal editPlaylistRequested(string channelId)
    signal volumeWheelAdjusted()
    signal stageClicked()
    signal stageDoubleClicked()

    // Forwarded to the lazy MediaPlayer inside the Loader.
    signal togglePlayPauseSignal()
    signal playSignal()
    signal pauseSignal()

    Rectangle {
        anchors.fill: parent
        color: theme.canvas
    }

    // Silky atmospheric ambient nebula backdrop (softly blurred via MultiEffect
    // so zero hard circle edges ever appear).
    Item {
        id: ambientOrbsSource
        anchors.fill: parent
        visible: false

        Rectangle {
            width: Math.min(parent.width, parent.height) * 0.82
            height: width
            radius: width / 2
            x: -width * 0.20
            y: -height * 0.28
            color: theme.accent
            opacity: backend.playbackRequested ? 0.18 : (theme.light ? 0.24 : 0.30)
        }

        Rectangle {
            width: Math.min(parent.width, parent.height) * 0.72
            height: width
            radius: width / 2
            x: parent.width - width * 0.72
            y: parent.height - height * 0.62
            color: theme.colors.magenta || theme.colors.cyan || theme.accent
            opacity: backend.playbackRequested ? 0.14 : (theme.light ? 0.18 : 0.24)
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
        opacity: backend.playbackRequested ? 0.35 : 0.92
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

                onSourceChanged: {
                    if (source.toString().length > 0)
                        play()
                }
                onPlaybackStateChanged: {
                    const playingNow = (playbackState === MediaPlayer.PlayingState)
                    root.isPlaying = playingNow
                    backend.playing = playingNow
                }
                onMediaStatusChanged: {
                    if (mediaStatus === MediaPlayer.EndOfMedia)
                        backend.handleMediaEnded()
                }
                onMetaDataChanged: publishTelemetry()
                onBufferProgressChanged: publishTelemetry()
                onErrorOccurred: function(err, errStr) {
                    if (err !== MediaPlayer.NoError)
                        backend.reportPlaybackError(errStr)
                }
                Component.onCompleted: {
                    if (source.toString().length > 0)
                        play()
                }
                Component.onDestruction: {
                    root.isPlaying = false
                    backend.playing = false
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
            }

            // Ambient Cinema Backlight: downscaled blurred edge-bleed behind letterboxed video.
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

    // Editorial Cinema Landing Hero (scrolls gracefully on short/narrow Hyprland tiles).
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
            y: Math.max(64, (heroOverlay.height - implicitHeight) / 2)
            width: Math.min(720, Math.max(280, heroOverlay.width - 40))
            spacing: heroOverlay.height < 520 ? Tokens.spaceMd : Tokens.spaceXl
            LayoutMirroring.enabled: root.rightToLeft
            LayoutMirroring.childrenInherit: true

            // Top editorial brand lockup
            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spaceMd

                Rectangle {
                    implicitWidth: 44
                    implicitHeight: 44
                    radius: theme.cardRadius > 0 ? Math.min(theme.cardRadius, 12) : 10
                    color: theme.accentSoft
                    border.width: 1
                    border.color: theme.accentGlow

                    Icon {
                        anchors.centerIn: parent
                        name: "tv"
                        size: 22
                        color: theme.accent
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "OmarchyTV"
                        font.family: Tokens.sansFamily
                        font.pixelSize: 28
                        font.weight: Font.Bold
                        font.letterSpacing: -0.5
                        color: theme.foreground
                    }

                    Text {
                        text: qsTr("Live channels, open cinema, and custom M3U streams")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontSubtitle
                        color: theme.secondaryText
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }
            }

            // Featured live hero card
            GlassPanel {
                Layout.fillWidth: true
                implicitHeight: featuredCol.implicitHeight + 48
                fillColor: theme.glassFill
                borderColor: theme.glassBorder
                cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 14

                ColumnLayout {
                    id: featuredCol
                    anchors.fill: parent
                    anchors.margins: Tokens.spaceXl
                    spacing: Tokens.spaceMd

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Tokens.spaceSm

                        PillBadge {
                            text: backend.totalChannelCount > 0 && backend.channels[0].live ? "LIVE" : "READY"
                            variant: backend.totalChannelCount > 0 && backend.channels[0].live ? "live" : "accent"
                        }

                        PillBadge {
                            text: qsTr("%Ln channels", "", backend.totalChannelCount)
                            variant: "mono"
                        }

                        Item { Layout.fillWidth: true }

                        PillBadge {
                            visible: backend.mvcOrigin.length > 0
                            text: "DEV"
                            variant: "mono"
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: backend.totalChannelCount > 0
                                  ? backend.channels[0].title
                                  : qsTr("No channels configured")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontHeading + 2
                        font.weight: Font.Bold
                        color: theme.foreground
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        text: backend.totalChannelCount > 0
                                  ? backend.channels[0].subtitle
                                  : qsTr("Open settings or add an M3U playlist to begin watching.")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBody
                        color: theme.secondaryText
                        wrapMode: Text.Wrap
                    }

                    Flow {
                        Layout.fillWidth: true
                        Layout.topMargin: Tokens.spaceSm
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
                            text: qsTr("Channel Guide")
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

            // Responsive quick channel cards grid (3 cols wide -> 2 cols mid -> 1 col narrow)
            GridLayout {
                Layout.fillWidth: true
                columns: heroCol.width < 460 ? 1 : (heroCol.width < 620 ? 2 : 3)
                columnSpacing: Tokens.spaceMd
                rowSpacing: Tokens.spaceSm
                visible: backend.totalChannelCount > 1

                Repeater {
                    model: Math.min(3, backend.totalChannelCount)

                    Rectangle {
                        required property int index
                        readonly property var ch: backend.channels[index]

                        Layout.fillWidth: true
                        implicitHeight: 74
                        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                        color: cardMouse.containsMouse ? theme.surfaceRaised : theme.surface1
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
                                implicitWidth: 36
                                implicitHeight: 36
                                radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                                color: ch.live ? theme.accentSoft : theme.surface2

                                Icon {
                                    anchors.centerIn: parent
                                    name: ch.live ? "radio" : (ch.kind === "smart" ? "layers" : "film")
                                    size: 16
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
                                    text: ch.category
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

    // Loading glass pill overlay
    GlassPanel {
        anchors.centerIn: parent
        visible: backend.loading && backend.errorText.length === 0
        implicitWidth: loadingRow.implicitWidth + 44
        implicitHeight: 54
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
                    running: backend.loading
                }
            }

            Text {
                text: backend.statusText.length > 0 ? backend.statusText : qsTr("Connecting to channel...")
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontSubtitle
                font.weight: Font.Medium
                color: theme.foreground
            }
        }
    }

    // Playback / session error overlay
    GlassPanel {
        anchors.centerIn: parent
        visible: backend.errorText.length > 0
        width: Math.min(460, parent.width - 48)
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

            RowLayout {
                Layout.topMargin: Tokens.spaceXs
                spacing: Tokens.spaceSm

                ActionButton {
                    variant: "primary"
                    iconName: "refresh"
                    text: qsTr("Retry")
                    onClicked: backend.reloadCurrent()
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
