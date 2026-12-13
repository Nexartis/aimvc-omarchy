import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

// Tokenized action button with primary, subtle, ghost, and danger variants.
Basic.Button {
    id: control

    property string variant: "subtle" // "primary", "subtle", "ghost", "danger"
    property string iconName: ""
    property int iconSize: 15
    property string shortcutHint: ""

    implicitHeight: Math.max(Tokens.px(36), contentItem.implicitHeight + 12)
    leftPadding: Tokens.spaceLg
    rightPadding: Tokens.spaceLg
    topPadding: 0
    bottomPadding: 0
    hoverEnabled: true
    Accessible.role: Accessible.Button
    Accessible.name: control.text.length > 0 ? control.text : control.iconName

    scale: control.down ? 0.97 : 1.0
    Behavior on scale {
        NumberAnimation { duration: Tokens.durationMicro; easing.type: Easing.OutCubic }
    }

    HoverHandler {
        cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    readonly property color resolvedTextColor: {
        if (!control.enabled)
            return theme.mutedText
        if (control.variant === "primary")
            return theme.accentForeground
        if (control.variant === "danger")
            return theme.liveColor
        return theme.foreground
    }

    background: Rectangle {
        radius: theme.controlRadius > 0 ? theme.controlRadius : 8
        color: {
            if (!control.enabled)
                return theme.surface1
            if (control.variant === "primary")
                return control.down ? Qt.darker(theme.accent, 1.12)
                                    : (control.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent)
            if (control.variant === "danger")
                return control.hovered
                           ? Qt.rgba(theme.liveColor.r, theme.liveColor.g, theme.liveColor.b, 0.22)
                           : Qt.rgba(theme.liveColor.r, theme.liveColor.g, theme.liveColor.b, 0.12)
            if (control.variant === "ghost")
                return control.down ? theme.surfaceRaised : (control.hovered ? theme.surface2 : "transparent")
            return control.down ? theme.surfaceRaised : (control.hovered ? theme.surfaceRaised : theme.surface2)
        }
        border.width: control.variant === "primary" ? 0 : 1
        border.color: {
            if (control.activeFocus)
                return theme.accent
            if (control.variant === "danger")
                return Qt.rgba(theme.liveColor.r, theme.liveColor.g, theme.liveColor.b, 0.45)
            if (control.variant === "ghost")
                return control.hovered ? theme.hairline : "transparent"
            return control.hovered ? theme.hairlineStrong : theme.hairline
        }

        Behavior on color {
            ColorAnimation { duration: Tokens.durationMicro }
        }
        Behavior on border.color {
            ColorAnimation { duration: Tokens.durationMicro }
        }
    }

    contentItem: RowLayout {
        spacing: Tokens.spaceSm

        Item { Layout.fillWidth: true }

        Icon {
            visible: control.iconName.length > 0
            name: control.iconName
            size: control.iconSize
            color: control.resolvedTextColor
        }

        Text {
            visible: control.text.length > 0
            Layout.maximumWidth: Math.max(24, control.availableWidth
                                              - (control.iconName.length > 0 ? (control.iconSize + Tokens.spaceSm) : 0)
                                              - (control.shortcutHint.length > 0 ? 52 : 0))
            textFormat: Text.PlainText
            text: control.text
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontBody
            font.weight: control.variant === "primary" ? Font.DemiBold : Font.Medium
            color: control.resolvedTextColor
            elide: Text.ElideRight
        }

        Rectangle {
            visible: control.shortcutHint.length > 0
            implicitWidth: hintLabel.implicitWidth + 10
            implicitHeight: 20
            radius: 4
            color: control.variant === "primary"
                       ? Qt.rgba(control.resolvedTextColor.r, control.resolvedTextColor.g, control.resolvedTextColor.b, 0.16)
                       : theme.surface1
            border.width: 1
            border.color: control.variant === "primary"
                              ? Qt.rgba(control.resolvedTextColor.r, control.resolvedTextColor.g, control.resolvedTextColor.b, 0.24)
                              : theme.hairline

            Text {
                id: hintLabel
                anchors.centerIn: parent
                text: control.shortcutHint
                font.family: Tokens.monoFamily
                font.pixelSize: 10
                font.weight: Font.Medium
                color: control.resolvedTextColor
                opacity: 0.85
            }
        }

        Item { Layout.fillWidth: true }
    }
}
