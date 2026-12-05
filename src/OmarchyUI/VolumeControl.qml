import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

// DRY, tactile Teenage Engineering-inspired Player Volume Control.
// Used uniformly across the Home floating player, Compact detached player,
// and Fullscreen cinema transport dock so operators ALWAYS see app-local
// volume at a glance (distinguished from Omarchy's OS master volume).
Item {
    id: root

    property real volume: 1.0
    property bool muted: false
    property bool compact: false
    property bool showSlider: true
    property int buttonSize: compact ? 28 : 34
    property int iconSize: compact ? 13 : 15
    property int sliderWidth: compact ? 58 : 78

    signal volumeEdited(real newVolume)
    signal muteToggled()
    signal unityResetRequested()
    signal wheelAdjusted(real delta)

    readonly property real effectiveVolume: muted ? 0.0 : Math.max(0.0, Math.min(1.0, volume))
    readonly property int percent: Math.round(effectiveVolume * 100)
    readonly property bool isAttenuated: !muted && percent < 99
    readonly property bool dragging: volSlider.pressed
    readonly property bool expandedTrack: showSlider || ctrlHover.hovered || volSlider.pressed

    implicitWidth: row.implicitWidth
    implicitHeight: Math.max(buttonSize, 28)

    HoverHandler {
        id: ctrlHover
    }

    // Direct wheel/two-finger scroll strictly on the volume control itself
    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        property real pixelAccum: 0
        property double lastWheelMs: 0
        onWheel: function(event) {
            const now = Date.now()
            if (now - lastWheelMs > 250)
                pixelAccum = 0
            lastWheelMs = now
            if (event.pixelDelta && Math.abs(event.pixelDelta.y) > 0) {
                if ((pixelAccum > 0 && event.pixelDelta.y < 0) || (pixelAccum < 0 && event.pixelDelta.y > 0))
                    pixelAccum = 0
                pixelAccum += event.pixelDelta.y
                if (Math.abs(pixelAccum) >= 28) {
                    const rawSteps = Math.trunc(pixelAccum / 28)
                    const steps = Math.max(-2, Math.min(2, rawSteps))
                    pixelAccum -= rawSteps * 28
                    root.wheelAdjusted(steps * 0.05)
                }
                event.accepted = true
                return
            }
            const dy = event.angleDelta.y
            if (Math.abs(dy) >= 15) {
                root.wheelAdjusted(dy > 0 ? 0.05 : -0.05)
                event.accepted = true
            }
        }
    }

    RowLayout {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        spacing: root.compact ? 4 : 6

        IconButton {
            objectName: "volumeMuteButton"
            iconName: root.muted || root.effectiveVolume <= 0.01 ? "volume-muted" : "volume"
            iconSize: root.iconSize
            buttonSize: root.buttonSize
            circular: true
            active: root.muted
            tooltip: root.muted
                     ? qsTr("Unmute player (M)")
                     : qsTr("Mute player (M)")
            onClicked: root.muteToggled()
        }

        // Precision horizontal player-gain fader (expands cleanly on hover in ultra-narrow compact windows)
        Basic.Slider {
            id: volSlider
            objectName: "volumeFader"
            visible: implicitWidth > 1
            implicitWidth: root.expandedTrack ? root.sliderWidth : 0
            implicitHeight: root.compact ? 24 : 28
            from: 0.0
            to: 1.0
            value: root.effectiveVolume
            live: true
            onMoved: root.volumeEdited(value)

            Behavior on implicitWidth {
                NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic }
            }

            background: Rectangle {
                x: volSlider.leftPadding
                y: volSlider.topPadding + volSlider.availableHeight / 2 - height / 2
                width: volSlider.availableWidth
                height: (volSlider.hovered || volSlider.pressed) ? 6 : 4
                radius: height / 2
                color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.22)

                Behavior on height { NumberAnimation { duration: Tokens.durationMicro } }

                Rectangle {
                    width: (volSlider.mirrored ? (1.0 - volSlider.visualPosition) : volSlider.visualPosition) * parent.width
                    x: volSlider.mirrored ? (parent.width - width) : 0
                    height: parent.height
                    radius: parent.radius
                    color: root.muted ? theme.liveColor : theme.accent
                }
            }

            handle: Rectangle {
                x: volSlider.leftPadding + volSlider.visualPosition * (volSlider.availableWidth - width)
                y: volSlider.topPadding + volSlider.availableHeight / 2 - height / 2
                width: (volSlider.hovered || volSlider.pressed) ? 13 : 10
                height: width
                radius: width / 2
                color: theme.foreground
                border.width: 1.5
                border.color: root.muted ? theme.liveColor : theme.accent

                Behavior on width { NumberAnimation { duration: Tokens.durationMicro } }
            }

            Basic.ToolTip.visible: hovered && !pressed
            Basic.ToolTip.delay: 350
            Basic.ToolTip.text: root.isAttenuated
                                ? qsTr("Player volume: %1% (app only, independent of system volume) · Double-click % to reset 100%").arg(root.percent)
                                : qsTr("Player volume: %1% (matches system volume)").arg(root.percent)
        }

        // Always-visible crisp mono % badge so operator NEVER wonders if app gain is turned down.
        // Double-clicking snaps cleanly back to 100% (Unity / Full System Match).
        Rectangle {
            id: pctBadge
            objectName: "volumePercentBadge"
            implicitWidth: pctText.implicitWidth + (root.compact ? 10 : 12)
            implicitHeight: root.compact ? 22 : 24
            radius: height / 2
            color: root.muted
                   ? Qt.rgba(theme.liveColor.r, theme.liveColor.g, theme.liveColor.b, 0.22)
                   : (root.isAttenuated
                      ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.20)
                      : (pctMouse.containsMouse ? theme.surfaceRaised : Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.08)))
            border.width: 1
            border.color: root.muted
                          ? theme.liveColor
                          : (root.isAttenuated ? theme.accentGlow : theme.hairline)

            Text {
                id: pctText
                anchors.centerIn: parent
                text: root.muted ? qsTr("MUTE") : (root.percent + "%")
                font.family: Tokens.monoFamily
                font.pixelSize: root.compact ? 10 : 11
                font.weight: Font.DemiBold
                color: root.muted
                       ? theme.liveColor
                       : (root.isAttenuated ? theme.accent : theme.foreground)
            }

            MouseArea {
                id: pctMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onDoubleClicked: root.unityResetRequested()
                onClicked: {
                    if (root.muted)
                        root.muteToggled()
                }
            }

            Basic.ToolTip.visible: pctMouse.containsMouse
            Basic.ToolTip.delay: 350
            Basic.ToolTip.text: root.muted
                                ? qsTr("Player muted · Click to unmute or double-click for 100%")
                                : (root.isAttenuated
                                   ? qsTr("App volume is %1% (system volume is separate) · Double-click to reset 100%").arg(root.percent)
                                   : qsTr("Player volume: 100% unity (controlled by system volume)"))
        }
    }
}
