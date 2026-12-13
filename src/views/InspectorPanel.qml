import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Direction 1 right-hand 396px OCME Network & Ecosystem Discovery Inspector:
// - Tab 1 ("epg"): OCME Network Channels (Live EPG) + Smart Playlists + Community Hub
// - Tab 2 ("ecosystem"): Showrunner House (DID Provenance) + Featured Creators (CubiCube domains)
// - Tab 3 ("lineup"): In This Broadcast track lineup + Weekly TV Guide + Network Access
Rectangle {
    id: root

    property string activePane: "epg" // "epg" | "ecosystem" | "lineup"
    property string channelSubTab: "ocme" // "ocme" | "smart" | "community"
    readonly property bool searchFocused: smartSearchField.activeFocusField || communitySearchField.activeFocusField

    signal paneChanged(string pane)
    signal editPlaylistRequested(string channelId)
    signal openAddPlaylistRequested()
    signal openShareVideoRequested()

    implicitWidth: Tokens.px(396)
    color: theme.panelBg

    // Crisp 1px left hairline border
    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: 1
        color: theme.borderPanel
    }

    // Aggregate unique Showrunner houses across all live OCME channels for instant cross-network exploration.
    readonly property var networkShowrunners: {
        const list = []
        const seen = {}
        const channels = backend.ocmeChannels || []
        for (let i = 0; i < channels.length; ++i) {
            const ch = channels[i]
            const dom = (ch.showrunnerDomain || "").trim().toLowerCase()
            const url = (ch.showrunnerUrl || "").trim()
            if (dom.length > 0 && !seen[dom]) {
                seen[dom] = true
                list.push({
                    domain: dom,
                    url: url.length > 0 ? url : ("https://" + dom),
                    name: ch.showrunnerName || dom
                })
            }
        }
        return list
    }

    // Active channel creators, falling back to aggregated OCME network creators when watching standby/Smart channels.
    readonly property var displayCreators: {
        if (backend.liveCreators && backend.liveCreators.length > 0)
            return backend.liveCreators
        const agg = []
        const seen = {}
        const channels = backend.ocmeChannels || []
        for (let i = 0; i < channels.length; ++i) {
            const crs = channels[i].creators || []
            for (let j = 0; j < crs.length; ++j) {
                const c = crs[j]
                const key = (c.name || "").toLowerCase() + "|" + (c.cubiDomain || "").toLowerCase()
                if (c.name && !seen[key]) {
                    seen[key] = true
                    agg.push(c)
                }
            }
        }
        return agg
    }

    function originVariantForCreator(creator, idx) {
        const role = (creator.role || "").toLowerCase()
        if (role.indexOf("showrunner") >= 0 || role.indexOf("host") >= 0)
            return "showrunner"
        if (creator.cubiDomain && creator.cubiDomain.length > 0)
            return (idx % 3 === 1) ? "ocme" : "cubi"
        return "aimv"
    }

    function originLabelForCreator(creator, idx) {
        const v = originVariantForCreator(creator, idx)
        if (v === "showrunner") return "SHOWRUNNER"
        if (v === "ocme") return "OCME"
        if (v === "cubi") return "CUBI"
        return "AIMV"
    }

    function padTwo(n) {
        return n < 10 ? ("0" + n) : String(n)
    }

    function openSmartTab() {
        root.paneChanged("epg")
        root.channelSubTab = "smart"
        backend.filteredChannels.categoryFilter = "smart"
    }

    function openCommunityTab() {
        root.paneChanged("epg")
        root.channelSubTab = "community"
        if (backend.communityPlaylists.length === 0)
            backend.refreshCommunityPlaylists("", "", "", false, "featured")
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // TOP 3-TAB BAR (Channels (N) / Ecosystem / In Broadcast)
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Tokens.px(52)
            color: theme.railBg

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: theme.borderPanel
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                anchors.topMargin: 11
                anchors.bottomMargin: 10
                spacing: 4

                Repeater {
                    model: [
                        {
                            key: "epg",
                            label: qsTr("Channels (%1)").arg(backend.ocmeChannels ? backend.ocmeChannels.length : 0)
                        },
                        { key: "ecosystem", label: qsTr("Ecosystem") },
                        { key: "lineup", label: qsTr("In Broadcast") }
                    ]

                    Rectangle {
                        id: tabBtn
                        required property var modelData
                        readonly property bool active: root.activePane === modelData.key

                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Tokens.radiusBtn
                        color: active
                               ? theme.surfaceHover
                               : (tabHover.containsMouse ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.04) : "transparent")
                        border.width: 1
                        border.color: active ? theme.borderIdle : "transparent"

                        Behavior on color { ColorAnimation { duration: Tokens.durationFast } }

                        Text {
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: tabBtn.modelData.label
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontCaption
                            font.weight: tabBtn.active ? Font.DemiBold : Font.Medium
                            color: tabBtn.active ? theme.foreground
                                                 : (tabHover.containsMouse ? theme.inkTitle : theme.inkMeta)
                            elide: Text.ElideRight
                        }

                        MouseArea {
                            id: tabHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.paneChanged(tabBtn.modelData.key)
                        }
                    }
                }
            }
        }

        // SCROLLABLE BODY AREA (Zero outer window scroll; smooth inner pane scroll)
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            // =================================================================
            // PANE 1: CHANNELS (OCME LIVE EPG + SMART PLAYLISTS + COMMUNITY)
            // =================================================================
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10
                visible: root.activePane === "epg"

                // Sub-mode switcher (OCME / Smart / Community) + Refresh
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [
                            { key: "ocme", label: qsTr("OCME") },
                            { key: "smart", label: qsTr("Smart (%1)").arg(backend.smartChannelCount) },
                            { key: "community", label: qsTr("Community") }
                        ]

                        Rectangle {
                            id: subPill
                            required property var modelData
                            readonly property bool selected: root.channelSubTab === modelData.key

                            implicitHeight: Tokens.px(24)
                            implicitWidth: subTxt.implicitWidth + 16
                            radius: Tokens.radiusBtn
                            color: selected ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.18)
                                            : theme.chassis
                            border.width: 1
                            border.color: selected ? theme.accent : theme.borderPanel

                            Text {
                                id: subTxt
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: subPill.modelData.label
                                font.family: Tokens.monoFamily
                                font.pixelSize: Tokens.fontMeta
                                font.weight: subPill.selected ? Font.DemiBold : Font.Medium
                                color: subPill.selected ? theme.foreground : theme.inkMeta
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.channelSubTab = subPill.modelData.key
                                    if (subPill.modelData.key === "smart")
                                        backend.filteredChannels.categoryFilter = "smart"
                                    else if (subPill.modelData.key === "community" && backend.communityPlaylists.length === 0)
                                        backend.refreshCommunityPlaylists("", "", "", false, "featured")
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    IconButton {
                        visible: root.channelSubTab === "ocme"
                        iconName: "refresh"
                        iconSize: 13
                        buttonSize: 24
                        tooltip: qsTr("Refresh OCME directory")
                        onClicked: backend.refreshOcmeDirectory(true)
                    }

                    IconButton {
                        visible: root.channelSubTab === "smart"
                        iconName: "plus"
                        iconSize: 13
                        buttonSize: 24
                        tooltip: qsTr("Create Smart Playlist")
                        onClicked: root.openAddPlaylistRequested()
                    }
                }

                // --- 1A: OCME NETWORK CHANNELS (LIVE EPG) ---
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 10
                    visible: root.channelSubTab === "ocme"

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("OCME Network Channels")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.DemiBold
                            color: theme.foreground
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            textFormat: Text.PlainText
                            text: backend.ocmeDirectoryLoading ? qsTr("SYNCING…") : qsTr("LIVE EPG")
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontMicro + 0.5
                            font.weight: Font.Medium
                            font.letterSpacing: 0.6
                            color: theme.inkMeta
                        }
                    }

                    ListView {
                        id: ocmeListView
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 10
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: backend.ocmeChannels

                        delegate: Rectangle {
                            id: epgCard
                            required property var modelData
                            readonly property bool active: backend.currentChannelId === modelData.id
                            readonly property bool isStandby: !modelData.playable || modelData.channelMode === "test"
                            readonly property bool isLiveNow: modelData.live === true && !isStandby
                            readonly property int pct: Math.round((modelData.liveProgress || 0) * 100)

                            width: ocmeListView.width
                            implicitHeight: Tokens.px(78)
                            radius: Tokens.radiusRow
                            color: active
                                   ? theme.surfaceHover
                                   : (cardMouse.containsMouse ? theme.surfaceHover : theme.chassis)
                            border.width: 1
                            border.color: active
                                          ? theme.accent
                                          : (cardMouse.containsMouse ? theme.borderIdle : theme.borderPanel)

                            Behavior on color { ColorAnimation { duration: Tokens.durationFast } }
                            Behavior on border.color { ColorAnimation { duration: Tokens.durationFast } }

                            Timer {
                                id: epgWarmTimer
                                interval: 180
                                repeat: false
                                onTriggered: {
                                    if (!epgCard.isStandby && !epgCard.active)
                                        backend.warmChannel(epgCard.modelData.id)
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 10

                                // Left 92x58 Thumbnail / Standby Slot with 01..07 badge
                                Rectangle {
                                    Layout.preferredWidth: Tokens.px(92)
                                    Layout.preferredHeight: Tokens.px(58)
                                    radius: Tokens.radiusBtn
                                    color: theme.railBg
                                    border.width: 1
                                    border.color: theme.borderPanel
                                    clip: true

                                    CrossfadeImage {
                                        anchors.fill: parent
                                        visible: !epgCard.isStandby && (epgCard.modelData.thumbnailUrl || "").length > 0
                                        source: epgCard.modelData.thumbnailUrl || ""
                                        decodeWidth: 184
                                        decodeHeight: 116
                                    }

                                    // Crisp subtle gradient + standby/fallback typography
                                    Rectangle {
                                        anchors.fill: parent
                                        visible: epgCard.isStandby || (epgCard.modelData.thumbnailUrl || "").length === 0
                                        gradient: Gradient {
                                            GradientStop { position: 0.0; color: theme.surfaceHover }
                                            GradientStop { position: 1.0; color: theme.chassis }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            textFormat: Text.PlainText
                                            text: epgCard.isStandby
                                                  ? qsTr("STANDBY")
                                                  : (epgCard.modelData.shortName || "OCME").toUpperCase()
                                            font.family: Tokens.monoFamily
                                            font.pixelSize: Tokens.fontMicro
                                            font.letterSpacing: 0.8
                                            color: theme.inkMeta
                                        }
                                    }

                                    // Channel Number Pill (01..07)
                                    Rectangle {
                                        anchors.top: parent.top
                                        anchors.left: parent.left
                                        anchors.margins: 4
                                        implicitWidth: chNumTxt.implicitWidth + 8
                                        implicitHeight: 16
                                        radius: 2
                                        color: epgCard.active ? theme.accentDeep : "#d906050b"

                                        Text {
                                            id: chNumTxt
                                            anchors.centerIn: parent
                                            textFormat: Text.PlainText
                                            text: root.padTwo(epgCard.modelData.channelNumber || 0)
                                            font.family: Tokens.monoFamily
                                            font.pixelSize: Math.max(8, Tokens.px(8.5))
                                            font.weight: Font.DemiBold
                                            color: "#ffffff"
                                        }
                                    }

                                    // Mini live progress bar along bottom edge of active/live thumbnail
                                    Rectangle {
                                        visible: epgCard.isLiveNow && epgCard.pct > 0
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        height: 2
                                        color: "#33ffffff"

                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: parent.width * Math.max(0, Math.min(1, epgCard.modelData.liveProgress || 0))
                                            color: epgCard.active ? theme.accent : Tokens.liveGreen
                                        }
                                    }
                                }

                                // Right Metadata Column
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    spacing: 2

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Text {
                                            Layout.fillWidth: true
                                            textFormat: Text.PlainText
                                            text: epgCard.modelData.title || ""
                                            font.family: Tokens.sansFamily
                                            font.pixelSize: Tokens.fontBodySmall
                                            font.weight: Font.Medium
                                            color: epgCard.isStandby ? theme.secondaryText : theme.inkTitle
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: epgCard.isLiveNow ? qsTr("LIVE") : qsTr("STANDBY")
                                            font.family: Tokens.monoFamily
                                            font.pixelSize: Math.max(8, Tokens.px(8.5))
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 0.5
                                            color: epgCard.isLiveNow ? Tokens.liveGreen : theme.inkMeta
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: {
                                            const show = epgCard.modelData.liveShowTitle || ""
                                            if (show.length > 0 && epgCard.isLiveNow)
                                                return epgCard.pct > 0 ? (show + " · " + epgCard.pct + "%") : show
                                            return epgCard.modelData.tagline || ""
                                        }
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontCaption
                                        color: theme.mutedText
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: epgCard.modelData.domain || ""
                                        font.family: Tokens.monoFamily
                                        font.pixelSize: Tokens.fontMicro
                                        color: theme.inkDomain
                                        elide: Text.ElideRight
                                    }
                                }
                            }

                            MouseArea {
                                id: cardMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onEntered: epgWarmTimer.restart()
                                onExited: epgWarmTimer.stop()
                                onClicked: {
                                    if (epgCard.isStandby)
                                        backend.showToast(qsTr("%1 is currently on standby").arg(epgCard.modelData.title), "info")
                                    else
                                        backend.tuneChannelById(epgCard.modelData.id)
                                }
                            }
                        }
                    }
                }

                // --- 1B: SMART PLAYLISTS & OPEN ARCHIVE ---
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 8
                    visible: root.channelSubTab === "smart"

                    SearchField {
                        id: smartSearchField
                        Layout.fillWidth: true
                        placeholderText: qsTr("Filter Smart Channels, M3U, Open Cinema…")
                        onTextChanged: backend.filteredChannels.searchQuery = text
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Repeater {
                            model: [
                                { key: "smart", label: qsTr("Smart") },
                                { key: "favorites", label: qsTr("★ Favs") },
                                { key: "open", label: qsTr("Open") },
                                { key: "all", label: qsTr("All") }
                            ]

                            Rectangle {
                                id: smChip
                                required property var modelData
                                readonly property bool sel: backend.filteredChannels.categoryFilter === modelData.key
                                implicitHeight: 22
                                implicitWidth: smChipTxt.implicitWidth + 12
                                radius: Tokens.radiusBadge
                                color: sel ? theme.surfaceHover : "transparent"
                                border.width: 1
                                border.color: sel ? theme.borderIdle : theme.borderPanel

                                Text {
                                    id: smChipTxt
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: smChip.modelData.label
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: Tokens.fontMicro
                                    color: smChip.sel ? theme.foreground : theme.inkMeta
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.filteredChannels.categoryFilter = smChip.modelData.key
                                }
                            }
                        }
                    }

                    ListView {
                        id: smartListView
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 8
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: backend.filteredChannels

                        delegate: Rectangle {
                            id: smRow
                            required property string channelId
                            required property string title
                            required property string subtitle
                            required property string badge
                            required property string kind
                            required property bool favorite
                            required property int sourceIndex
                            readonly property bool active: backend.currentChannelId === channelId

                            width: smartListView.width
                            implicitHeight: Tokens.px(58)
                            radius: Tokens.radiusRow
                            color: active ? theme.surfaceHover : (smMouse.containsMouse ? theme.surfaceHover : theme.chassis)
                            border.width: 1
                            border.color: active ? theme.accent : (smMouse.containsMouse ? theme.borderIdle : theme.borderPanel)

                            Timer {
                                id: smWarmTimer
                                interval: 180
                                repeat: false
                                onTriggered: {
                                    if (!smRow.active)
                                        backend.warmChannel(smRow.channelId)
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 8
                                spacing: 8

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Text {
                                            Layout.fillWidth: true
                                            textFormat: Text.PlainText
                                            text: smRow.title
                                            font.family: Tokens.sansFamily
                                            font.pixelSize: Tokens.fontBodySmall
                                            font.weight: Font.Medium
                                            color: theme.inkTitle
                                            elide: Text.ElideRight
                                        }

                                        PillBadge {
                                            text: smRow.badge
                                            variant: smRow.kind === "smart" ? "aimv" : "subtle"
                                            compact: true
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: smRow.subtitle
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontCaption
                                        color: theme.mutedText
                                        elide: Text.ElideRight
                                    }
                                }

                                IconButton {
                                    visible: smRow.kind === "smart"
                                    iconName: "edit-3"
                                    iconSize: 12
                                    buttonSize: 24
                                    tooltip: qsTr("Edit Playlist")
                                    onClicked: root.editPlaylistRequested(smRow.channelId)
                                }

                                IconButton {
                                    iconName: smRow.favorite ? "star-filled" : "star"
                                    iconSize: 12
                                    buttonSize: 24
                                    onClicked: backend.toggleFavorite(smRow.channelId)
                                }
                            }

                            MouseArea {
                                id: smMouse
                                anchors.fill: parent
                                anchors.rightMargin: smRow.kind === "smart" ? 60 : 34
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onEntered: smWarmTimer.restart()
                                onExited: smWarmTimer.stop()
                                onClicked: backend.tuneChannel(smRow.sourceIndex)
                                onDoubleClicked: {
                                    if (smRow.kind === "smart")
                                        root.editPlaylistRequested(smRow.channelId)
                                }
                            }
                        }
                    }
                }

                // --- 1C: COMMUNITY PLAYLIST HUB ---
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 8
                    visible: root.channelSubTab === "community"

                    SearchField {
                        id: communitySearchField
                        Layout.fillWidth: true
                        placeholderText: qsTr("Search community playlists…")
                        onTextChanged: backend.refreshCommunityPlaylists(text, "", "", false, "featured")
                    }

                    ListView {
                        id: communityListView
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 8
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: backend.communityPlaylists

                        delegate: Rectangle {
                            id: commCard
                            required property var modelData
                            width: communityListView.width
                            implicitHeight: Tokens.px(66)
                            radius: Tokens.radiusRow
                            color: theme.chassis
                            border.width: 1
                            border.color: theme.borderPanel

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: commCard.modelData.title || ""
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontBodySmall
                                        font.weight: Font.Medium
                                        color: theme.inkTitle
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: (commCard.modelData.authorHandle ? ("@" + commCard.modelData.authorHandle + " · ") : "")
                                              + (commCard.modelData.itemCount || 0) + " " + qsTr("tracks")
                                        font.family: Tokens.monoFamily
                                        font.pixelSize: Tokens.fontMeta
                                        color: theme.inkMeta
                                        elide: Text.ElideRight
                                    }
                                }

                                ActionButton {
                                    variant: "primary"
                                    text: qsTr("Import")
                                    onClicked: backend.importCommunityPlaylist(commCard.modelData.id || commCard.modelData.slug, true)
                                }
                            }
                        }
                    }
                }
            }

            // =================================================================
            // PANE 2: ECOSYSTEM & PROVENANCE (SHOWRUNNER HOUSE + CREATORS)
            // =================================================================
            Flickable {
                id: ecoFlick
                anchors.fill: parent
                anchors.margins: 14
                visible: root.activePane === "ecosystem"
                contentWidth: width
                contentHeight: ecoCol.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ColumnLayout {
                    id: ecoCol
                    width: ecoFlick.width
                    spacing: 12

                    // Section Header: Showrunner House / DID PROVENANCE
                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("Showrunner House")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.DemiBold
                            color: theme.foreground
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("DID PROVENANCE")
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontMicro + 0.5
                            font.weight: Font.Medium
                            font.letterSpacing: 0.6
                            color: theme.inkMeta
                        }
                    }

                    // Showrunner House Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: srCardCol.implicitHeight + 28
                        radius: Tokens.radiusPanel
                        color: theme.chassis
                        border.width: 1
                        border.color: theme.borderPanel

                        readonly property var sr: backend.liveShowrunner || ({})
                        readonly property string srDomain: sr.domain || "musicvideoshow.ai"
                        readonly property string srUrl: sr.url || "https://musicvideoshow.ai"
                        readonly property bool isMvsHouse: srDomain.toLowerCase() === "musicvideoshow.ai"

                        ColumnLayout {
                            id: srCardCol
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 10

                            // Official AI Music Video Show Braille Logo or Showrunner House Name
                            Image {
                                visible: parent.parent.isMvsHouse
                                Layout.preferredHeight: Tokens.px(32)
                                Layout.preferredWidth: Tokens.px(110)
                                fillMode: Image.PreserveAspectFit
                                horizontalAlignment: Image.AlignLeft
                                smooth: true
                                mipmap: true
                                source: "qrc:/brand/ai-music-video-show-logo-full-white.png"
                            }

                            Text {
                                visible: !parent.parent.isMvsHouse
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: parent.parent.sr.name || parent.parent.sr.label || parent.parent.srDomain
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontTitle
                                font.weight: Font.DemiBold
                                color: theme.foreground
                                elide: Text.ElideRight
                            }

                            // Clickable Primary Domain Chip + DID VERIFIED Badge
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Rectangle {
                                    implicitHeight: Tokens.px(24)
                                    implicitWidth: srDomTxt.implicitWidth + 16
                                    radius: Tokens.radiusBtn
                                    color: srDomMouse.containsMouse ? theme.surfaceHover : theme.panelBg
                                    border.width: 1
                                    border.color: srDomMouse.containsMouse ? theme.accent : theme.borderPanel

                                    Text {
                                        id: srDomTxt
                                        anchors.centerIn: parent
                                        textFormat: Text.PlainText
                                        text: srCardCol.parent.srDomain + " ↗"
                                        font.family: Tokens.monoFamily
                                        font.pixelSize: Tokens.fontMicro + 0.5
                                        color: srDomMouse.containsMouse ? theme.foreground : theme.inkTitle
                                    }

                                    MouseArea {
                                        id: srDomMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.openExternalEcosystemUrl(srCardCol.parent.srUrl)
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                PillBadge {
                                    visible: srCardCol.parent.sr.didVerified === true
                                    text: qsTr("DID VERIFIED")
                                    variant: "did"
                                }
                            }

                            // Hairline + Sister OCME Showrunner House Domain Chips
                            Rectangle {
                                visible: root.networkShowrunners.length > 0
                                Layout.fillWidth: true
                                height: 1
                                color: theme.borderPanel
                            }

                            Flow {
                                visible: root.networkShowrunners.length > 0
                                Layout.fillWidth: true
                                spacing: 6

                                Repeater {
                                    model: root.networkShowrunners

                                    Rectangle {
                                        id: houseChip
                                        required property var modelData
                                        implicitHeight: Tokens.px(22)
                                        implicitWidth: houseChipTxt.implicitWidth + 14
                                        radius: Tokens.radiusBtn
                                        color: houseMouse.containsMouse ? theme.surfaceHover : theme.panelBg
                                        border.width: 1
                                        border.color: houseMouse.containsMouse ? theme.accent : theme.borderPanel

                                        Text {
                                            id: houseChipTxt
                                            anchors.centerIn: parent
                                            textFormat: Text.PlainText
                                            text: houseChip.modelData.domain
                                            font.family: Tokens.monoFamily
                                            font.pixelSize: Tokens.fontMicro + 0.5
                                            color: houseMouse.containsMouse ? theme.foreground : theme.mutedText
                                        }

                                        MouseArea {
                                            id: houseMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.openExternalEcosystemUrl(houseChip.modelData.url)
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Section Header: Featured Creators / N ON PROGRAM
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("Featured Creators")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.DemiBold
                            color: theme.foreground
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("%1 ON PROGRAM").arg(root.displayCreators.length)
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontMicro + 0.5
                            font.weight: Font.Medium
                            font.letterSpacing: 0.6
                            color: theme.inkMeta
                        }
                    }

                    // Creator Rows with Neo-Surface Origin Badges & Clickable CubiCube Domains
                    Repeater {
                        model: root.displayCreators

                        Rectangle {
                            id: creatorRow
                            required property var modelData
                            required property int index
                            readonly property bool hasDomain: (modelData.cubiDomain || "").length > 0
                                                              && (modelData.cubiUrl || "").length > 0

                            Layout.fillWidth: true
                            implicitHeight: Tokens.px(54)
                            radius: Tokens.radiusRow
                            color: crMouse.containsMouse ? theme.surfaceHover : theme.chassis
                            border.width: 1
                            border.color: crMouse.containsMouse ? theme.borderIdle : theme.borderPanel

                            Behavior on color { ColorAnimation { duration: Tokens.durationFast } }
                            Behavior on border.color { ColorAnimation { duration: Tokens.durationFast } }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Text {
                                            textFormat: Text.PlainText
                                            text: creatorRow.modelData.name || ""
                                            font.family: Tokens.sansFamily
                                            font.pixelSize: Tokens.fontBodySmall + 0.5
                                            font.weight: Font.Medium
                                            color: theme.foreground
                                            elide: Text.ElideRight
                                            Layout.maximumWidth: ecoCol.width * 0.50
                                        }

                                        PillBadge {
                                            text: root.originLabelForCreator(creatorRow.modelData, creatorRow.index)
                                            variant: root.originVariantForCreator(creatorRow.modelData, creatorRow.index)
                                            compact: true
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: creatorRow.hasDomain
                                              ? (creatorRow.modelData.cubiDomain + " ↗")
                                              : qsTr("CubiCube Verified Artist")
                                        font.family: Tokens.monoFamily
                                        font.pixelSize: Tokens.fontMicro + 0.5
                                        color: creatorRow.hasDomain && crMouse.containsMouse
                                               ? theme.accentBright : theme.inkMeta
                                        elide: Text.ElideRight
                                    }
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    text: {
                                        if (creatorRow.modelData.sharePercent !== undefined
                                            && creatorRow.modelData.sharePercent > 0)
                                            return Math.round(creatorRow.modelData.sharePercent) + "%"
                                        const cnt = creatorRow.modelData.itemCount || 1
                                        return root.padTwo(cnt) + " TRK"
                                    }
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: Tokens.fontMicro + 0.5
                                    font.weight: Font.Medium
                                    color: theme.inkMeta
                                }
                            }

                            MouseArea {
                                id: crMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: creatorRow.hasDomain ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: {
                                    if (creatorRow.hasDomain)
                                        backend.openExternalEcosystemUrl(creatorRow.modelData.cubiUrl)
                                }
                            }
                        }
                    }

                    // Empty state fallback if directory is still loading
                    Text {
                        visible: root.displayCreators.length === 0
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: qsTr("Tune any live OCME broadcast channel to inspect its Showrunner and Creator CubiCube credits.")
                        wrapMode: Text.Wrap
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBodySmall
                        color: theme.inkMeta
                    }
                }
            }

            // =================================================================
            // PANE 3: IN BROADCAST (PROGRAM TRACK LINEUP + SCHEDULE + HUB)
            // =================================================================
            Flickable {
                id: lineupFlick
                anchors.fill: parent
                anchors.margins: 14
                visible: root.activePane === "lineup"
                contentWidth: width
                contentHeight: lineupCol.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ColumnLayout {
                    id: lineupCol
                    width: lineupFlick.width
                    spacing: 10

                    // Header: In This Broadcast / Active Show Title
                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("In This Broadcast")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.DemiBold
                            color: theme.foreground
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            Layout.maximumWidth: lineupCol.width * 0.48
                            textFormat: Text.PlainText
                            text: (backend.liveShowTitle || backend.currentTitle || "OCME").toUpperCase()
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontMicro + 0.5
                            font.weight: Font.Medium
                            font.letterSpacing: 0.5
                            color: theme.inkMeta
                            elide: Text.ElideRight
                        }
                    }

                    // Program Track Lineup (01..NN)
                    Repeater {
                        model: backend.liveProgramItems

                        Rectangle {
                            id: trackRow
                            required property var modelData
                            required property int index
                            readonly property bool playingNow: index === 0
                            readonly property bool hasCubi: (modelData.creatorCubiUrl || "").length > 0

                            Layout.fillWidth: true
                            implicitHeight: Tokens.px(54)
                            radius: Tokens.radiusRow
                            color: playingNow ? theme.surfaceHover
                                              : (trkMouse.containsMouse ? theme.surfaceHover : theme.chassis)
                            border.width: 1
                            border.color: playingNow ? theme.accent
                                                     : (trkMouse.containsMouse ? theme.borderIdle : theme.borderPanel)

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 10

                                Text {
                                    Layout.preferredWidth: 22
                                    textFormat: Text.PlainText
                                    text: root.padTwo(trackRow.index + 1)
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: Tokens.fontMeta
                                    font.weight: Font.Medium
                                    color: trackRow.playingNow ? theme.accentBright : theme.inkMeta
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: trackRow.modelData.title || ""
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontBodySmall
                                        font.weight: Font.Medium
                                        color: theme.foreground
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: (trackRow.modelData.creatorName || qsTr("Open Creator"))
                                              + (trackRow.modelData.creatorCubiDomain
                                                 ? (" · " + trackRow.modelData.creatorCubiDomain + " ↗")
                                                 : "")
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontMeta + 0.5
                                        color: trackRow.hasCubi && trkMouse.containsMouse
                                               ? theme.accentBright : theme.mutedText
                                        elide: Text.ElideRight
                                    }
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    text: trackRow.modelData.durationLabel || ""
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: Tokens.fontMicro + 0.5
                                    color: theme.inkMeta
                                }
                            }

                            MouseArea {
                                id: trkMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: trackRow.hasCubi ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: {
                                    if (trackRow.hasCubi)
                                        backend.openExternalEcosystemUrl(trackRow.modelData.creatorCubiUrl)
                                }
                            }
                        }
                    }

                    // Up Next Weekly TV Guide Slots
                    RowLayout {
                        visible: backend.scheduleSlots && backend.scheduleSlots.length > 0
                        Layout.fillWidth: true
                        Layout.topMargin: 6

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("Up Next · TV Guide")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.DemiBold
                            color: theme.foreground
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("SCHEDULE")
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontMicro + 0.5
                            color: theme.inkMeta
                        }
                    }

                    Repeater {
                        model: backend.scheduleSlots ? backend.scheduleSlots.slice(0, 5) : []

                        Rectangle {
                            id: slotRow
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: Tokens.px(44)
                            radius: Tokens.radiusRow
                            color: modelData.isCurrent ? theme.surfaceHover : theme.chassis
                            border.width: 1
                            border.color: modelData.isCurrent ? theme.accent : theme.borderPanel

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                PillBadge {
                                    visible: slotRow.modelData.position === "now" || slotRow.modelData.position === "next"
                                    text: slotRow.modelData.position === "now" ? "NOW" : "NEXT"
                                    variant: slotRow.modelData.position === "now" ? "live" : "showrunner"
                                    compact: true
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: slotRow.modelData.title || ""
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontCaption
                                        font.weight: Font.Medium
                                        color: theme.inkTitle
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: (slotRow.modelData.dayName || "") + " · " + (slotRow.modelData.timeRange || "")
                                        font.family: Tokens.monoFamily
                                        font.pixelSize: Tokens.fontMicro
                                        color: theme.inkMeta
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }

                    // Footer: Network Access / OPEN WEB
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 8

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("Network Access")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.DemiBold
                            color: theme.foreground
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("OPEN WEB")
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontMicro + 0.5
                            font.letterSpacing: 0.6
                            color: theme.inkMeta
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        rowSpacing: 8
                        columnSpacing: 8

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: Tokens.px(34)
                            radius: Tokens.radiusBtn
                            color: smHubMouse.containsMouse ? theme.surfaceHover : theme.chassis
                            border.width: 1
                            border.color: smHubMouse.containsMouse ? theme.accent : theme.borderPanel

                            Text {
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: qsTr("Smart Playlists ↗")
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                font.weight: Font.Medium
                                color: theme.inkTitle
                            }
                            MouseArea {
                                id: smHubMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.openSmartTab()
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: Tokens.px(34)
                            radius: Tokens.radiusBtn
                            color: cmHubMouse.containsMouse ? theme.surfaceHover : theme.chassis
                            border.width: 1
                            border.color: cmHubMouse.containsMouse ? theme.accent : theme.borderPanel

                            Text {
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: qsTr("Community Hub ↗")
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                font.weight: Font.Medium
                                color: theme.inkTitle
                            }
                            MouseArea {
                                id: cmHubMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.openCommunityTab()
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: Tokens.px(34)
                            radius: Tokens.radiusBtn
                            color: guideWebMouse.containsMouse ? theme.surfaceHover : theme.chassis
                            border.width: 1
                            border.color: guideWebMouse.containsMouse ? theme.accent : theme.borderPanel

                            Text {
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: qsTr("Full TV Guide ↗")
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                font.weight: Font.Medium
                                color: theme.inkTitle
                            }
                            MouseArea {
                                id: guideWebMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.openExternalEcosystemUrl(
                                    backend.currentTvGuideUrl.length > 0
                                    ? backend.currentTvGuideUrl
                                    : "https://www.musicvideochannel.ai/tv-guide")
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: Tokens.px(34)
                            radius: Tokens.radiusBtn
                            color: uploadBtnMouse.containsMouse ? theme.surfaceHover : theme.chassis
                            border.width: 1
                            border.color: uploadBtnMouse.containsMouse ? theme.accent : theme.borderPanel

                            Text {
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: qsTr("Share Video ↗")
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                font.weight: Font.Medium
                                color: theme.inkTitle
                            }
                            MouseArea {
                                id: uploadBtnMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.openShareVideoRequested()
                            }
                        }
                    }
                }
            }
        }
    }
}
