import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Direction 1 Broadcast Viewfinder HUD overlaying the CinemaStage in Zero-Scroll mode:
// - GPU CurveRenderer viewfinder corner brackets
// - Top-left CH / LIVE / CUBI / AIMV / GO LIVE origin badges
// - Top-right clickable Broadcaster domain pill
// - Bottom-left show kicker, 24px headline, clickable Showrunner + DID VERIFIED badge + live audio EQ
// - Bottom-right UP NEXT slot + smooth live elapsed / VoD progress bar
Item {
    id: root

    property bool hudVisible: true
    property bool isPlaying: false
    signal openEcosystemRequested()
    signal seekToMsRequested(double posMs)

    readonly property bool isOcme: backend.currentIsOcme
    readonly property bool isLiveNow: backend.currentLive
    readonly property var showrunner: backend.liveShowrunner || ({})
    readonly property bool hasShowrunner: showrunner.valid === true
    readonly property bool didVerified: showrunner.didVerified === true
    readonly property string activeHeadline: {
        if (backend.liveGoLive && backend.liveGoLive.active && backend.liveGoLive.showTitle)
            return backend.liveGoLive.showTitle
        if (isOcme && backend.liveShowTitle.length > 0)
            return backend.liveShowTitle
        if (backend.currentIsSmart && backend.currentSmartTrackTitle.length > 0)
            return backend.currentSmartTrackTitle
        return backend.currentTitle.length > 0 ? backend.currentTitle : skin.heroHeadline
    }
    readonly property string activeKicker: {
        if (backend.currentTitle.length > 0)
            return backend.currentTitle.toUpperCase()
        return qsTr("OCME OPEN BROADCAST NETWORK")
    }
    readonly property double progressRatio: {
        if (isLiveNow && isOcme)
            return Math.max(0.0, Math.min(1.0, backend.liveProgress))
        if (backend.mediaDurationMs > 0)
            return Math.max(0.0, Math.min(1.0, backend.mediaPositionMs / backend.mediaDurationMs))
        return 0.0
    }
    readonly property string startClockLabel: {
        if (isLiveNow && isOcme && backend.liveSlotStartTime.length > 0)
            return backend.liveSlotStartTime
        return formatClock(backend.mediaPositionMs)
    }
    readonly property string endClockLabel: {
        if (isLiveNow && isOcme) {
            const pct = Math.round(progressRatio * 100)
            if (backend.liveSlotEndTime.length > 0)
                return backend.liveSlotEndTime + " · " + pct + "%"
            return pct > 0 ? (pct + "%") : "LIVE"
        }
        return backend.mediaDurationMs > 0 ? formatClock(backend.mediaDurationMs) : "--:--"
    }

    function formatClock(ms) {
        const total = Math.max(0, Math.floor(ms / 1000))
        const h = Math.floor(total / 3600)
        const m = Math.floor((total % 3600) / 60)
        const s = total % 60
        const pad = function(n) { return n < 10 ? ("0" + n) : String(n) }
        return h > 0 ? (h + ":" + pad(m) + ":" + pad(s)) : (pad(m) + ":" + pad(s))
    }

    // Subtle top & bottom broadcast vignette matching Direction 1
    Rectangle {
        anchors.fill: parent
        visible: root.hudVisible
        opacity: root.hudVisible ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutCubic } }
        gradient: Gradient {
            GradientStop { position: 0.00; color: "#b806050b" }
            GradientStop { position: 0.24; color: "#1206050b" }
            GradientStop { position: 0.64; color: "#1c06050b" }
            GradientStop { position: 1.00; color: "#eb06050b" }
        }
    }

    // GPU-evaluated CurveRenderer viewfinder brackets
    ViewfinderBrackets {
        anchors.fill: parent
        inset: 12
        tickLength: 10
        strokeColor: theme.inkTitle
        bracketOpacity: root.hudVisible ? 0.68 : 0.0
    }

    // TOP HUD ROW: Origin Badges (left) + Clickable Broadcaster Domain Pill (right)
    RowLayout {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: 20
        anchors.leftMargin: 22
        anchors.rightMargin: 22
        spacing: 8
        opacity: root.hudVisible ? 1.0 : 0.0
        visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutCubic } }

        RowLayout {
            spacing: 6

            PillBadge {
                visible: backend.currentDisplayNumber.length > 0
                text: backend.currentDisplayNumber
                variant: "ch"
            }

            PillBadge {
                text: root.isLiveNow ? qsTr("LIVE")
                                     : (backend.currentIsSmart ? qsTr("SMART") : qsTr("STANDBY"))
                variant: root.isLiveNow ? "live" : (backend.currentIsSmart ? "aimv" : "standby")
            }

            PillBadge {
                visible: root.isOcme
                text: "CUBI"
                variant: "cubi"
            }

            PillBadge {
                visible: backend.currentChannelId === "mvc-live"
                text: "AIMV"
                variant: "aimv"
            }

            PillBadge {
                visible: root.isOcme && backend.currentChannelId !== "mvc-live"
                text: "OCME"
                variant: "ocme"
            }

            PillBadge {
                visible: backend.liveGoLive && backend.liveGoLive.active === true
                text: qsTr("GO LIVE")
                variant: "ocme"
            }
        }

        Item { Layout.fillWidth: true }

        // Clickable Broadcaster Station Domain Pill
        Rectangle {
            visible: backend.currentDomain.length > 0
            implicitHeight: Tokens.px(24)
            implicitWidth: domainPillRow.implicitWidth + 18
            radius: Tokens.radiusBtn
            color: domainMouse.containsMouse ? Qt.rgba(theme.surfaceHover.r, theme.surfaceHover.g, theme.surfaceHover.b, 0.92)
                                             : Qt.rgba(0.043, 0.039, 0.071, 0.76)
            border.width: 1
            border.color: domainMouse.containsMouse ? theme.accent : theme.borderIdle

            Behavior on border.color { ColorAnimation { duration: Tokens.durationFast } }

            RowLayout {
                id: domainPillRow
                anchors.centerIn: parent
                spacing: 5

                Text {
                    textFormat: Text.PlainText
                    text: backend.currentDomain + " ↗"
                    font.family: Tokens.monoFamily
                    font.pixelSize: Tokens.fontMeta
                    font.weight: Font.Medium
                    color: domainMouse.containsMouse ? theme.foreground : theme.inkTitle
                }
            }

            MouseArea {
                id: domainMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: backend.openExternalEcosystemUrl(backend.currentPublicOrigin)
            }
        }
    }

    // BOTTOM HUD STACK: Show Title / Showrunner Attribution / Up Next + Elapsed Progress
    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 22
        anchors.rightMargin: 22
        anchors.bottomMargin: 18
        spacing: 10
        opacity: root.hudVisible ? 1.0 : 0.0
        visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutCubic } }

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            // Left: Channel Kicker + 24px Headline + Showrunner / DID VERIFIED
            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 3

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.maximumWidth: Math.max(80, root.width - 140)
                        textFormat: Text.PlainText
                        text: root.activeKicker
                        font.family: Tokens.monoFamily
                        font.pixelSize: Tokens.fontMeta
                        font.weight: Font.Medium
                        font.letterSpacing: 0.7
                        color: theme.accentBright
                        elide: Text.ElideRight
                    }

                    AnimatedEq {
                        visible: root.isPlaying
                        running: root.isPlaying
                        muted: backend.muted
                        barColor: theme.accentBright
                        scaleFactor: 0.72
                        bassLevel: backend.audioMeter.active ? backend.audioMeter.bassLevel : -1.0
                        midLevel: backend.audioMeter.active ? backend.audioMeter.midLevel : -1.0
                        highLevel: backend.audioMeter.active ? backend.audioMeter.highLevel : -1.0
                    }
                }

                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: root.activeHeadline
                    font.family: Tokens.sansFamily
                    font.pixelSize: root.width < 560 ? Tokens.fontHeading : Tokens.fontHeadline
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.4
                    color: theme.foreground
                    elide: Text.ElideRight
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 8

                    Text {
                        visible: root.hasShowrunner
                        textFormat: Text.PlainText
                        text: qsTr("Showrunner:") + " " + (root.showrunner.name || root.showrunner.label || "")
                              + (root.showrunner.domain ? (" · " + root.showrunner.domain) : "")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBodySmall
                        font.weight: Font.Medium
                        color: srClick.containsMouse ? theme.foreground : theme.secondaryText
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                        Layout.minimumWidth: 60

                        MouseArea {
                            id: srClick
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openEcosystemRequested()
                        }
                    }

                    Text {
                        visible: !root.hasShowrunner && backend.currentSubtitle.length > 0
                        textFormat: Text.PlainText
                        text: backend.currentSubtitle
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBodySmall
                        color: theme.secondaryText
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                        Layout.minimumWidth: 60
                    }

                    PillBadge {
                        visible: root.hasShowrunner && root.didVerified
                        text: qsTr("DID VERIFIED")
                        variant: "did"
                    }
                }
            }

            // Right: UP NEXT Schedule Preview
            ColumnLayout {
                visible: root.isOcme && backend.liveNextSlotTitle.length > 0 && root.width >= 540
                Layout.alignment: Qt.AlignBottom | Qt.AlignRight
                Layout.maximumWidth: Math.min(Tokens.px(195), root.width * 0.30)
                Layout.minimumWidth: 0
                Layout.leftMargin: 6
                spacing: 2

                Text {
                    Layout.alignment: Qt.AlignRight
                    textFormat: Text.PlainText
                    text: qsTr("UP NEXT")
                    font.family: Tokens.monoFamily
                    font.pixelSize: Tokens.fontMicro
                    font.weight: Font.Medium
                    font.letterSpacing: 0.7
                    color: theme.inkMeta
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    textFormat: Text.PlainText
                    text: (backend.liveNextSlotTime.length > 0 ? (backend.liveNextSlotTime + " · ") : "")
                          + backend.liveNextSlotTitle
                    font.family: Tokens.monoFamily
                    font.pixelSize: Tokens.fontMeta
                    color: theme.inkTitle
                    elide: Text.ElideRight
                }
            }
        }

        // Elapsed Progress Track (Live EPG % or interactive VoD scrubber)
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Text {
                textFormat: Text.PlainText
                text: root.startClockLabel
                font.family: Tokens.monoFamily
                font.pixelSize: Tokens.fontMeta
                color: theme.mutedText
            }

            Item {
                id: progressHit
                Layout.fillWidth: true
                Layout.minimumWidth: 40
                implicitHeight: 14

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: progressMouse.containsMouse && backend.mediaSeekable && !root.isLiveNow ? 5 : 3
                    radius: 2
                    color: "#24ffffff"

                    Behavior on height { NumberAnimation { duration: Tokens.durationMicro } }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: Math.max(0, Math.min(parent.width, parent.width * root.progressRatio))
                        radius: 2
                        color: theme.accent

                        Behavior on width {
                            SmoothedAnimation { velocity: 600; duration: 320 }
                        }
                    }
                }

                MouseArea {
                    id: progressMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: backend.mediaSeekable && backend.mediaDurationMs > 0 && !root.isLiveNow
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: function(mouse) {
                        if (width > 0 && backend.mediaDurationMs > 0) {
                            const frac = Math.max(0.0, Math.min(1.0, mouse.x / width))
                            root.seekToMsRequested(frac * backend.mediaDurationMs)
                        }
                    }
                }
            }

            Text {
                textFormat: Text.PlainText
                text: root.endClockLabel
                font.family: Tokens.monoFamily
                font.pixelSize: Tokens.fontMeta
                color: theme.mutedText
            }
        }
    }
}
