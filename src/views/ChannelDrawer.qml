import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Floating frosted-glass slide-over channel guide with instant search,
// category filter chips, favorite stars, double-click Playlist Studio,
// and drag-and-drop to reorder or merge Smart Playlists.
Item {
    id: root

    property Item backdropSource: null
    property bool open: false
    property bool rightToLeft: false

    property string draggingChannelId: ""
    property string draggingChannelTitle: ""
    property string activeTab: "archive" // "archive" | "discover" | "schedule"
    property string discoverSort: "featured" // "featured" | "rating" | "recent"
    property bool discoverFeaturedOnly: false
    property string expandedCommunityId: ""

    signal closeRequested()
    signal openAddPlaylistRequested()
    signal openSettingsRequested()
    signal channelSelected(int sourceIndex)
    signal editPlaylistRequested(string channelId)
    signal sharePlaylistRequested(string channelId)
    signal enrollRequested()

    function focusSearch() {
        if (root.activeTab === "discover")
            discoverSearchField.focusInput()
        else
            searchField.focusInput()
    }

    function refreshDiscover() {
        backend.refreshCommunityPlaylists(
            discoverSearchField.text,
            "",
            "",
            root.discoverFeaturedOnly,
            root.discoverSort
        )
    }

    property bool commentFocused: false
    property SearchField activeCommentField: null
    readonly property bool searchFocused: root.open && (searchField.activeFocusField
                                                        || discoverSearchField.activeFocusField
                                                        || root.commentFocused)

    onOpenChanged: {
        if (!open) {
            searchField.clearFocus()
            discoverSearchField.clearFocus()
            if (activeCommentField)
                activeCommentField.clearFocus()
            commentFocused = false
            draggingChannelId = ""
        } else if (activeTab === "discover" && backend.communityPlaylists.length === 0) {
            refreshDiscover()
        }
    }

    readonly property int edgeMargin: (parent && parent.width < 520) ? 10 : 14

    width: Math.min(Tokens.px(368), parent ? Math.max(280, parent.width - edgeMargin * 2) : 368)
    anchors.top: parent.top
    anchors.bottom: parent.bottom
    anchors.margins: edgeMargin
    x: {
        if (!parent)
            return edgeMargin
        if (root.rightToLeft)
            return root.open ? (parent.width - width - edgeMargin) : (parent.width + 20)
        return root.open ? edgeMargin : (-width - 20)
    }
    opacity: root.open ? 1.0 : 0.0
    visible: opacity > 0.01

    Behavior on x {
        NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint }
    }
    Behavior on opacity {
        NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic }
    }

    GlassPanel {
        id: drawerPanel
        anchors.fill: parent
        backdropSource: root.backdropSource
        fillColor: theme.glassFillStrong
        borderColor: theme.glassBorder
        cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 14

        // Absorb stray clicks on drawer whitespace so they never fall through to CinemaStage.
        MouseArea {
            anchors.fill: parent
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: root.width < 340 ? Tokens.spaceMd : Tokens.spaceLg
            spacing: Tokens.spaceMd
            LayoutMirroring.enabled: root.rightToLeft
            LayoutMirroring.childrenInherit: true

            // Drawer Header
            RowLayout {
                Layout.fillWidth: true
                spacing: 4

                Icon {
                    name: "tv"
                    size: 18
                    color: theme.accent
                }

                Text {
                    text: qsTr("AIMVC Guide")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontTitle
                    font.weight: Font.Bold
                    color: theme.foreground
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                IconButton {
                    visible: backend.canUndoPlaylist
                    iconName: "undo-2"
                    iconSize: 14
                    buttonSize: 28
                    circular: true
                    tooltip: qsTr("Undo: %1 (Ctrl+Z)").arg(backend.undoLabel)
                    onClicked: backend.undoLastPlaylistChange()
                }

                IconButton {
                    iconName: "refresh"
                    iconSize: 14
                    buttonSize: 28
                    circular: true
                    tooltip: qsTr("Sync local studio playlists")
                    onClicked: backend.syncLocalStudioPlaylists(false)
                }

                IconButton {
                    iconName: "folder"
                    iconSize: 14
                    buttonSize: 28
                    circular: true
                    tooltip: qsTr("New playlist")
                    onClicked: {
                        const newId = backend.createPlaylist(qsTr("My Playlist"))
                        if (newId.length > 0)
                            root.editPlaylistRequested(newId)
                    }
                }

                IconButton {
                    iconName: "plus"
                    iconSize: 14
                    buttonSize: 28
                    circular: true
                    tooltip: qsTr("Add M3U or import link (A)")
                    onClicked: root.openAddPlaylistRequested()
                }

                IconButton {
                    iconName: "close"
                    iconSize: 14
                    buttonSize: 28
                    circular: true
                    tooltip: qsTr("Close guide (G)")
                    onClicked: root.closeRequested()
                }
            }

            // Pinned Flagship Broadcast Card (1 click to tune AIMVC Live from anywhere)
            Rectangle {
                visible: backend.musicVideoChannelEnabled
                Layout.fillWidth: true
                implicitHeight: 62
                radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                color: backend.currentChannelId === "mvc-live" ? theme.accentSoft
                     : (mvcCardMouse.containsMouse ? theme.surfaceRaised : theme.surface2)
                border.width: 1
                border.color: backend.currentChannelId === "mvc-live" ? theme.accent : theme.accentGlow

                MouseArea {
                    id: mvcCardMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        backend.tuneChannelById("mvc-live", false)
                        root.closeRequested()
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8

                    Rectangle {
                        implicitWidth: 34
                        implicitHeight: 34
                        radius: 8
                        color: theme.accent

                        Icon {
                            anchors.centerIn: parent
                            name: "radio"
                            size: 16
                            color: theme.accentForeground
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Text {
                            Layout.fillWidth: true
                            text: "AI Music Video Channel"
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.Bold
                            color: theme.foreground
                            elide: Text.ElideRight
                        }

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: backend.liveShowTitle.length > 0 ? backend.liveShowTitle : "24/7 Live · musicvideochannel.ai"
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontCaption
                            color: theme.mutedText
                            elide: Text.ElideRight
                        }
                    }

                    PillBadge {
                        text: backend.liveOnAir ? qsTr("LIVE") : qsTr("STANDBY")
                        variant: backend.liveOnAir ? "live" : "muted"
                        pulsing: backend.liveOnAir
                    }
                }
            }

            // Tab Switcher: My Archive vs AIMVC Live Schedule
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 32
                radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                color: theme.surface2
                border.width: 1
                border.color: theme.hairline

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 3
                    spacing: 3

                    Repeater {
                        model: [
                            { key: "archive", label: qsTr("Library") },
                            { key: "discover", label: qsTr("Discover") },
                            { key: "schedule", label: qsTr("Schedule") }
                        ]

                        Rectangle {
                            required property var modelData
                            readonly property bool active: root.activeTab === modelData.key
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: theme.controlRadius > 0 ? Math.max(4, theme.controlRadius - 2) : 6
                            color: active ? theme.accent : "transparent"

                            Text {
                                anchors.centerIn: parent
                                text: modelData.label
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                font.weight: active ? Font.DemiBold : Font.Medium
                                color: active ? theme.accentForeground : theme.secondaryText
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.activeTab = modelData.key
                                    if (modelData.key === "schedule")
                                        backend.refreshBroadcastGuide()
                                    else if (modelData.key === "discover")
                                        root.refreshDiscover()
                                }
                            }
                        }
                    }
                }
            }

            // Live search input (Archive tab)
            SearchField {
                id: searchField
                visible: root.activeTab === "archive"
                Layout.fillWidth: true
                placeholderText: qsTr("Filter archive & channels...")
                text: backend.filteredChannels.searchQuery
                onTextChanged: backend.filteredChannels.searchQuery = text
                onAccepted: {
                    if (backend.filteredChannels.count > 0) {
                        const idx = backend.filteredChannels.sourceIndexForRow(0)
                        if (idx >= 0)
                            root.channelSelected(idx)
                    }
                }
            }

            // Category filter pills
            Flickable {
                visible: root.activeTab === "archive"
                Layout.fillWidth: true
                implicitHeight: 30
                contentWidth: filterRow.implicitWidth
                contentHeight: 30
                clip: true

                Row {
                    id: filterRow
                    spacing: 6

                    Repeater {
                        model: [
                            { key: "all", label: qsTr("All") },
                            { key: "live", label: qsTr("Live") },
                            { key: "smart", label: qsTr("Smart") },
                            { key: "local", label: qsTr("Local") },
                            { key: "favorites", label: qsTr("Favorites") },
                            { key: "open", label: qsTr("Open") },
                            { key: "m3u", label: qsTr("Custom") }
                        ]

                        Rectangle {
                            required property var modelData
                            readonly property bool selected: backend.filteredChannels.categoryFilter === modelData.key
                            visible: (modelData.key !== "m3u" || backend.customPlaylistCount > 0)
                                     && (modelData.key !== "local" || backend.localStudioChannelCount > 0)

                            height: 28
                            width: chipText.implicitWidth + 22
                            radius: theme.radius > 0 ? Math.min(theme.radius, 14) : 6
                            color: selected ? theme.accent : (chipMouse.containsMouse ? theme.surfaceRaised : theme.surface2)
                            border.width: selected ? 0 : 1
                            border.color: theme.hairline

                            Behavior on color { ColorAnimation { duration: Tokens.durationMicro } }

                            Text {
                                id: chipText
                                anchors.centerIn: parent
                                text: modelData.label
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontBodySmall
                                font.weight: selected ? Font.DemiBold : Font.Medium
                                color: selected ? theme.accentForeground : theme.secondaryText
                            }

                            MouseArea {
                                id: chipMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.filteredChannels.categoryFilter = modelData.key
                            }
                        }
                    }
                }
            }

            // Channel count + playlist gesture hint
            RowLayout {
                visible: root.activeTab === "archive"
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: qsTr("%Ln channels", "", backend.filteredChannels.count)
                    font.family: Tokens.monoFamily
                    font.pixelSize: Tokens.fontCaption
                    color: theme.mutedText
                }

                Text {
                    visible: backend.smartChannelCount > 0
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    text: qsTr("2x-click edit · drag to merge")
                    font.family: Tokens.sansFamily
                    font.pixelSize: 10
                    color: theme.mutedText
                    elide: Text.ElideRight
                }
            }

            // Filtered channel list (Archive tab)
            Item {
                id: listArea
                visible: root.activeTab === "archive"
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView {
                    id: channelList
                    objectName: "channelList"
                    anchors.fill: parent
                    clip: true
                    spacing: 6
                    model: backend.filteredChannels

                    delegate: Item {
                        id: rowWrap
                        required property string channelId
                        required property string title
                        required property string subtitle
                        required property string category
                        required property string badge
                        required property string kind
                        required property bool live
                        required property bool favorite
                        required property int sourceIndex

                        readonly property bool isCurrent: backend.currentIndex === sourceIndex
                        readonly property bool isSmart: kind === "smart"
                        readonly property bool isDraggingThis: root.draggingChannelId === channelId
                        property string dropZone: "" // "before" | "merge" | "after"

                        width: channelList.width
                        height: 68

                        // DropArea on Smart Playlists for Drag-to-Reorder (edges) or Drag-to-Merge (center)
                        DropArea {
                            id: playlistDrop
                            anchors.fill: parent
                            keys: ["smart-playlist"]
                            enabled: rowWrap.isSmart && root.draggingChannelId.length > 0
                                     && root.draggingChannelId !== rowWrap.channelId

                            function updateZone(dy) {
                                if (dy < height * 0.25)
                                    rowWrap.dropZone = "before"
                                else if (dy > height * 0.75)
                                    rowWrap.dropZone = "after"
                                else
                                    rowWrap.dropZone = "merge"
                            }

                            onEntered: function(drag) { updateZone(drag.y) }
                            onPositionChanged: function(drag) { updateZone(drag.y) }
                            onExited: rowWrap.dropZone = ""
                            onDropped: function(drop) {
                                const srcId = root.draggingChannelId
                                const zone = rowWrap.dropZone
                                rowWrap.dropZone = ""
                                if (srcId.length > 0 && srcId !== rowWrap.channelId) {
                                    if (zone === "merge")
                                        backend.mergePlaylists(srcId, rowWrap.channelId, false)
                                    else
                                        backend.reorderSmartChannels(srcId, rowWrap.channelId)
                                }
                                drop.accept()
                            }
                        }

                        // Reorder edge insertion indicator
                        Rectangle {
                            visible: playlistDrop.containsDrag && (rowWrap.dropZone === "before" || rowWrap.dropZone === "after")
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: rowWrap.dropZone === "before" ? parent.top : undefined
                            anchors.bottom: rowWrap.dropZone === "after" ? parent.bottom : undefined
                            height: 2
                            radius: 1
                            color: theme.accent
                            z: 10
                        }

                        Rectangle {
                            id: rowCard
                            anchors.fill: parent
                            radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                            color: (playlistDrop.containsDrag && rowWrap.dropZone === "merge")
                                 ? theme.accentSoft
                                 : (rowWrap.isCurrent ? theme.accentSoft
                                    : (cardHover.containsMouse ? theme.surfaceRaised : theme.surface2))
                            border.width: (playlistDrop.containsDrag && rowWrap.dropZone === "merge") ? 2 : 1
                            border.color: (playlistDrop.containsDrag && rowWrap.dropZone === "merge")
                                        ? theme.accent
                                        : (rowWrap.isCurrent ? theme.accent
                                           : (cardHover.containsMouse ? theme.hairlineStrong : theme.hairline))
                            opacity: rowWrap.isDraggingThis ? 0.4 : 1.0

                            Behavior on color { ColorAnimation { duration: Tokens.durationMicro } }
                            Behavior on border.color { ColorAnimation { duration: Tokens.durationMicro } }

                            // Active left accent bar
                            Rectangle {
                                visible: rowWrap.isCurrent
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.margins: 8
                                width: 3
                                radius: 2
                                color: theme.accent
                            }

                            HoverHandler {
                                id: rowHoverHandler
                                blocking: false
                                onHoveredChanged: {
                                    if (hovered && rowWrap.isSmart)
                                        hoverWarmTimer.restart()
                                    else
                                        hoverWarmTimer.stop()
                                }
                            }

                            Timer {
                                id: hoverWarmTimer
                                interval: 180
                                repeat: false
                                onTriggered: {
                                    if (rowHoverHandler.hovered && rowWrap.isSmart)
                                        backend.warmChannel(rowWrap.channelId)
                                }
                            }

                            MouseArea {
                                id: cardHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.channelSelected(rowWrap.sourceIndex)
                                onDoubleClicked: {
                                    if (rowWrap.isSmart)
                                        root.editPlaylistRequested(rowWrap.channelId)
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: rowWrap.isCurrent ? 16 : (rowWrap.isSmart ? 6 : 12)
                                anchors.rightMargin: 8
                                spacing: 6

                                // Drag grip handle for Smart Playlists
                                Item {
                                    visible: rowWrap.isSmart
                                    implicitWidth: 18
                                    implicitHeight: 40

                                    Icon {
                                        anchors.centerIn: parent
                                        name: "grip-vertical"
                                        size: 14
                                        color: dragGrip.containsMouse || rowWrap.isDraggingThis
                                               ? theme.accent : theme.mutedText
                                    }

                                    MouseArea {
                                        id: dragGrip
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                        drag.target: playlistGhost
                                        drag.axis: Drag.YAxis
                                        onPressed: function(mouse) {
                                            root.draggingChannelId = rowWrap.channelId
                                            root.draggingChannelTitle = rowWrap.title
                                            const pt = mapToItem(listArea, mouse.x, mouse.y)
                                            playlistGhost.x = 6
                                            playlistGhost.y = pt.y - playlistGhost.height / 2
                                            playlistGhost.Drag.active = true
                                        }
                                        onReleased: {
                                            playlistGhost.Drag.drop()
                                            playlistGhost.Drag.active = false
                                            root.draggingChannelId = ""
                                        }
                                        onCanceled: {
                                            playlistGhost.Drag.active = false
                                            root.draggingChannelId = ""
                                        }
                                    }
                                }

                                Rectangle {
                                    implicitWidth: 34
                                    implicitHeight: 34
                                    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                                    color: rowWrap.isCurrent ? theme.accent : theme.surface1

                                    Icon {
                                        anchors.centerIn: parent
                                        name: rowWrap.live ? "radio" : (rowWrap.isSmart ? "layers" : "film")
                                        size: 15
                                        color: rowWrap.isCurrent ? theme.accentForeground : theme.secondaryText
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: rowWrap.title
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontBody
                                        font.weight: rowWrap.isCurrent ? Font.Bold : Font.Medium
                                        color: theme.foreground
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: rowWrap.subtitle.length > 0 ? rowWrap.subtitle : rowWrap.category
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontCaption
                                        color: theme.mutedText
                                        elide: Text.ElideRight
                                    }
                                }

                                // Smart playlist quick Edit & Share buttons on hover (driven by non-stolen HoverHandler!)
                                IconButton {
                                    visible: rowWrap.isSmart && rowHoverHandler.hovered
                                    iconName: "edit-3"
                                    iconSize: 13
                                    buttonSize: 26
                                    circular: true
                                    tooltip: qsTr("Edit playlist (double-click)")
                                    onClicked: root.editPlaylistRequested(rowWrap.channelId)
                                }

                                IconButton {
                                    visible: rowWrap.isSmart && rowHoverHandler.hovered
                                    iconName: "share-2"
                                    iconSize: 13
                                    buttonSize: 26
                                    circular: true
                                    tooltip: qsTr("Share or export playlist")
                                    onClicked: root.sharePlaylistRequested(rowWrap.channelId)
                                }

                                PillBadge {
                                    visible: !(rowWrap.isSmart && rowHoverHandler.hovered)
                                    text: rowWrap.badge
                                    variant: rowWrap.live ? "live" : "subtle"
                                    pulsing: rowWrap.live && rowWrap.isCurrent
                                }

                                IconButton {
                                    iconName: rowWrap.favorite ? "star-filled" : "star"
                                    iconSize: 13
                                    buttonSize: 26
                                    circular: true
                                    active: rowWrap.favorite
                                    opacity: rowWrap.favorite || rowHoverHandler.hovered ? 1.0 : 0.35
                                    tooltip: qsTr("Toggle favorite")
                                    onClicked: backend.toggleFavorite(rowWrap.channelId)
                                }
                            }

                            // "Drop to merge" pill overlay
                            Rectangle {
                                visible: playlistDrop.containsDrag && rowWrap.dropZone === "merge"
                                anchors.centerIn: parent
                                width: mergeText.implicitWidth + 24
                                height: 26
                                radius: 13
                                color: theme.accent
                                z: 12

                                Text {
                                    id: mergeText
                                    anchors.centerIn: parent
                                    text: qsTr("Drop to merge")
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    color: theme.accentForeground
                                }
                            }
                        }
                    }

                    // Empty filtered state
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: parent.width - 32
                        visible: channelList.count === 0
                        spacing: Tokens.spaceSm

                        Icon {
                            Layout.alignment: Qt.AlignHCenter
                            name: "search"
                            size: 26
                            color: theme.mutedText
                        }

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("No matching channels")
                            horizontalAlignment: Text.AlignHCenter
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.Medium
                            color: theme.secondaryText
                            wrapMode: Text.Wrap
                        }

                        ActionButton {
                            Layout.alignment: Qt.AlignHCenter
                            variant: "ghost"
                            text: qsTr("Reset filters")
                            onClicked: {
                                searchField.text = ""
                                backend.filteredChannels.searchQuery = ""
                                backend.filteredChannels.categoryFilter = "all"
                            }
                        }
                    }
                }

                // Floating ghost pill when dragging a playlist
                Rectangle {
                    id: playlistGhost
                    visible: root.draggingChannelId.length > 0
                    width: listArea.width - 12
                    height: 48
                    radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                    color: theme.surfaceRaised
                    border.width: 2
                    border.color: theme.accent
                    opacity: 0.94
                    z: 50

                    Drag.keys: ["smart-playlist"]
                    Drag.hotSpot.x: width / 2
                    Drag.hotSpot.y: height / 2

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        Icon {
                            name: "layers"
                            size: 15
                            color: theme.accent
                        }

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: root.draggingChannelTitle
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBodySmall
                            font.weight: Font.DemiBold
                            color: theme.foreground
                            elide: Text.ElideRight
                        }

                        PillBadge {
                            text: qsTr("DRAG")
                            variant: "accent"
                        }
                    }
                }
            }

            // Live Community Playlist Hub Discovery tab (Cloudflare D1 + Sentinel Auth)
            ColumnLayout {
                id: discoverColumn
                visible: root.activeTab === "discover"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Tokens.spaceSm

                Timer {
                    id: discoverDebounce
                    interval: 260
                    onTriggered: root.refreshDiscover()
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    SearchField {
                        id: discoverSearchField
                        Layout.fillWidth: true
                        placeholderText: qsTr("Search community & featured playlists...")
                        onTextChanged: discoverDebounce.restart()
                        onAccepted: {
                            discoverDebounce.stop()
                            root.refreshDiscover()
                        }
                    }

                    IconButton {
                        iconName: "refresh"
                        iconSize: 14
                        buttonSize: 34
                        circular: true
                        tooltip: qsTr("Refresh Community Hub")
                        onClicked: root.refreshDiscover()
                    }
                }

                // Sort / Featured filter pills
                Row {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [
                            { key: "featured", label: qsTr("Featured"), only: true },
                            { key: "rating", label: qsTr("Top Rated"), only: false },
                            { key: "recent", label: qsTr("Recent"), only: false }
                        ]

                        Rectangle {
                            required property var modelData
                            readonly property bool selected: root.discoverSort === modelData.key
                                                           && root.discoverFeaturedOnly === modelData.only
                            height: 26
                            width: dChipText.implicitWidth + 18
                            radius: theme.radius > 0 ? Math.min(theme.radius, 13) : 6
                            color: selected ? theme.accent : theme.surface2
                            border.width: selected ? 0 : 1
                            border.color: theme.hairline

                            Text {
                                id: dChipText
                                anchors.centerIn: parent
                                text: modelData.label
                                font.family: Tokens.sansFamily
                                font.pixelSize: 11
                                font.weight: selected ? Font.DemiBold : Font.Medium
                                color: selected ? theme.accentForeground : theme.secondaryText
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.discoverSort = modelData.key
                                    root.discoverFeaturedOnly = modelData.only
                                    root.refreshDiscover()
                                }
                            }
                        }
                    }
                }

                // Community playlist cards + expandable Rate & Comments drawer
                ListView {
                    id: discoverList
                    objectName: "communityDiscoverList"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 8
                    model: backend.communityPlaylists

                    delegate: Rectangle {
                        id: commCard
                        required property var modelData
                        readonly property string plId: modelData.id || ""
                        readonly property bool expanded: root.expandedCommunityId === plId
                        readonly property real avgRating: Number(modelData.ratingAvg || 0)
                        readonly property int ratingCnt: Number(modelData.ratingCount || 0)
                        readonly property int commentCnt: Number(modelData.commentCount || 0)

                        width: discoverList.width
                        height: cardCol.implicitHeight + 20
                        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                        color: expanded ? theme.surfaceRaised : theme.surface2
                        border.width: 1
                        border.color: expanded ? theme.accent : (modelData.featured ? theme.accentGlow : theme.hairline)

                        ColumnLayout {
                            id: cardCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 10
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                PillBadge {
                                    visible: Boolean(modelData.featured)
                                    text: qsTr("FEATURED")
                                    variant: "accent"
                                }

                                PillBadge {
                                    visible: (modelData.genre || "").length > 0
                                    text: modelData.genre || ""
                                    variant: "subtle"
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: commCard.ratingCnt > 0
                                          ? ("★ " + commCard.avgRating.toFixed(1) + " (" + commCard.ratingCnt + ")")
                                          : qsTr("★ New")
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 10
                                    font.weight: Font.DemiBold
                                    color: theme.accent
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: modelData.title || ""
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontBodySmall
                                font.weight: Font.Bold
                                color: theme.foreground
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: (modelData.description || "").length > 0
                                textFormat: Text.PlainText
                                text: modelData.description || ""
                                font.family: Tokens.sansFamily
                                font.pixelSize: 11
                                color: theme.secondaryText
                                wrapMode: Text.Wrap
                                maximumLineCount: commCard.expanded ? 4 : 2
                                elide: Text.ElideRight
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Text {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: qsTr("%1 tracks · @%2 · %3 comments")
                                          .arg(modelData.trackCount || 0)
                                          .arg(modelData.authorHandle || "omarchyrocks")
                                          .arg(commCard.commentCnt)
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 10
                                    color: theme.mutedText
                                    elide: Text.ElideRight
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                ActionButton {
                                    variant: "primary"
                                    iconName: "play"
                                    text: qsTr("Import & Watch")
                                    onClicked: {
                                        backend.importCommunityPlaylist(commCard.plId, true)
                                        root.closeRequested()
                                    }
                                }

                                ActionButton {
                                    variant: "ghost"
                                    iconName: "star"
                                    text: commCard.expanded ? qsTr("Hide") : qsTr("Rate & Discuss")
                                    onClicked: {
                                        if (commCard.expanded) {
                                            root.expandedCommunityId = ""
                                        } else {
                                            root.expandedCommunityId = commCard.plId
                                            backend.loadCommunityComments(commCard.plId)
                                        }
                                    }
                                }
                            }

                            // Inline expanded Rate (1-5★) & Comments section
                            ColumnLayout {
                                visible: commCard.expanded
                                Layout.fillWidth: true
                                spacing: 6

                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: 1
                                    color: theme.hairline
                                }

                                Text {
                                    visible: (modelData.curatorNote || "").length > 0
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: qsTr("Curator note: %1").arg(modelData.curatorNote || "")
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: 11
                                    font.italic: true
                                    color: theme.secondaryText
                                    wrapMode: Text.Wrap
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Text {
                                        text: qsTr("Rate:")
                                        font.family: Tokens.monoFamily
                                        font.pixelSize: 11
                                        color: theme.mutedText
                                    }

                                    Repeater {
                                        model: [1, 2, 3, 4, 5]

                                        Rectangle {
                                            required property int modelData
                                            implicitWidth: 26
                                            implicitHeight: 24
                                            radius: 6
                                            color: starMouse.containsMouse ? theme.accentSoft : theme.surface1
                                            border.width: 1
                                            border.color: starMouse.containsMouse ? theme.accent : theme.hairline

                                            Text {
                                                anchors.centerIn: parent
                                                text: String(modelData) + "★"
                                                font.family: Tokens.monoFamily
                                                font.pixelSize: 10
                                                font.weight: Font.Bold
                                                color: theme.accent
                                            }

                                            MouseArea {
                                                id: starMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.rateCommunityPlaylist(commCard.plId, modelData)
                                            }
                                        }
                                    }
                                }

                                // Comments list
                                Text {
                                    visible: backend.communityCommentsLoading
                                    text: qsTr("Loading comments...")
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 10
                                    color: theme.mutedText
                                }

                                Repeater {
                                    model: commCard.expanded ? backend.communityComments : []

                                    Rectangle {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: cmtCol.implicitHeight + 12
                                        radius: 6
                                        color: theme.surface1
                                        border.width: 1
                                        border.color: theme.hairline

                                        ColumnLayout {
                                            id: cmtCol
                                            anchors.fill: parent
                                            anchors.margins: 6
                                            spacing: 2

                                            Text {
                                                text: "@" + (modelData.authorHandle || "member")
                                                textFormat: Text.PlainText
                                                font.family: Tokens.monoFamily
                                                font.pixelSize: 10
                                                font.weight: Font.Bold
                                                color: theme.accent
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData.body || ""
                                                textFormat: Text.PlainText
                                                font.family: Tokens.sansFamily
                                                font.pixelSize: 11
                                                color: theme.foreground
                                                wrapMode: Text.Wrap
                                            }
                                        }
                                    }
                                }

                                Text {
                                    visible: !backend.communityCommentsLoading && backend.communityComments.length === 0
                                    text: qsTr("No comments yet — be the first enrolled member to share a note.")
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: 10
                                    color: theme.mutedText
                                    wrapMode: Text.Wrap
                                }

                                // Enrolled-only comment composer
                                RowLayout {
                                    visible: backend.enrolled
                                    Layout.fillWidth: true
                                    spacing: 6

                                    SearchField {
                                        id: commentBox
                                        Layout.fillWidth: true
                                        iconName: "edit-3"
                                        placeholderText: qsTr("Add a comment...")
                                        onActiveFocusFieldChanged: {
                                            if (activeFocusField) {
                                                root.activeCommentField = commentBox
                                                root.commentFocused = true
                                            } else if (root.activeCommentField === commentBox) {
                                                root.commentFocused = false
                                                root.activeCommentField = null
                                            }
                                        }
                                        Component.onDestruction: {
                                            if (root.activeCommentField === commentBox) {
                                                root.activeCommentField = null
                                                root.commentFocused = false
                                            }
                                        }
                                        onAccepted: {
                                            if (text.trim().length >= 2) {
                                                backend.commentCommunityPlaylist(commCard.plId, text)
                                                text = ""
                                            }
                                        }
                                    }

                                    IconButton {
                                        iconName: "send"
                                        iconSize: 13
                                        buttonSize: 32
                                        circular: true
                                        tooltip: qsTr("Post comment")
                                        onClicked: {
                                            if (commentBox.text.trim().length >= 2) {
                                                backend.commentCommunityPlaylist(commCard.plId, commentBox.text)
                                                commentBox.text = ""
                                            }
                                        }
                                    }
                                }

                                ActionButton {
                                    visible: !backend.enrolled
                                    Layout.fillWidth: true
                                    variant: "ghost"
                                    iconName: "shield"
                                    text: qsTr("Enroll machine to rate & comment")
                                    onClicked: root.enrollRequested()
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        width: parent.width - 24
                        visible: discoverList.count === 0
                        spacing: Tokens.spaceSm

                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            textFormat: Text.PlainText
                            text: backend.communityLoading
                                  ? qsTr("Loading Community Playlist Hub...")
                                  : (backend.communityError.length > 0 ? backend.communityError : qsTr("No playlists matched your search."))
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBodySmall
                            color: theme.secondaryText
                            wrapMode: Text.Wrap
                        }

                        ActionButton {
                            visible: !backend.communityLoading
                            Layout.alignment: Qt.AlignHCenter
                            variant: "ghost"
                            iconName: "refresh"
                            text: qsTr("Retry")
                            onClicked: root.refreshDiscover()
                        }
                    }
                }
            }

            // AIMVC Live Weekly Schedule tab (from musicvideochannel.ai)
            ListView {
                id: scheduleList
                visible: root.activeTab === "schedule"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: backend.scheduleSlots

                delegate: Rectangle {
                    required property var modelData
                    readonly property bool isNow: modelData.position === "now"

                    width: scheduleList.width
                    height: 76
                    radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                    color: isNow ? theme.accentSoft : theme.surface2
                    border.width: 1
                    border.color: isNow ? theme.accent : theme.hairline

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            backend.tuneChannelById("mvc-live", false)
                            root.closeRequested()
                        }
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                textFormat: Text.PlainText
                                text: (modelData.dayName || "").toUpperCase()
                                font.family: Tokens.monoFamily
                                font.pixelSize: 10
                                font.weight: Font.Bold
                                color: isNow ? theme.accent : theme.mutedText
                            }

                            Item { Layout.fillWidth: true }

                            PillBadge {
                                text: isNow ? qsTr("ON AIR") : (modelData.position === "next" ? qsTr("UP NEXT") : qsTr("LATER"))
                                variant: isNow ? "live" : "mono"
                                pulsing: isNow
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: modelData.title || ""
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBodySmall
                            font.weight: Font.DemiBold
                            color: theme.foreground
                            elide: Text.ElideRight
                        }

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: (modelData.timeRange || "") + (modelData.durationLabel ? (" · " + modelData.durationLabel) : "")
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            color: theme.mutedText
                            elide: Text.ElideRight
                        }
                    }
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - 28
                    visible: scheduleList.count === 0
                    spacing: Tokens.spaceSm

                    Icon {
                        Layout.alignment: Qt.AlignHCenter
                        name: "radio"
                        size: 24
                        color: theme.mutedText
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Live schedule loads from musicvideochannel.ai")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBodySmall
                        color: theme.secondaryText
                        wrapMode: Text.Wrap
                    }

                    ActionButton {
                        Layout.alignment: Qt.AlignHCenter
                        variant: "ghost"
                        iconName: "refresh"
                        text: qsTr("Refresh schedule")
                        onClicked: backend.refreshBroadcastGuide()
                    }
                }
            }
        }
    }
}
