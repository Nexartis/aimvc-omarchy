import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../OmarchyUI"

// Reusable Top-Right Quick Channel Switcher (Click OR 950ms Hover-Dwell).
// Supports three display modes so Full App Mode docks the list cleanly inside
// rightPanelSlot (0.0 px video overlap) while Minimal / Fullscreen Mode pops the
// 10-channel OCME list right below the top-right trigger with a hover-bridge:
//   - "popover": Trigger pill + 12px invisible hover-bridge + floating corner list
//   - "trigger": Trigger pill only (used inside TopChromeBar)
//   - "list":    Docked 10-channel list panel only (used inside rightPanelSlot)
Item {
    id: root

    property string displayMode: "popover" // "popover" | "trigger" | "list"
    property bool controlledExternally: false
    property bool isActiveTrigger: false
    property bool isActiveList: false
    property bool open: false
    property bool openedByHover: false
    property bool compactTrigger: false
    property bool compactHeight: false
    property bool showAllChannelsFooter: false
    property bool triggerHoveredExternal: false
    property bool listHoveredExternal: false
    property bool retainWhileClosing: false
    property real maxListHeight: 460
    property Item backdropSource: null

    property real dwellProgress: 0.0
    property int highlightedIndex: -1
    property int _hoveredRowIndex: -1
    property bool _clickCooldown: false

    readonly property bool triggerHovered: triggerMouse.containsMouse || triggerHover.hovered
    readonly property bool bridgeHovered: bridgeHover.hovered
    readonly property bool listHovered: listHover.hovered || listBgMouse.containsMouse || refreshBtn.hovered
                                        || closeBtn.hovered || allBtnMouse.containsMouse || (_hoveredRowIndex >= 0)
    readonly property bool anyHovered: triggerHovered || triggerHoveredExternal || bridgeHovered
                                       || listHovered || listHoveredExternal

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
    readonly property color channelAccent: resolveAccentColor(activeAccentHex, theme.accent)
    readonly property bool isLiveNow: backend.currentLive && backend.liveOnAir && backend.liveChannelMode !== "test"
    readonly property int liveChannelCount: {
        const _stats = backend.ocmeNetworkStats
        void _stats
        const chs = backend.ocmeChannels || []
        let n = 0
        for (let i = 0; i < chs.length; ++i) {
            const ch = chs[i]
            if (ch && (ch.live || (ch.playable && ch.channelMode !== "test")))
                ++n
        }
        return n
    }

    signal toggleRequested()
    signal openRequested(bool byHover)
    signal closeRequested()
    signal openAllChannelsRequested()
    signal hoverStateChanged(bool hovered)
    signal channelTuned(string channelId)

    function resolveAccentColor(hex, fallback) {
        const raw = hex ? String(hex).trim() : ""
        if (/^#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{6})$/.test(raw))
            return Qt.color(raw)
        if (/^#[0-9a-fA-F]{8}$/.test(raw))
            return Qt.color(raw.slice(0, 7))
        return fallback
    }

    function syncHighlightToCurrent() {
        const chs = backend.ocmeChannels || []
        if (chs.length === 0) {
            highlightedIndex = -1
            return
        }
        for (let i = 0; i < chs.length; ++i) {
            if (chs[i].id === backend.currentChannelId) {
                highlightedIndex = i
                channelListView.positionViewAtIndex(i, ListView.Contain)
                return
            }
        }
        highlightedIndex = 0
        channelListView.positionViewAtIndex(0, ListView.Beginning)
    }

    function moveSelection(delta) {
        const chs = backend.ocmeChannels || []
        if (chs.length === 0) {
            highlightedIndex = -1
            return
        }
        if (highlightedIndex < 0 || highlightedIndex >= chs.length)
            highlightedIndex = 0
        else
            highlightedIndex = (highlightedIndex + delta + chs.length) % chs.length
        channelListView.positionViewAtIndex(highlightedIndex, ListView.Contain)
    }

    function tuneChannelEntry(ch) {
        if (!ch)
            return
        const isPlayable = !!ch.playable && ch.channelMode !== "test"
        if (!isPlayable) {
            backend.showToast(qsTr("%1 is currently on standby").arg(ch.title || ch.shortName || ""), "info")
            return
        }
        if (backend.tuneChannelById(ch.id)) {
            channelTuned(ch.id)
            closeMenu()
        }
    }

    function tuneSelected() {
        const chs = backend.ocmeChannels || []
        if (highlightedIndex < 0 || highlightedIndex >= chs.length)
            return
        tuneChannelEntry(chs[highlightedIndex])
    }

    function closeMenu() {
        dwellAnim.stop()
        dwellProgress = 0.0
        exitGraceTimer.stop()
        if (displayMode === "popover" && !controlledExternally) {
            open = false
            openedByHover = false
        }
        closeRequested()
    }

    onOpenChanged: {
        if (open) {
            syncHighlightToCurrent()
        } else {
            _hoveredRowIndex = -1
            exitGraceTimer.stop()
        }
    }

    onDwellProgressChanged: {
        if (dwellCanvas.visible)
            dwellCanvas.requestPaint()
    }

    onTriggerHoveredChanged: {
        if (triggerHovered) {
            exitGraceTimer.stop()
            if (!open && !_clickCooldown)
                dwellAnim.restart()
        } else {
            dwellAnim.stop()
            dwellProgress = 0.0
            if (open && openedByHover && !anyHovered)
                exitGraceTimer.restart()
        }
    }

    onAnyHoveredChanged: {
        hoverStateChanged(anyHovered)
        if (anyHovered) {
            exitGraceTimer.stop()
        } else if (open && openedByHover) {
            exitGraceTimer.restart()
        }
    }

    implicitWidth: displayMode === "list"
                   ? 220
                   : triggerPill.implicitWidth
    implicitHeight: displayMode === "list"
                    ? listContainer.implicitHeight
                    : triggerPill.implicitHeight

    Timer {
        id: clickCooldownTimer
        interval: 160
        repeat: false
        onTriggered: root._clickCooldown = false
    }

    NumberAnimation {
        id: dwellAnim
        target: root
        property: "dwellProgress"
        from: 0.0
        to: 1.0
        duration: Tokens.channelDwellMs
        easing.type: Easing.InOutQuad
        onFinished: {
            if (root.triggerHovered && !root.open && !root._clickCooldown) {
                root.dwellProgress = 0.0
                if (root.displayMode === "popover" && !root.controlledExternally) {
                    root.openedByHover = true
                    root.open = true
                }
                root.openRequested(true)
            }
        }
    }

    Timer {
        id: exitGraceTimer
        interval: Tokens.switcherExitGraceMs
        repeat: false
        onTriggered: {
            if (!root.anyHovered && root.open && root.openedByHover) {
                if (root.displayMode === "popover" && !root.controlledExternally) {
                    root.open = false
                    root.openedByHover = false
                }
                root.closeRequested()
            }
        }
    }

    // =========================================================================
    // TRIGGER PILL (Top-Right Bar & Minimal Overlay)
    // =========================================================================
    Rectangle {
        id: triggerPill
        objectName: root.isActiveTrigger ? "topRightChannelTrigger" : ""
        visible: root.displayMode !== "list"
        readonly property real dwellProgress: root.dwellProgress

        implicitWidth: Math.max(64, triggerRow.implicitWidth + (root.compactTrigger ? 16 : 20))
        implicitHeight: root.compactHeight ? 30 : 34
        radius: Math.round(implicitHeight * 0.5)
        clip: true

        color: root.open
               ? Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.22)
               : (triggerHover.hovered
                  ? Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.14)
                  : Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.82))
        border.width: 1
        border.color: (root.open || triggerHover.hovered || root.dwellProgress > 0.01)
                      ? root.channelAccent
                      : Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.42)

        Behavior on color { ColorAnimation { duration: Tokens.durationMicro } }
        Behavior on border.color { ColorAnimation { duration: Tokens.durationMicro } }

        // 2px bottom specular dwell filament in active channel accent
        Rectangle {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            height: 2
            width: Math.max(0, parent.width * Math.min(1.0, root.dwellProgress))
            color: root.channelAccent
            visible: root.dwellProgress > 0.01
        }

        RowLayout {
            id: triggerRow
            anchors.centerIn: parent
            spacing: 6

            // Pure-QML Canvas circular dwell indicator + live channel dot
            Item {
                implicitWidth: 16
                implicitHeight: 16

                Canvas {
                    id: dwellCanvas
                    anchors.fill: parent
                    visible: root.displayMode !== "list"

                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        const cx = width * 0.5
                        const cy = height * 0.5
                        const r = Math.min(width, height) * 0.5 - 1.5
                        if (root.dwellProgress > 0.01) {
                            ctx.beginPath()
                            ctx.arc(cx, cy, r, 0, Math.PI * 2)
                            ctx.strokeStyle = Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.24)
                            ctx.lineWidth = 1.8
                            ctx.stroke()

                            ctx.beginPath()
                            ctx.arc(cx, cy, r, -Math.PI * 0.5, -Math.PI * 0.5 + root.dwellProgress * Math.PI * 2)
                            ctx.strokeStyle = root.channelAccent
                            ctx.lineWidth = 2.0
                            ctx.lineCap = "round"
                            ctx.stroke()
                        }
                    }
                }

                Rectangle {
                    anchors.centerIn: parent
                    width: 6
                    height: 6
                    radius: 3
                    color: root.isLiveNow ? Tokens.liveGreen : root.channelAccent
                }
            }

            Text {
                textFormat: Text.PlainText
                text: backend.currentDisplayNumber.length > 0 ? backend.currentDisplayNumber : qsTr("OCME")
                font.family: Tokens.monoFamily
                font.pixelSize: 11
                font.weight: Font.Bold
                color: theme.foreground
            }

            Text {
                visible: !root.compactTrigger && root.displayMode === "popover" && backend.currentTitle.length > 0
                Layout.maximumWidth: 110
                textFormat: Text.PlainText
                text: backend.currentTitle
                font.family: Tokens.sansFamily
                font.pixelSize: 11
                font.weight: Font.Medium
                color: theme.secondaryText
                elide: Text.ElideRight
            }

            Text {
                textFormat: Text.PlainText
                text: "▾"
                font.family: Tokens.sansFamily
                font.pixelSize: 10
                color: root.open ? root.channelAccent : theme.mutedText
                rotation: root.open ? 180 : 0
                Behavior on rotation { NumberAnimation { duration: Tokens.durationMicro; easing.type: Easing.OutCubic } }
            }
        }

        MouseArea {
            id: triggerMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                dwellAnim.stop()
                root.dwellProgress = 0.0
                root._clickCooldown = true
                clickCooldownTimer.restart()
                exitGraceTimer.stop()
                if (root.displayMode === "popover" && !root.controlledExternally) {
                    if (root.open) {
                        root.open = false
                        root.openedByHover = false
                        root.closeRequested()
                    } else {
                        root.openedByHover = false
                        root.open = true
                        root.openRequested(false)
                    }
                } else if (root.displayMode === "popover") {
                    if (root.open)
                        root.closeRequested()
                    else
                        root.openRequested(false)
                } else {
                    root.toggleRequested()
                }
            }
        }

        HoverHandler {
            id: triggerHover
            blocking: false
        }
    }

    // Invisible 12px hover-bridge connecting trigger pill to floating corner popover
    Item {
        id: hoverBridge
        visible: root.displayMode === "popover" && root.open
        anchors.top: triggerPill.bottom
        anchors.topMargin: -2
        anchors.right: triggerPill.right
        width: Math.max(triggerPill.width, listContainer.width)
        height: 16
        z: 49

        HoverHandler {
            id: bridgeHover
            blocking: false
        }
    }

    // =========================================================================
    // 10-CHANNEL OCME QUICK LIST (Floating Corner Popover OR Docked Panel)
    // =========================================================================
    Item {
        id: listContainer
        objectName: root.isActiveList ? "topRightChannelList" : ""

        readonly property bool isPopover: root.displayMode === "popover"
        readonly property int channelCount: (backend.ocmeChannels || []).length
        readonly property real desiredListH: Math.min(
            root.maxListHeight,
            46 + Math.max(1, channelCount) * 48 + (root.showAllChannelsFooter ? 38 : 10)
        )

        visible: root.displayMode !== "trigger" && (isPopover ? (opacity > 0.01) : (root.open || root.retainWhileClosing))
        opacity: isPopover ? (root.open ? 1.0 : 0.0) : 1.0
        Behavior on opacity {
            enabled: !Tokens.reducedMotion
            NumberAnimation { duration: Tokens.hudFadeMs; easing.type: Easing.OutCubic }
        }

        width: isPopover ? Math.min(288, Math.max(244, root.Window.window ? root.Window.window.width - 28 : 288)) : root.width
        height: isPopover ? desiredListH : (root.height > 0 ? root.height : desiredListH)
        implicitWidth: isPopover ? 276 : 220
        implicitHeight: desiredListH

        anchors.top: isPopover ? triggerPill.bottom : parent.top
        anchors.topMargin: isPopover ? 10 : 0
        anchors.right: parent.right
        anchors.left: isPopover ? undefined : parent.left
        z: 50

        HoverHandler {
            id: listHover
            blocking: false
        }

        GlassPanel {
            anchors.fill: parent
            backdropSource: listContainer.isPopover ? root.backdropSource : null
            elevated: listContainer.isPopover
            liquidRim: listContainer.isPopover
            cornerRadius: listContainer.isPopover ? (theme.cardRadius > 0 ? theme.cardRadius : 14) : 0
            fillColor: listContainer.isPopover
                       ? Qt.rgba(theme.glassFillStrong.r, theme.glassFillStrong.g, theme.glassFillStrong.b, 0.92)
                       : theme.panelBg
            borderColor: listContainer.isPopover
                         ? Qt.rgba(root.channelAccent.r, root.channelAccent.g, root.channelAccent.b, 0.45)
                         : "transparent"

            // Absorb stray clicks and wheel events without starving child ListView scroll
            MouseArea {
                id: listBgMouse
                anchors.fill: parent
                z: 0
                hoverEnabled: true
                onClicked: function(mouse) { mouse.accepted = true }
            }
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: function(event) { event.accepted = true }
            }

            // Crisp divider borders when docked inside rightPanelSlot
            Rectangle {
                visible: !listContainer.isPopover
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 1
                color: theme.hairline
                z: 3
            }
            Rectangle {
                visible: !listContainer.isPopover
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: theme.hairline
                z: 3
            }

            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                z: 2

                // Header row
                Item {
                    Layout.fillWidth: true
                    implicitHeight: 38

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 6

                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            textFormat: Text.PlainText
                            text: qsTr("OCME CHANNELS")
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            font.letterSpacing: 0.7
                            color: theme.mutedText
                            elide: Text.ElideRight
                        }

                        PillBadge {
                            objectName: root.isActiveList ? "topRightChannelLiveBadge" : ""
                            text: qsTr("%1/%2 LIVE")
                                  .arg(root.liveChannelCount)
                                  .arg(listContainer.channelCount > 0
                                       ? listContainer.channelCount
                                       : (backend.ocmeNetworkStats.totalChannels || 0))
                            variant: "live"
                            pulsing: false
                            compact: true
                        }

                        IconButton {
                            id: refreshBtn
                            iconName: "refresh"
                            iconSize: 12
                            buttonSize: 24
                            circular: true
                            tooltip: qsTr("Refresh OCME Directory")
                            onClicked: backend.refreshOcmeDirectory(true)
                        }

                        IconButton {
                            id: closeBtn
                            iconName: "close"
                            iconSize: 12
                            buttonSize: 24
                            circular: true
                            tooltip: qsTr("Close (Esc)")
                            onClicked: root.closeMenu()
                        }
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 1
                        color: theme.hairline
                    }
                }

                // 10-channel OCME ListView
                ListView {
                    id: channelListView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.topMargin: 5
                    Layout.bottomMargin: 5
                    Layout.leftMargin: 6
                    Layout.rightMargin: 6
                    spacing: 4
                    clip: true
                    cacheBuffer: 600
                    boundsBehavior: Flickable.StopAtBounds
                    model: backend.ocmeChannels
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 4 }

                    delegate: Rectangle {
                        id: rowItem
                        required property var modelData
                        required property int index
                        objectName: root.isActiveList
                                    ? ("ocmeQuickChannel_" + (modelData.channelNumber || (index + 1)))
                                    : ""

                        readonly property bool isCurrent: modelData.id === backend.currentChannelId
                        readonly property bool isHighlighted: index === root.highlightedIndex
                        readonly property bool isLiveCh: !!modelData.live || (!!modelData.playable && modelData.channelMode !== "test")
                        readonly property color chAccent: root.resolveAccentColor(modelData.accentColor, theme.accent)

                        width: ListView.view.width
                        height: 44
                        radius: 8
                        color: isCurrent
                               ? Qt.rgba(chAccent.r, chAccent.g, chAccent.b, 0.16)
                               : (isHighlighted || rowMouse.containsMouse
                                  ? theme.surfaceRaised
                                  : theme.surface1)
                        border.width: isCurrent || isHighlighted ? 1 : 0
                        border.color: isCurrent
                                      ? chAccent
                                      : (isHighlighted ? theme.accentGlow : "transparent")

                        // Left per-channel accent stripe
                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.topMargin: 6
                            anchors.bottomMargin: 6
                            anchors.leftMargin: 3
                            width: 3
                            radius: 1.5
                            color: chAccent
                            opacity: isCurrent ? 1.0 : (isLiveCh ? 0.72 : 0.30)
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 11
                            anchors.rightMargin: 8
                            spacing: 8

                            // CH XX badge
                            Rectangle {
                                implicitWidth: numLbl.implicitWidth + 10
                                implicitHeight: 22
                                radius: 5
                                color: isCurrent ? chAccent : theme.surface2
                                border.width: 1
                                border.color: isCurrent
                                              ? chAccent
                                              : Qt.rgba(chAccent.r, chAccent.g, chAccent.b, 0.36)

                                Text {
                                    id: numLbl
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: (modelData.displayNumber || ("CH " + String(index + 1).padStart(2, "0"))).replace("CH ", "")
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                    color: isCurrent ? "#ffffff" : (isLiveCh ? theme.foreground : theme.mutedText)
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 1

                                Text {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: modelData.shortName || modelData.title || ""
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: 12
                                    font.weight: isCurrent ? Font.DemiBold : Font.Medium
                                    color: isLiveCh ? theme.foreground : theme.mutedText
                                    elide: Text.ElideRight
                                }

                                Text {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: (isLiveCh && modelData.liveShowTitle && modelData.liveShowTitle.length > 0)
                                          ? modelData.liveShowTitle
                                          : (modelData.domain || modelData.tagline || "")
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: 10
                                    color: theme.mutedText
                                    elide: Text.ElideRight
                                }
                            }

                            AnimatedEq {
                                visible: isCurrent
                                running: isCurrent && root.open
                                muted: backend.muted
                                barWidth: 2
                                scaleFactor: 0.7
                                barColor: chAccent
                            }

                            PillBadge {
                                text: isCurrent ? qsTr("ON AIR") : (isLiveCh ? qsTr("LIVE") : qsTr("STANDBY"))
                                variant: isCurrent || isLiveCh ? "live" : "standby"
                                pulsing: false
                                compact: true
                            }
                        }

                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: isLiveCh ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onContainsMouseChanged: {
                                if (containsMouse)
                                    root._hoveredRowIndex = index
                                else if (root._hoveredRowIndex === index)
                                    root._hoveredRowIndex = -1
                            }
                            onEntered: root.highlightedIndex = index
                            onClicked: root.tuneChannelEntry(modelData)
                        }
                    }
                }

                // Footer link in Full App Mode ("All Channels & Playlists →")
                Rectangle {
                    visible: root.showAllChannelsFooter
                    Layout.fillWidth: true
                    implicitHeight: 34
                    color: allBtnMouse.containsMouse ? theme.surface2 : "transparent"

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 1
                        color: theme.hairline
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
                        text: qsTr("All Channels & Playlists →")
                        font.family: Tokens.sansFamily
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        color: allBtnMouse.containsMouse ? theme.foreground : theme.accentBright
                        elide: Text.ElideRight
                    }

                    MouseArea {
                        id: allBtnMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.openAllChannelsRequested()
                    }
                }
            }
        }
    }
}
