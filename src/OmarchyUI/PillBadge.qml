import QtQuick
import QtQuick.Layouts

// Crisp status pill: pulsing LIVE indicator, OPEN/M3U badges, or monospace specs.
Rectangle {
    id: root

    property string text: ""
    property string variant: "subtle" // "live", "accent", "subtle", "mono"
    property bool pulsing: variant === "live"
    property int maxWidth: 0

    implicitWidth: maxWidth > 0 ? Math.min(maxWidth, pillRow.implicitWidth + 16) : (pillRow.implicitWidth + 16)
    implicitHeight: Math.max(Tokens.px(22), pillRow.implicitHeight + 6)
    radius: theme.radius > 0 ? Math.min(theme.radius, 11) : 4
    color: {
        if (variant === "live")
            return Qt.rgba(theme.liveColor.r, theme.liveColor.g, theme.liveColor.b, theme.light ? 0.16 : 0.22)
        if (variant === "accent")
            return theme.accent
        return theme.surface2
    }
    border.width: variant === "accent" ? 0 : 1
    border.color: {
        if (variant === "live")
            return Qt.rgba(theme.liveColor.r, theme.liveColor.g, theme.liveColor.b, 0.55)
        return theme.hairline
    }

    RowLayout {
        id: pillRow
        anchors.centerIn: parent
        spacing: 5

        Rectangle {
            visible: root.variant === "live"
            implicitWidth: 6
            implicitHeight: 6
            radius: 3
            color: theme.liveColor

            SequentialAnimation on opacity {
                running: root.visible && root.pulsing
                loops: Animation.Infinite
                NumberAnimation { from: 1.0; to: 0.35; duration: 900; easing.type: Easing.InOutSine }
                NumberAnimation { from: 0.35; to: 1.0; duration: 900; easing.type: Easing.InOutSine }
            }
        }

        Text {
            Layout.maximumWidth: root.maxWidth > 0 ? Math.max(24, root.maxWidth - (root.variant === "live" ? 28 : 16)) : 10000
            textFormat: Text.PlainText
            text: root.text
            elide: Text.ElideRight
            font.family: root.variant === "mono" ? Tokens.monoFamily : Tokens.sansFamily
            font.pixelSize: Tokens.fontCaption
            font.weight: root.variant === "mono" ? Font.Medium : Font.DemiBold
            font.letterSpacing: root.variant === "live" || root.variant === "accent" ? 0.6 : 0.2
            color: {
                if (root.variant === "live")
                    return theme.liveColor
                if (root.variant === "accent")
                    return theme.accentForeground
                return theme.secondaryText
            }
        }
    }
}
