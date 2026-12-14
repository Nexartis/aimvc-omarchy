import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import "../OmarchyUI"

// Dedicated 48px non-overlapping top chrome bar in Full App Mode.
// Slides cleanly to 0px over 240ms OutCubic when entering Minimal / Fullscreen / Detached PiP.
Item {
    id: root

    property bool active: true
    property bool launchStageActive: true
    property bool drawerOpen: false
    property string activeDrawerTab: "channels"
    property bool quickZapOpen: false
    property bool quickZapOpenedByHover: false
    property bool externalListHovered: false
    property bool isPlaying: false
    property bool isBuffering: false

    readonly property int expandedHeight: 48
    readonly property int targetHeight: active ? expandedHeight : 0
    property real animatedHeight: targetHeight
    Behavior on animatedHeight {
        enabled: !Tokens.reducedMotion
        NumberAnimation { duration: Tokens.chromeTransitionMs; easing.type: Easing.OutCubic }
    }

    implicitHeight: animatedHeight
    Layout.preferredHeight: animatedHeight
    Layout.minimumHeight: animatedHeight
    Layout.maximumHeight: animatedHeight
    visible: animatedHeight > 0.5
    clip: true

    readonly property alias switcherHovered: topChannelTrigger.triggerHovered
    readonly property alias switcherTrigger: topChannelTrigger

    readonly property bool isOcme: backend.currentIsOcme
    readonly property bool isLiveNow: backend.currentLive && backend.liveOnAir && backend.liveChannelMode !== "test"
    readonly property string activeAccentHex: {
        const _id = backend.currentChannelId
        const _len = backend.ocmeChannels.length
        void _len
        if (!_id || _id.length === 0)
            return ""
        const details = backend.channelDetails(_id)
        const raw = details && details.accentColor ? String(details.accentColor).trim() : ""
        return /^#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(raw) ? raw : ""
    }
    readonly property bool hasChannelAccent: activeAccentHex.length > 0
    readonly property color channelAccent: {
        if (!hasChannelAccent)
            return theme.accent
        return Qt.color(activeAccentHex.length === 9 ? activeAccentHex.slice(0, 7) : activeAccentHex)
    }

    signal toggleLaunchStageRequested()
    signal toggleDrawerTabRequested(string tabId)
    signal toggleQuickZapRequested()
    signal openQuickZapByHoverRequested()
    signal closeQuickZapRequested()
    signal cycleSkinRequested()
    signal openCommandPaletteRequested()
    signal openShareVideoRequested()
    signal openSettingsRequested()
    signal toggleMinimalModeRequested()

    Rectangle {
        anchors.fill: parent
        color: theme.railBg

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: theme.hairline
        }

        RowLayout {
            id: barRow
            anchors.fill: parent
            anchors.leftMargin: root.width < 560 ? 8 : 12
            anchors.rightMargin: root.width < 560 ? 8 : 12
            spacing: root.width < 560 ? 5 : 8
            opacity: root.active ? 1.0 : 0.0
            Behavior on opacity {
                enabled: !Tokens.reducedMotion
                NumberAnimation { duration: Tokens.hudFadeMs; easing.type: Easing.OutCubic }
            }

            // 1. Launch Stage <-> Cinema Toggle Pill (H)
            Rectangle {
                id: stageToggleBtn
                implicitHeight: 30
                implicitWidth: stageToggleRow.implicitWidth + (root.width >= 720 ? 16 : 12)
                radius: theme.controlRadius > 0 ? Math.min(theme.controlRadius + 4, 15) : 15
                color: root.launchStageActive
                       ? theme.accentSoft
                       : (stageMouse.containsMouse ? theme.surface2 : theme.surface1)
                border.width: 1
                border.color: (root.launchStageActive || stageMouse.containsMouse) ? theme.accent : theme.hairline

                RowLayout {
                    id: stageToggleRow
                    anchors.centerIn: parent
                    spacing: 5

                    Icon {
                        name: root.launchStageActive ? "home" : "tv"
                        size: 13
                        color: root.launchStageActive ? theme.accentBright : theme.foreground
                    }

                    Text {
                        visible: root.width >= 720
                        textFormat: Text.PlainText
                        text: root.launchStageActive ? qsTr("Stage") : qsTr("Cinema")
                        font.family: Tokens.sansFamily
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        color: root.launchStageActive ? theme.accentBright : theme.foreground
                    }
                }

                MouseArea {
                    id: stageMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleLaunchStageRequested()
                }

                Basic.ToolTip.visible: stageMouse.containsMouse
                Basic.ToolTip.delay: 350
                Basic.ToolTip.text: root.launchStageActive
                                    ? qsTr("Switch to Cinema view (H)")
                                    : qsTr("Switch to Living Launch Stage (H)")
            }

            // 2. Live Broadcast Pill (CH XX + LIVE dot + Station + Eq + Buffer + Domain + Fav)
            Rectangle {
                id: liveBroadcastPill
                Layout.fillWidth: true
                Layout.minimumWidth: 56
                Layout.maximumWidth: Math.max(160, Math.round(root.width * 0.42))
                implicitHeight: 32
                radius: 16
                color: theme.surface1
                border.width: 1
                border.color: root.hasChannelAccent
                              ? Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.42)
                              : theme.hairline

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 6
                    spacing: 6

                    // Tinted CH XX chip
                    Rectangle {
                        visible: backend.currentDisplayNumber.length > 0 || backend.currentBadge.length > 0
                        implicitWidth: chBadgeText.implicitWidth + 10
                        implicitHeight: 20
                        radius: 5
                        color: Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.22)
                        border.width: 1
                        border.color: Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.55)

                        Text {
                            id: chBadgeText
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: backend.currentDisplayNumber.length > 0
                                  ? backend.currentDisplayNumber
                                  : (backend.currentBadge.length > 0 ? backend.currentBadge : qsTr("TV"))
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            color: root.hasChannelAccent ? Qt.lighter(root.channelAccent, 1.24) : theme.accentBright
                        }
                    }

                    // Live green dot + LIVE micro label
                    RowLayout {
                        visible: root.isLiveNow
                        spacing: 4

                        Rectangle {
                            implicitWidth: 6
                            implicitHeight: 6
                            radius: 3
                            color: Tokens.liveGreen

                            SequentialAnimation on opacity {
                                running: root.active && root.isLiveNow && root.isPlaying
                                loops: Animation.Infinite
                                NumberAnimation { to: 0.35; duration: 950; easing.type: Easing.InOutSine }
                                NumberAnimation { to: 1.0; duration: 950; easing.type: Easing.InOutSine }
                            }
                        }

                        Text {
                            visible: root.width >= 600
                            textFormat: Text.PlainText
                            text: qsTr("LIVE")
                            font.family: Tokens.monoFamily
                            font.pixelSize: 9
                            font.weight: Font.Bold
                            color: Tokens.liveGreen
                        }
                    }

                    // Station title
                    Text {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 16
                        textFormat: Text.PlainText
                        text: {
                            if ((backend.loading || root.isBuffering) && backend.playbackRequested && backend.errorText.length === 0) {
                                const pct = Math.round(backend.bufferProgress * 100)
                                const status = backend.loading
                                               ? qsTr("Tuning...")
                                               : (pct > 0 && pct < 100 ? qsTr("Buffer %1%").arg(pct) : qsTr("Buffering..."))
                                return backend.currentTitle.length > 0 ? (backend.currentTitle + " · " + status) : status
                            }
                            return backend.currentTitle.length > 0 ? backend.currentTitle : "Omarchy Rocks"
                        }
                        font.family: Tokens.sansFamily
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: theme.foreground
                        elide: Text.ElideRight
                    }

                    // Audio-reactive 3-bar Eq
                    AnimatedEq {
                        visible: root.isPlaying && root.width >= 600
                        running: root.active && root.isPlaying
                        muted: backend.muted
                        barColor: root.channelAccent
                        scaleFactor: 0.68
                        bassLevel: backend.audioMeter.active ? backend.audioMeter.bassLevel : -1.0
                        midLevel: backend.audioMeter.active ? backend.audioMeter.midLevel : -1.0
                        highLevel: backend.audioMeter.active ? backend.audioMeter.highLevel : -1.0
                    }

                    // Subtle domain external link (wide screens)
                    Rectangle {
                        visible: root.isOcme && backend.currentDomain.length > 0 && root.width >= 980
                        implicitWidth: domLinkTxt.implicitWidth + 10
                        implicitHeight: 20
                        radius: 10
                        color: domLinkMouse.containsMouse ? theme.surfaceRaised : "transparent"

                        Text {
                            id: domLinkTxt
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: backend.currentDomain + " ↗"
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            color: domLinkMouse.containsMouse ? theme.foreground : theme.mutedText
                        }

                        MouseArea {
                            id: domLinkMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.openExternalEcosystemUrl(backend.currentPublicOrigin)
                        }
                    }

                    // Favorite star toggle
                    IconButton {
                        visible: backend.currentChannelId.length > 0 && root.width >= 540
                        iconName: backend.currentFavorite ? "star-filled" : "star"
                        iconSize: 12
                        buttonSize: 22
                        circular: true
                        active: backend.currentFavorite
                        tooltip: qsTr("Toggle favorite")
                        onClicked: backend.toggleFavorite(backend.currentChannelId)
                    }
                }
            }

            Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

            // 3. Segmented Drawer Tabs (Explorer E | Channels G | Bezz J)
            Rectangle {
                implicitHeight: 32
                implicitWidth: tabsSegRow.implicitWidth + 6
                radius: theme.controlRadius > 0 ? Math.min(theme.controlRadius + 5, 16) : 16
                color: theme.surface1
                border.width: 1
                border.color: theme.hairline

                RowLayout {
                    id: tabsSegRow
                    anchors.centerIn: parent
                    spacing: 2

                    Repeater {
                        model: [
                            { id: "explorer", label: qsTr("Explorer"), icon: "compass",  tip: qsTr("Explorer (E)") },
                            { id: "channels", label: qsTr("Channels"), icon: "tv",       tip: qsTr("Channels & Playlists (G)") },
                            { id: "bezz",     label: qsTr("Bezz"),     icon: "sparkles", tip: qsTr("Bezz AI VJ (J)") }
                        ]

                        Rectangle {
                            id: segTab
                            required property var modelData
                            readonly property bool selected: root.drawerOpen && root.activeDrawerTab === modelData.id
                            readonly property bool showText: root.width >= 820
                            implicitHeight: 26
                            implicitWidth: showText ? (segLbl.implicitWidth + 32) : 28
                            radius: theme.controlRadius > 0 ? Math.min(theme.controlRadius + 3, 13) : 13
                            color: selected
                                   ? theme.accentSoft
                                   : (segMouse.containsMouse ? theme.surface2 : "transparent")
                            border.width: selected ? 1 : 0
                            border.color: selected ? theme.accent : "transparent"

                            Behavior on color { ColorAnimation { duration: Tokens.durationMicro } }

                            RowLayout {
                                anchors.centerIn: parent
                                spacing: 5

                                Icon {
                                    name: segTab.modelData.icon
                                    size: 13
                                    color: segTab.selected
                                           ? theme.accentBright
                                           : (segMouse.containsMouse ? theme.foreground : theme.secondaryText)
                                }

                                Text {
                                    id: segLbl
                                    visible: segTab.showText
                                    textFormat: Text.PlainText
                                    text: segTab.modelData.label
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: 11
                                    font.weight: segTab.selected ? Font.DemiBold : Font.Medium
                                    color: segTab.selected ? theme.accentBright : theme.secondaryText
                                }
                            }

                            MouseArea {
                                id: segMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.toggleDrawerTabRequested(segTab.modelData.id)
                            }

                            Basic.ToolTip.visible: segMouse.containsMouse
                            Basic.ToolTip.delay: 350
                            Basic.ToolTip.text: segTab.modelData.tip
                        }
                    }
                }
            }

            // 4. Compact Theme Orb Button (T)
            Rectangle {
                visible: root.width >= 490
                implicitWidth: 28
                implicitHeight: 28
                radius: 14
                color: orbBtnMouse.containsMouse ? theme.surface2 : theme.surface1
                border.width: 1
                border.color: orbBtnMouse.containsMouse ? theme.accent : theme.hairline

                Rectangle {
                    anchors.centerIn: parent
                    width: 14
                    height: 14
                    radius: 7
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: theme.accent }
                        GradientStop { position: 1.0; color: skin.secondaryColor }
                    }
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.35)
                }

                MouseArea {
                    id: orbBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.cycleSkinRequested()
                }

                Basic.ToolTip.visible: orbBtnMouse.containsMouse
                Basic.ToolTip.delay: 350
                Basic.ToolTip.text: qsTr("Switch theme: %1 (T)").arg(skin.activeSkinName)
            }

            // 5. Compact Utility Icons: Search (Ctrl+K), Upload (U), Settings (S)
            IconButton {
                visible: root.width >= 530
                iconName: "search"
                iconSize: 14
                buttonSize: 28
                circular: true
                tooltip: qsTr("Quick Search & Commands (Ctrl+K)")
                onClicked: root.openCommandPaletteRequested()
            }

            IconButton {
                visible: root.width >= 640
                iconName: "upload"
                iconSize: 14
                buttonSize: 28
                circular: true
                tooltip: qsTr("Share Video to OCME (U)")
                onClicked: root.openShareVideoRequested()
            }

            IconButton {
                iconName: "settings"
                iconSize: 14
                buttonSize: 28
                circular: true
                tooltip: qsTr("Settings (S)")
                onClicked: root.openSettingsRequested()
            }

            // 6. Top-Right Quick Channel Switcher Trigger (Click OR 950ms Hover-Dwell)
            TopRightChannelMenu {
                id: topChannelTrigger
                displayMode: "trigger"
                isActiveTrigger: root.active
                open: root.quickZapOpen
                openedByHover: root.quickZapOpenedByHover
                listHoveredExternal: root.externalListHovered
                compactTrigger: root.width < 560
                compactHeight: true
                onToggleRequested: root.toggleQuickZapRequested()
                onOpenRequested: function(byHover) {
                    if (byHover)
                        root.openQuickZapByHoverRequested()
                }
                onCloseRequested: root.closeQuickZapRequested()
            }

            // 7. Unmistakable Minimal Player (X) toggle button
            Item {
                implicitWidth: 30
                implicitHeight: 30

                Rectangle {
                    anchors.fill: parent
                    radius: 15
                    color: theme.surface1
                    border.width: 1
                    border.color: minimalToggleBtn.hovered ? theme.accent : theme.hairline
                }

                IconButton {
                    id: minimalToggleBtn
                    objectName: "minimalPlayerToggleBtn"
                    anchors.fill: parent
                    iconName: "minimize"
                    iconSize: 14
                    buttonSize: 30
                    circular: true
                    prominent: false
                    active: !root.active
                    tooltip: qsTr("Minimal player (X)")
                    onClicked: root.toggleMinimalModeRequested()
                }
            }
        }
    }
}
