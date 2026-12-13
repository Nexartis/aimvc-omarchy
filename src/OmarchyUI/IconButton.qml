import QtQuick
import QtQuick.Controls.Basic as Basic

// Optical square/circular icon button with theme-aware hover, active tint,
// spring press scale, and clean floating tooltip.
Basic.AbstractButton {
    id: control

    property string iconName: ""
    property int iconSize: 16
    property int buttonSize: 34
    property string tooltip: ""
    property bool active: false
    property bool prominent: false
    property bool circular: false

    implicitWidth: buttonSize
    implicitHeight: buttonSize
    hoverEnabled: true
    opacity: control.enabled ? 1.0 : 0.38
    Accessible.role: Accessible.Button
    Accessible.name: control.tooltip.length > 0 ? control.tooltip : control.iconName

    scale: control.down ? 0.92 : (control.hovered ? 1.05 : 1.0)
    Behavior on scale {
        NumberAnimation { duration: Tokens.durationMicro; easing.type: Easing.OutCubic }
    }

    HoverHandler {
        cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    background: Rectangle {
        radius: control.circular ? control.width / 2 : (theme.controlRadius > 0 ? theme.controlRadius : 8)
        color: {
            if (control.prominent)
                return control.down ? Qt.darker(theme.accent, 1.12)
                                    : (control.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent)
            if (control.active)
                return theme.accentSoft
            if (control.down)
                return theme.surfaceRaised
            if (control.hovered)
                return theme.surface2
            return "transparent"
        }
        border.width: (control.activeFocus || control.active) && !control.prominent ? 1 : 0
        border.color: control.activeFocus ? theme.accent : theme.accentGlow

        Behavior on color {
            ColorAnimation { duration: Tokens.durationMicro }
        }
    }

    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: control.iconName
            size: control.iconSize
            color: {
                if (control.prominent)
                    return theme.accentForeground
                if (control.active || control.hovered)
                    return control.active ? theme.accent : theme.foreground
                return theme.secondaryText
            }
        }
    }

    Basic.ToolTip {
        visible: control.hovered && control.tooltip.length > 0
        delay: 350
        text: control.tooltip
        padding: 8
        contentItem: Text {
            textFormat: Text.PlainText
            text: control.tooltip
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontBodySmall
            color: theme.foreground
        }
        background: Rectangle {
            color: theme.glassFillStrong
            radius: theme.controlRadius > 0 ? theme.controlRadius : 6
            border.width: 1
            border.color: theme.glassBorder
        }
    }
}
