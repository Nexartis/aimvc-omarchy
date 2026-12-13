import QtQuick
import QtQuick.Layouts

// Crisp broadcast status & OCME Neo-Surface origin badge.
// Variants: "live", "standby", "ch", "cubi", "aimv", "showrunner", "ocme", "did", "accent", "subtle", "mono"
Rectangle {
    id: root

    property string text: ""
    property string variant: "subtle"
    property bool pulsing: variant === "live"
    property int maxWidth: 0
    property bool compact: variant === "cubi" || variant === "aimv" || variant === "showrunner"
                           || variant === "ocme" || variant === "did" || variant === "ch"
                           || variant === "standby"

    readonly property bool isOriginSolid: variant === "cubi" || variant === "aimv" || variant === "ch" || variant === "accent"

    implicitWidth: maxWidth > 0 ? Math.min(maxWidth, pillRow.implicitWidth + (compact ? 12 : 16))
                                : (pillRow.implicitWidth + (compact ? 12 : 16))
    implicitHeight: Math.max(Tokens.px(compact ? 19 : 22), pillRow.implicitHeight + (compact ? 4 : 6))
    radius: compact ? Tokens.radiusBadge : (theme.radius > 0 ? Math.min(theme.radius, 11) : Tokens.radiusBadge)

    color: {
        if (variant === "live")
            return Qt.rgba(Tokens.liveGreen.r, Tokens.liveGreen.g, Tokens.liveGreen.b, 0.14)
        if (variant === "did")
            return Qt.rgba(Tokens.liveGreen.r, Tokens.liveGreen.g, Tokens.liveGreen.b, 0.10)
        if (variant === "cubi")
            return Tokens.cubiColor
        if (variant === "aimv")
            return Tokens.aimvColor
        if (variant === "showrunner")
            return Qt.rgba(Tokens.showrunnerColor.r, Tokens.showrunnerColor.g, Tokens.showrunnerColor.b, 0.16)
        if (variant === "ocme")
            return Qt.rgba(Tokens.ocmeColor.r, Tokens.ocmeColor.g, Tokens.ocmeColor.b, 0.16)
        if (variant === "ch")
            return theme.accentDeep
        if (variant === "standby")
            return Qt.rgba(theme.inkMeta.r, theme.inkMeta.g, theme.inkMeta.b, 0.16)
        if (variant === "accent")
            return theme.accent
        return theme.surface2
    }

    border.width: isOriginSolid ? 0 : 1
    border.color: {
        if (variant === "live")
            return Qt.rgba(Tokens.liveGreen.r, Tokens.liveGreen.g, Tokens.liveGreen.b, 0.42)
        if (variant === "did")
            return Qt.rgba(Tokens.liveGreen.r, Tokens.liveGreen.g, Tokens.liveGreen.b, 0.45)
        if (variant === "showrunner")
            return Qt.rgba(Tokens.showrunnerColor.r, Tokens.showrunnerColor.g, Tokens.showrunnerColor.b, 0.40)
        if (variant === "ocme")
            return Qt.rgba(Tokens.ocmeColor.r, Tokens.ocmeColor.g, Tokens.ocmeColor.b, 0.40)
        if (variant === "standby")
            return theme.borderIdle
        return theme.borderPanel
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
            color: Tokens.liveGreen

            SequentialAnimation on opacity {
                running: root.visible && root.pulsing
                loops: Animation.Infinite
                NumberAnimation { from: 1.0; to: 0.35; duration: 900; easing.type: Easing.InOutSine }
                NumberAnimation { from: 0.35; to: 1.0; duration: 900; easing.type: Easing.InOutSine }
            }
        }

        Text {
            Layout.maximumWidth: root.maxWidth > 0 ? Math.max(24, root.maxWidth - (root.variant === "live" ? 24 : 12)) : 10000
            textFormat: Text.PlainText
            text: root.text
            elide: Text.ElideRight
            font.family: (root.compact || root.variant === "mono" || root.variant === "live")
                         ? Tokens.monoFamily : Tokens.sansFamily
            font.pixelSize: root.compact ? Tokens.fontMeta : Tokens.fontCaption
            font.weight: (root.variant === "cubi" || root.variant === "aimv" || root.variant === "ch"
                          || root.variant === "accent" || root.variant === "live")
                         ? Font.DemiBold : Font.Medium
            font.letterSpacing: (root.compact || root.variant === "live" || root.variant === "accent") ? 0.6 : 0.2
            color: {
                if (root.variant === "live" || root.variant === "did")
                    return Tokens.liveGreen
                if (root.variant === "cubi" || root.variant === "aimv")
                    return "#06050b"
                if (root.variant === "showrunner")
                    return Tokens.skyColor
                if (root.variant === "ocme")
                    return Tokens.ocmeInk
                if (root.variant === "ch")
                    return "#ffffff"
                if (root.variant === "standby")
                    return theme.mutedText
                if (root.variant === "accent")
                    return theme.accentForeground
                return theme.secondaryText
            }
        }
    }
}
