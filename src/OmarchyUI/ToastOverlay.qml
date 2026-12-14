import QtQuick
import QtQuick.Layouts

// Non-blocking floating toast notification pill (clamped cleanly on narrow tiles).
Item {
    id: root

    property string message: ""
    property string kind: "info" // "info", "success", "error"
    property int sequence: 0
    property bool shown: false
    property bool compact: false
    property int maxHeight: 0

    readonly property int maxWidth: parent ? Math.max(220, parent.width - 28) : 520
    readonly property int vPad: compact ? 8 : 16
    readonly property int naturalHeight: Math.max(compact ? Math.min(38, Tokens.px(34)) : Tokens.px(38),
                                                  toastRow.implicitHeight + vPad)

    implicitWidth: Math.min(toastRow.implicitWidth + 32, maxWidth)
    implicitHeight: maxHeight > 0 ? Math.min(naturalHeight, maxHeight) : naturalHeight
    visible: opacity > 0.01
    opacity: shown ? 1.0 : 0.0
    transform: Translate {
        y: root.shown ? 0 : -10
        Behavior on y {
            enabled: !Tokens.reducedMotion
            NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint }
        }
    }

    Behavior on opacity {
        enabled: !Tokens.reducedMotion
        NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic }
    }

    onSequenceChanged: {
        if (sequence > 0 && message.length > 0) {
            shown = true
            hideTimer.restart()
        }
    }

    Timer {
        id: hideTimer
        interval: 2600
        onTriggered: root.shown = false
    }

    GlassPanel {
        anchors.fill: parent
        fillColor: theme.glassFillStrong
        borderColor: {
            if (root.kind === "error")
                return Qt.rgba(theme.liveColor.r, theme.liveColor.g, theme.liveColor.b, 0.55)
            if (root.kind === "success")
                return Qt.rgba(theme.successColor.r, theme.successColor.g, theme.successColor.b, 0.55)
            return theme.glassBorder
        }
        cornerRadius: theme.radius > 0 ? Math.min(theme.radius, 19) : 10

        RowLayout {
            id: toastRow
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: Tokens.spaceSm

            Rectangle {
                implicitWidth: 7
                implicitHeight: 7
                radius: 4
                color: root.kind === "error" ? theme.liveColor
                     : (root.kind === "success" ? theme.successColor : theme.accent)
            }

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.message
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontBodySmall
                font.weight: Font.Medium
                color: theme.foreground
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }
    }
}
