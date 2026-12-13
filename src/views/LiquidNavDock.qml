import QtQuick
import QtQuick.Layouts
import "../OmarchyUI"

// Signature 5-tier "Flowing Stream" Right-Side Liquid Glass Navigation Dock.
//
// Fluid progression (all navigation lives here — zero top/left/bottom chrome):
//   Tier 0 — Hidden (pure cinema immersion; wakes instantaneously on mouse move or corner approach)
//   Tier 1 — Corner Beacon (40x40 jewel in bottom-right: click opens, right-click/double-tap = Settings,
//            lingering pointer organically flows open into Tier 2 -> Tier 3)
//   Tier 2 — Softly Dimmed Whisper Pill (compact capsule showing core controls with adaptive contrast)
//   Tier 3 — Full Vertical Liquid Glass Rail (44px full bar: Launch/Cinema, Channels, Explorer, Bezz AI,
//            3 Theme Orbs, Search Ctrl+K, Upload, Settings, and Pin)
//   Tier 4 — Expanded Liquid Glass Drawer (360px slide-over Unified Explorer / Channels / Bezz AI)
//
// Stream physics:
//   - Unless pinned (`pinnedTier >= tier`), leaving the dock lets it flow gracefully back down
//     step-by-step (4 -> 3 -> 2 -> 1 -> 0).
//   - Clicking while expanding or minimizing immediately "catches" and pauses at that exact tier
//     so the operator can interact or pin it right where they want.
Item {
    id: root

    property Item backdropSource: null
    property bool launchStageActive: true
    property bool playing: false
    property bool typingInDrawer: false
    property bool drawerHovered: false
    property bool fullscreenMode: false
    property bool zenMode: false
    property string activeDrawerTab: "explorer" // "explorer" | "channels" | "bezz"

    // Fluid tier state machine (0..4)
    property int tier: 1
    property int pinnedTier: 0          // 0 = unpinned, 1..4 = floor tier
    property bool caught: false         // true when user clicked mid-flow to hold current tier
    property int flowDirection: 0       // +1 expanding, -1 minimizing, 0 resting
    property string activeTipText: ""
    property real activeTipY: 0

    function showRailTip(item, txt) {
        if (!item || !txt || txt.length === 0) {
            activeTipText = ""
            return
        }
        const pt = item.mapToItem(root, 0, item.height * 0.5)
        activeTipY = Math.max(16, Math.min(root.height - 32, pt.y - 12))
        activeTipText = txt
    }

    function clearRailTip(txt) {
        if (!txt || activeTipText === txt)
            activeTipText = ""
    }

    readonly property bool drawerOpen: tier >= 4
    readonly property bool hovered: dockHover.hovered || cornerWakeHover.hovered || drawerHovered
    readonly property bool isDimmedWhisper: tier === 2 && !dockHover.hovered && !caught && pinnedTier < 2
    readonly property int railWidth: 44
    readonly property int edgeGap: Tokens.edgeGap
    // Lean-back fullscreen guard: during active fullscreen or zen playback, hovering the
    // outer corner wake zone wakes the Tier 1 beacon calmly without auto-expanding into
    // Tier 2/3 until the pointer intentionally hovers the beacon itself or clicks.
    readonly property bool leanBackGuardActive: (root.fullscreenMode || root.zenMode) && root.playing && root.pinnedTier < 2

    signal toggleLaunchStageRequested()
    signal openDrawerTabRequested(string tabId)
    signal closeDrawerRequested()
    signal openCommandPaletteRequested()
    signal openShareVideoRequested()
    signal openSettingsRequested()
    signal switchSkinRequested(string skinId)
    signal tierChangedByUser(int newTier)

    // Public control methods called by Main.qml shortcuts & stage pointer events
    function wakeFromActivity() {
        if (tier === 0) {
            setTierSmooth(Math.max(1, pinnedTier), 1)
        }
        restartRecedeTimerIfIdle()
    }

    function openToDrawer(tabId) {
        if (tabId && tabId.length > 0)
            activeDrawerTab = tabId
        caught = true
        flowDirection = 1
        tier = 4
        dwellTimer.stop()
        recedeTimer.stop()
        openDrawerTabRequested(activeDrawerTab)
    }

    function toggleDrawerTab(tabId) {
        if (tier >= 4 && activeDrawerTab === tabId) {
            collapseFromDrawer()
        } else {
            openToDrawer(tabId)
        }
    }

    function collapseFromDrawer() {
        if (pinnedTier >= 4)
            pinnedTier = 3
        caught = false
        setTierSmooth(Math.max(3, pinnedTier), -1)
        closeDrawerRequested()
        restartRecedeTimerIfIdle()
    }

    function setTierSmooth(nextTier, dir) {
        const floorTier = Math.max(0, Math.min(4, pinnedTier))
        const target = Math.max(floorTier, Math.min(4, nextTier))
        if (target === tier)
            return
        flowDirection = dir
        tier = target
        flowSettleTimer.restart()
        if (target < 4)
            closeDrawerRequested()
    }

    function catchAtCurrentTier() {
        caught = true
        flowDirection = 0
        dwellTimer.stop()
        recedeTimer.stop()
        tierChangedByUser(tier)
    }

    function togglePinCurrentTier() {
        if (pinnedTier === tier && pinnedTier > 0) {
            pinnedTier = 0
            caught = false
            restartRecedeTimerIfIdle()
            backend.showToast(qsTr("Navigation bar unpinned — will flow softly when idle"), "info")
        } else {
            pinnedTier = Math.max(1, tier)
            caught = true
            dwellTimer.stop()
            recedeTimer.stop()
            const labels = [
                "",
                qsTr("Pinned as corner beacon"),
                qsTr("Pinned as compact whisper bar"),
                qsTr("Pinned as full navigation bar"),
                qsTr("Pinned with explorer open")
            ]
            backend.showToast(labels[pinnedTier], "info")
        }
    }

    function restartRecedeTimerIfIdle() {
        if (hovered || typingInDrawer || caught) {
            recedeTimer.stop()
            return
        }
        const floorTier = pinnedTier > 0 ? pinnedTier : 0
        if (tier <= floorTier) {
            recedeTimer.stop()
            return
        }
        // Flowing stream cadence — generous pause at higher tiers, soothing glide downward.
        if (tier === 4)
            recedeTimer.interval = 4400
        else if (tier === 3)
            recedeTimer.interval = 2600
        else if (tier === 2)
            recedeTimer.interval = 4200
        else
            recedeTimer.interval = root.playing ? 5800 : 12000
        recedeTimer.restart()
    }

    onHoveredChanged: {
        if (hovered) {
            recedeTimer.stop()
            if (tier === 0)
                setTierSmooth(Math.max(1, pinnedTier), 1)
            if (tier === 1) {
                if (!root.leanBackGuardActive || dockHover.hovered) {
                    dwellTimer.interval = Tokens.dwellPrimaryMs
                    dwellTimer.restart()
                }
            } else if (tier === 2 && !caught) {
                dwellTimer.interval = Tokens.dwellSecondaryMs
                dwellTimer.restart()
            }
        } else {
            dwellTimer.stop()
            // Releasing pointer after interaction lets unpinned flow gently resume.
            if (pinnedTier === 0 && tier < 4)
                caught = false
            restartRecedeTimerIfIdle()
        }
    }

    onTypingInDrawerChanged: {
        if (typingInDrawer)
            recedeTimer.stop()
        else
            restartRecedeTimerIfIdle()
    }

    onPlayingChanged: restartRecedeTimerIfIdle()

    // Progressive hover-dwell: lingering inside Tier 1 or Tier 2 gently flows open!
    Timer {
        id: dwellTimer
        repeat: false
        onTriggered: {
            if (!root.hovered)
                return
            if (root.tier === 1) {
                if (root.leanBackGuardActive && !dockHover.hovered)
                    return
                root.setTierSmooth(2, 1)
                dwellTimer.interval = Tokens.dwellSecondaryMs
                dwellTimer.restart()
            } else if (root.tier === 2) {
                root.setTierSmooth(3, 1)
            }
        }
    }

    // Stream-like step-down recession timer when pointer rests away from the dock.
    Timer {
        id: recedeTimer
        repeat: false
        onTriggered: {
            if (root.hovered || root.typingInDrawer || root.caught)
                return
            const floorTier = root.pinnedTier > 0 ? root.pinnedTier : 0
            if (root.tier <= floorTier)
                return
            if (root.tier === 4) {
                root.setTierSmooth(3, -1)
            } else if (root.tier === 3) {
                root.setTierSmooth(2, -1)
            } else if (root.tier === 2) {
                root.setTierSmooth(1, -1)
            } else if (root.tier === 1 && !root.launchStageActive && root.playing) {
                root.setTierSmooth(0, -1)
            } else if (root.tier === 1 && (root.fullscreenMode || root.zenMode)) {
                root.setTierSmooth(0, -1)
            }
            root.restartRecedeTimerIfIdle()
        }
    }

    // Tracks whether a fluid height/tier transition is actively in flight (for click-to-catch).
    Timer {
        id: flowSettleTimer
        interval: Tokens.flowSettleMs
        repeat: false
        onTriggered: root.flowDirection = 0
    }

    // Invisible right-bottom corner wake zone so Tier 0 wakes smoothly the instant you reach for it.
    Item {
        id: cornerWakeZone
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 56
        height: 56
        z: 1

        HoverHandler {
            id: cornerWakeHover
            blocking: false
        }
    }

    // Compute exact liquid capsule height & vertical anchor for each tier:
    //   Tier 1 sits effortlessly in the bottom-right corner (40px circle).
    //   Tier 2 rises gracefully upward from the corner as a softly-dimmed whisper pill (192px).
    //   Tier 3/4 expands smoothly into the full sculpted vertical Liquid Glass bar (centered-right).
    readonly property real targetHeight: {
        if (tier <= 1)
            return 40
        if (tier === 2)
            return Math.min(206, Math.max(164, root.height - 48))
        return Math.min(436, Math.max(320, root.height - 44))
    }

    readonly property real targetWidth: tier <= 1 ? 40 : root.railWidth

    readonly property real targetBottomMargin: {
        if (tier <= 1)
            return root.edgeGap
        if (tier === 2)
            return Math.max(root.edgeGap, Math.min(48, (root.height - targetHeight) * 0.22))
        return Math.max(root.edgeGap, Math.round((root.height - targetHeight) * 0.5))
    }

    // Main morphing Liquid Glass Dock container
    GlassPanel {
        id: dockShell
        objectName: "liquidNavDock"
        backdropSource: root.backdropSource
        anchors.right: parent.right
        anchors.rightMargin: root.edgeGap
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.targetBottomMargin
        width: root.targetWidth
        height: root.targetHeight
        cornerRadius: Math.round(width * 0.5)
        elevated: root.tier >= 1
        liquidRim: true
        rimOpacity: root.isDimmedWhisper ? 0.14 : (theme.light ? 0.42 : 0.20)
        blurAmount: root.isDimmedWhisper ? 0.52 : 0.72
        backdropBlurMax: 48
        backdropSaturation: 0.28

        // Adaptive optical legibility: softly dimmed in Tier 2 whisper without losing icon contrast!
        fillColor: {
            if (root.tier === 1 && !dockHover.hovered)
                return Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.62)
            if (root.isDimmedWhisper)
                return Qt.rgba(theme.glassFill.r, theme.glassFill.g, theme.glassFill.b, 0.42)
            return Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.84)
        }
        borderColor: (root.pinnedTier > 0 || root.tier >= 3 || dockHover.hovered)
                     ? theme.accentGlow
                     : Qt.rgba(1, 1, 1, root.isDimmedWhisper ? 0.14 : 0.22)

        opacity: root.tier === 0 ? 0.0 : (root.isDimmedWhisper ? 0.76 : 1.0)
        visible: opacity > 0.01
        scale: root.tier === 0 ? 0.84 : 1.0

        Behavior on height {
            NumberAnimation { duration: 380; easing.type: Easing.OutExpo }
        }
        Behavior on width {
            NumberAnimation { duration: 320; easing.type: Easing.OutExpo }
        }
        Behavior on anchors.bottomMargin {
            NumberAnimation { duration: 380; easing.type: Easing.OutExpo }
        }
        Behavior on opacity {
            NumberAnimation { duration: 320; easing.type: Easing.OutCubic }
        }
        Behavior on scale {
            NumberAnimation { duration: 320; easing.type: Easing.OutCubic }
        }
        Behavior on fillColor {
            ColorAnimation { duration: 280 }
        }
        Behavior on borderColor {
            ColorAnimation { duration: 240 }
        }

        HoverHandler {
            id: dockHover
            blocking: false
            onHoveredChanged: {
                if (root.tier === 1 && root.leanBackGuardActive) {
                    if (hovered) {
                        dwellTimer.interval = Tokens.dwellPrimaryMs
                        dwellTimer.restart()
                    } else {
                        dwellTimer.stop()
                    }
                }
            }
        }

        // Background click-to-catch on empty rail space (pauses any active flow & lets you pin!)
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            z: 0
            onClicked: function(mouse) {
                if (mouse.button === Qt.RightButton) {
                    root.openSettingsRequested()
                    return
                }
                if (root.flowDirection !== 0) {
                    root.catchAtCurrentTier()
                } else if (root.tier === 1) {
                    root.setTierSmooth(3, 1)
                } else if (root.tier === 2) {
                    root.setTierSmooth(3, 1)
                }
            }
            onDoubleClicked: function(mouse) {
                if (mouse.button === Qt.LeftButton && root.tier <= 1)
                    root.openSettingsRequested()
            }
        }

        // =================================================================
        // TIER 1: Corner Beacon (40x40 jewel — click opens, right/2x = Settings)
        // =================================================================
        Item {
            id: beaconView
            anchors.fill: parent
            opacity: root.tier === 1 ? 1.0 : 0.0
            visible: opacity > 0.01
            z: 2
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Navigation beacon")
            Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

            Image {
                anchors.centerIn: parent
                width: 22
                height: 22
                source: skin.emblemUrl.toString().length > 0 ? skin.emblemUrl : "qrc:/brand/aimvc-main-white-logo.png"
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                opacity: dockHover.hovered ? 1.0 : 0.88
            }

            // Tiny live broadcast status jewel
            Rectangle {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: 7
                anchors.bottomMargin: 7
                width: 6
                height: 6
                radius: 3
                color: backend.currentLive ? Tokens.liveGreen : theme.accent
                border.width: 1
                border.color: theme.chassis
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: Qt.PointingHandCursor
                onClicked: function(mouse) {
                    if (mouse.button === Qt.RightButton) {
                        root.openSettingsRequested()
                        return
                    }
                    beaconTapTimer.restart()
                }
                onDoubleClicked: function(mouse) {
                    if (mouse.button === Qt.LeftButton) {
                        beaconTapTimer.stop()
                        root.openSettingsRequested()
                    }
                }
            }

            // Distinguishes crisp single-tap (open rail / catch) from double-tap (Settings).
            Timer {
                id: beaconTapTimer
                interval: Tokens.tapResolveMs
                repeat: false
                onTriggered: {
                    if (root.flowDirection !== 0) {
                        root.catchAtCurrentTier()
                    } else {
                        root.caught = true
                        root.setTierSmooth(3, 1)
                    }
                }
            }
        }

        // =================================================================
        // TIER 2 & TIER 3/4: Flowing Vertical Liquid Glass Control Column
        // =================================================================
        ColumnLayout {
            id: railCol
            anchors.fill: parent
            anchors.topMargin: 10
            anchors.bottomMargin: 10
            spacing: root.tier >= 3 ? 6 : 5
            opacity: root.tier >= 2 ? 1.0 : 0.0
            visible: opacity > 0.01
            z: 2
            Behavior on opacity { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }

            // Reusable liquid glass circular button with left-floating tooltip
            component RailGlyphBtn: Item {
                id: gbtn
                property string iconName: ""
                property string tipText: ""
                property bool active: false
                property bool accentTint: false
                property bool visibleInTier2: true
                signal clicked()
                signal rightClicked()

                visible: root.tier >= 3 || visibleInTier2
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 32
                implicitHeight: 32
                Accessible.role: Accessible.Button
                Accessible.name: gbtn.tipText.length > 0 ? gbtn.tipText : gbtn.iconName

                Rectangle {
                    anchors.fill: parent
                    radius: 16
                    color: gbtn.active
                           ? theme.accentSoft
                           : (gMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.10) : "transparent")
                    border.width: gbtn.active ? 1 : 0
                    border.color: gbtn.active ? theme.accent : "transparent"
                    Behavior on color { ColorAnimation { duration: 140 } }
                }

                Icon {
                    anchors.centerIn: parent
                    name: gbtn.iconName
                    size: 16
                    color: gbtn.active
                           ? theme.accentBright
                           : (gMouse.containsMouse
                              ? theme.foreground
                              : (root.isDimmedWhisper
                                 ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.72)
                                 : theme.secondaryText))
                }

                // Hover drives shared unclipped top-level Liquid Glass tooltip!
                MouseArea {
                    id: gMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    onEntered: root.showRailTip(gbtn, gbtn.tipText)
                    onExited: root.clearRailTip(gbtn.tipText)
                    onClicked: function(mouse) {
                        if (mouse.button === Qt.RightButton) {
                            gbtn.rightClicked()
                            return
                        }
                        if (root.flowDirection !== 0) {
                            root.catchAtCurrentTier()
                            return
                        }
                        gbtn.clicked()
                    }
                }
            }

            // 1. Launch Stage / Edge-to-Edge Cinema Emblem (always visible in Tier 2+)
            Item {
                id: emblemBtn
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 32
                implicitHeight: 32
                readonly property string tipStr: root.launchStageActive
                                                 ? qsTr("Expand to Edge-to-Edge Cinema (H)")
                                                 : qsTr("Living Launch Stage (H)")

                Rectangle {
                    anchors.fill: parent
                    radius: 16
                    color: root.launchStageActive ? theme.accentSoft : (emblemMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.10) : "transparent")
                    border.width: root.launchStageActive ? 1 : 0
                    border.color: theme.accent
                }

                Image {
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    source: skin.emblemUrl.toString().length > 0 ? skin.emblemUrl : "qrc:/brand/aimvc-main-white-logo.png"
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    mipmap: true
                    opacity: root.isDimmedWhisper ? 0.78 : 1.0
                }

                MouseArea {
                    id: emblemMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onEntered: root.showRailTip(emblemBtn, emblemBtn.tipStr)
                    onExited: root.clearRailTip(emblemBtn.tipStr)
                    onClicked: {
                        if (root.flowDirection !== 0) {
                            root.catchAtCurrentTier()
                            return
                        }
                        root.toggleLaunchStageRequested()
                    }
                }
            }

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 18
                implicitHeight: 1
                color: Qt.rgba(1, 1, 1, 0.10)
            }

            // 2. Unified "Now -> Network" Explorer
            RailGlyphBtn {
                iconName: "compass"
                tipText: qsTr("Explore Now & Network (E)")
                active: root.tier >= 4 && root.activeDrawerTab === "explorer"
                visibleInTier2: true
                onClicked: root.toggleDrawerTab("explorer")
            }

            // 3. Channels (OCME + My Playlists + Community Hub)
            RailGlyphBtn {
                iconName: "tv"
                tipText: qsTr("Channels & Playlists (G)")
                active: root.tier >= 4 && root.activeDrawerTab === "channels"
                visibleInTier2: true
                onClicked: root.toggleDrawerTab("channels")
            }

            // 4. Bezz AI VJ Co-Drive
            RailGlyphBtn {
                iconName: "sparkles"
                tipText: qsTr("Bezz AI VJ (J)")
                active: root.tier >= 4 && root.activeDrawerTab === "bezz"
                visibleInTier2: true
                onClicked: root.toggleDrawerTab("bezz")
            }

            // Subtle expansion cue in Tier 2 (or Pin if caught!)
            RailGlyphBtn {
                visible: root.tier === 2
                visibleInTier2: true
                iconName: root.pinnedTier === 2 ? "pin" : "settings"
                tipText: root.caught ? qsTr("Pin at compact bar (Right-click: Settings)") : qsTr("Expand or Right-click for Settings")
                active: root.pinnedTier === 2 || root.caught
                onClicked: {
                    if (root.caught)
                        root.togglePinCurrentTier()
                    else
                        root.setTierSmooth(3, 1)
                }
                onRightClicked: root.openSettingsRequested()
            }

            // === TIER 3+ FULL RAIL CONTROLS ===
            Rectangle {
                visible: root.tier >= 3
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 18
                implicitHeight: 1
                color: Qt.rgba(1, 1, 1, 0.10)
            }

            // 5. Compact Vertical 3-Theme Atmosphere Orbs (Lunar / Solunaria / MVS)
            ColumnLayout {
                visible: root.tier >= 3
                Layout.alignment: Qt.AlignHCenter
                spacing: 7

                Repeater {
                    model: [
                        { id: "aimvc-lunar", label: qsTr("AIMVC Lunar"), dot: "#6366f1" },
                        { id: "solunaria",   label: qsTr("Solunaria"),   dot: "#d4a84b" },
                        { id: "musicvideoshow", label: qsTr("MusicVideoShow · MVS"), dot: "#8b5cf6" }
                    ]

                    Item {
                        id: orbItem
                        required property var modelData
                        readonly property bool isActive: skin.activeSkinId === modelData.id
                        Layout.alignment: Qt.AlignHCenter
                        implicitWidth: 18
                        implicitHeight: 14

                        Rectangle {
                            anchors.centerIn: parent
                            width: isActive ? 11 : 9
                            height: isActive ? 11 : 9
                            radius: 6
                            color: modelData.dot
                            border.width: isActive ? 1.5 : 1
                            border.color: isActive ? "#ffffff" : Qt.rgba(1, 1, 1, 0.28)
                            scale: orbMouse.containsMouse ? 1.2 : 1.0
                            Behavior on scale { NumberAnimation { duration: 120 } }
                        }

                        MouseArea {
                            id: orbMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onEntered: root.showRailTip(orbItem, modelData.label)
                            onExited: root.clearRailTip(modelData.label)
                            onClicked: root.switchSkinRequested(modelData.id)
                        }
                    }
                }
            }

            Item {
                visible: root.tier >= 3
                Layout.fillHeight: true
            }

            Rectangle {
                visible: root.tier >= 3
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 18
                implicitHeight: 1
                color: Qt.rgba(1, 1, 1, 0.10)
            }

            // 6. Bottom Utilities (Search Ctrl+K, Upload/Share, Settings, Pin)
            RailGlyphBtn {
                visibleInTier2: false
                iconName: "search"
                tipText: qsTr("Quick Search & Commands (Ctrl+K)")
                onClicked: root.openCommandPaletteRequested()
            }

            RailGlyphBtn {
                visibleInTier2: false
                iconName: "upload"
                tipText: qsTr("Share Video to OCME (U)")
                onClicked: root.openShareVideoRequested()
            }

            RailGlyphBtn {
                visibleInTier2: false
                iconName: "settings"
                tipText: qsTr("Settings (S)")
                onClicked: root.openSettingsRequested()
            }

            RailGlyphBtn {
                visibleInTier2: false
                iconName: "pin"
                tipText: root.pinnedTier === root.tier && root.pinnedTier > 0
                         ? qsTr("Unpin navigation (auto-flow on idle)")
                         : qsTr("Pin navigation at this level")
                active: root.pinnedTier > 0 && root.pinnedTier === root.tier
                onClicked: root.togglePinCurrentTier()
            }
        }
    }

    // Shared unclipped Liquid Glass tooltip floating left of dockShell (outside panelClip!).
    Rectangle {
        visible: root.activeTipText.length > 0 && root.tier >= 2
        anchors.right: dockShell.left
        anchors.rightMargin: 10
        y: root.activeTipY
        implicitWidth: sharedTipLbl.implicitWidth + 16
        implicitHeight: 24
        radius: 6
        color: Qt.rgba(theme.chassis.r, theme.chassis.g, theme.chassis.b, 0.95)
        border.width: 1
        border.color: theme.borderPanel
        z: 50

        Text {
            id: sharedTipLbl
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: root.activeTipText
            font.family: Tokens.sansFamily
            font.pixelSize: 10
            font.weight: Font.Medium
            color: theme.foreground
        }
    }
}
