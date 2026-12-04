import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Bezz — Right-side frosted-glass Omarchy Agent OS Co-Drive Rail.
// Features an animated VJ audio-equalizer avatar, Observe/Co-Drive/Autopilot,
// instant Take the Wheel, OS Grant badge, Surprise Me crate-digger, rich
// StyledText replies, and interactive Playlist Cards with Watch, Save, Edit
// (Playlist Studio), and Share actions.
Item {
    id: root

    property Item backdropSource: null
    property bool open: false
    property bool rightToLeft: false

    signal closeRequested()
    signal openConsentRequested()
    signal editPlaylistRequested(string channelId)
    signal sharePlaylistRequested(string channelId)

    readonly property bool inputFocused: root.open && promptField.activeFocusField
    readonly property int edgeMargin: (parent && parent.width < 520) ? 10 : 14

    onOpenChanged: {
        if (!open)
            promptField.clearFocus()
    }

    function focusPrompt() {
        promptField.focusInput()
    }

    width: Math.min(Tokens.px(396), parent ? Math.max(280, parent.width - edgeMargin * 2) : 396)
    anchors.top: parent.top
    anchors.bottom: parent.bottom
    anchors.margins: edgeMargin
    x: {
        if (!parent)
            return edgeMargin
        if (root.rightToLeft)
            return root.open ? edgeMargin : (-width - 20)
        return root.open ? (parent.width - width - edgeMargin) : (parent.width + 20)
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
        anchors.fill: parent
        clip: true
        backdropSource: root.backdropSource
        fillColor: theme.glassFillStrong
        borderColor: theme.glassBorder
        cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 14

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: root.width < 340 ? Tokens.spaceMd : Tokens.spaceLg
            spacing: Tokens.spaceMd
            LayoutMirroring.enabled: root.rightToLeft
            LayoutMirroring.childrenInherit: true

            // Top Header Bar with animated 3-bar VJ Equalizer Avatar
            RowLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: parent.width
                spacing: 6

                // Animated VJ EQ Avatar badge
                Rectangle {
                    id: eqAvatar
                    implicitWidth: 28
                    implicitHeight: 28
                    radius: 8
                    color: bezz.wheelHeld
                         ? Qt.rgba(theme.warningColor.r, theme.warningColor.g, theme.warningColor.b, 0.22)
                         : (bezz.busy ? theme.accent : theme.accentSoft)
                    border.width: 1
                    border.color: bezz.wheelHeld ? theme.warningColor : theme.accent

                    Behavior on color { ColorAnimation { duration: Tokens.durationFast } }

                    Row {
                        anchors.centerIn: parent
                        spacing: 2.5

                        Repeater {
                            model: [
                                { minH: 5, maxH: 15, dur: 380 },
                                { minH: 8, maxH: 18, dur: 310 },
                                { minH: 4, maxH: 13, dur: 440 }
                            ]

                            Rectangle {
                                required property var modelData
                                required property int index
                                width: 3
                                height: bezz.wheelHeld ? 4 : (bezz.busy ? modelData.maxH : (index === 1 ? 11 : 7))
                                radius: 1.5
                                anchors.verticalCenter: parent.verticalCenter
                                color: bezz.wheelHeld
                                     ? theme.warningColor
                                     : (bezz.busy ? theme.accentForeground : theme.accent)

                                SequentialAnimation on height {
                                    running: root.open && bezz.busy && !bezz.wheelHeld
                                    loops: Animation.Infinite
                                    NumberAnimation {
                                        from: modelData.minH
                                        to: modelData.maxH
                                        duration: modelData.dur
                                        easing.type: Easing.InOutSine
                                    }
                                    NumberAnimation {
                                        from: modelData.maxH
                                        to: modelData.minH
                                        duration: modelData.dur
                                        easing.type: Easing.InOutSine
                                    }
                                }
                            }
                        }
                    }
                }

                ColumnLayout {
                    spacing: 0

                    Text {
                        text: "Bezz"
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontTitle
                        font.weight: Font.Bold
                        color: theme.foreground
                    }
                }

                PillBadge {
                    visible: root.width >= 310
                    Layout.minimumWidth: 0
                    Layout.maximumWidth: root.width < 430 ? 112 : 146
                    maxWidth: root.width < 430 ? 112 : 146
                    text: bezz.effectiveHarnessBadge
                    variant: bezz.osAgentActive ? "accent" : "mono"
                }

                PillBadge {
                    visible: bezz.mcpRunning && root.width >= 440
                    text: "MCP"
                    variant: "mono"
                }

                Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

                ActionButton {
                    objectName: "bezzOsGrantBtn"
                    variant: bezz.consentGranted ? "ghost" : "subtle"
                    iconName: "shield"
                    iconSize: 13
                    text: root.width >= 435 ? qsTr("OS Grant") : ""
                    implicitHeight: 28
                    leftPadding: root.width >= 435 ? 10 : 8
                    rightPadding: root.width >= 435 ? 10 : 8
                    onClicked: root.openConsentRequested()
                }

                IconButton {
                    visible: bezz.chatEntries.length > 1
                    iconName: "trash"
                    iconSize: 13
                    buttonSize: 28
                    circular: true
                    tooltip: qsTr("Clear conversation")
                    onClicked: bezz.clearChat()
                }

                IconButton {
                    objectName: "bezzCloseBtn"
                    iconName: "close"
                    iconSize: 15
                    buttonSize: 28
                    circular: true
                    tooltip: qsTr("Close Bezz (J)")
                    onClicked: root.closeRequested()
                }
            }

            // Authority Mode Selector (Observe / Co-Drive / Autopilot) + Take the Wheel
            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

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
                                { key: "observe", label: qsTr("Observe") },
                                { key: "codrive", label: qsTr("Co-Drive") },
                                { key: "autopilot", label: qsTr("Autopilot") }
                            ]

                            Rectangle {
                                required property var modelData
                                readonly property bool active: bezz.drivingMode === modelData.key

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
                                    onClicked: bezz.drivingMode = modelData.key
                                }
                            }
                        }
                    }
                }

                ActionButton {
                    visible: bezz.wheelHeld
                    variant: "primary"
                    text: qsTr("Resume")
                    implicitHeight: 32
                    leftPadding: 10
                    rightPadding: 10
                    onClicked: bezz.resumeAgent()
                }
            }

            // Take-the-wheel status banner
            Rectangle {
                visible: bezz.wheelHeld
                Layout.fillWidth: true
                implicitHeight: 30
                radius: theme.controlRadius > 0 ? theme.controlRadius : 6
                color: Qt.rgba(theme.warningColor.r, theme.warningColor.g, theme.warningColor.b, 0.16)
                border.width: 1
                border.color: Qt.rgba(theme.warningColor.r, theme.warningColor.g, theme.warningColor.b, 0.45)

                Text {
                    anchors.centerIn: parent
                    text: qsTr("Operator holds the wheel — Bezz is observing")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontCaption
                    font.weight: Font.Medium
                    color: theme.warningColor
                    elide: Text.ElideRight
                    width: parent.width - 16
                    horizontalAlignment: Text.AlignHCenter
                }
            }

            // Quick starter prompt chips + Surprise Me crate-digger
            Flickable {
                Layout.fillWidth: true
                implicitHeight: 28
                contentWidth: chipsRow.implicitWidth
                contentHeight: 28
                clip: true

                Row {
                    id: chipsRow
                    spacing: 6

                    // Featured Surprise Me crate-digger chip
                    Rectangle {
                        height: 26
                        width: surpriseRow.implicitWidth + 18
                        radius: theme.radius > 0 ? Math.min(theme.radius, 13) : 6
                        color: surpriseArea.containsMouse ? theme.accent : theme.accentSoft
                        border.width: 1
                        border.color: theme.accent
                        opacity: bezz.busy ? 0.55 : 1.0

                        Row {
                            id: surpriseRow
                            anchors.centerIn: parent
                            spacing: 5

                            Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: "sparkles"
                                size: 11
                                color: surpriseArea.containsMouse ? theme.accentForeground : theme.accent
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Surprise Me")
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                font.weight: Font.DemiBold
                                color: surpriseArea.containsMouse ? theme.accentForeground : theme.accent
                            }
                        }

                        MouseArea {
                            id: surpriseArea
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !bezz.busy
                            cursorShape: Qt.PointingHandCursor
                            onClicked: bezz.surpriseMe()
                        }
                    }

                    Repeater {
                        model: [
                            { label: qsTr("What's on AIMVC?"), prompt: "What's live right now on AIMVC?" },
                            { label: qsTr("Archive NASA 4K"), prompt: "Build a NASA 4K spacewalks and Earth views VoD archive" },
                            { label: qsTr("CCC Tech Archive"), prompt: "Build a Linux and Wayland talks archive from CCC" },
                            { label: qsTr("PeerTube Synthwave"), prompt: "Build a synthwave live visuals archive on PeerTube and YouTube" },
                            { label: qsTr("Classic Sci-Fi Vault"), prompt: "Find classic sci-fi movies on Internet Archive" }
                        ]

                        Rectangle {
                            required property var modelData
                            height: 26
                            width: chipLbl.implicitWidth + 18
                            radius: theme.radius > 0 ? Math.min(theme.radius, 13) : 6
                            color: chipArea.containsMouse ? theme.surfaceRaised : theme.surface2
                            border.width: 1
                            border.color: theme.hairline
                            opacity: bezz.busy ? 0.55 : 1.0

                            Text {
                                id: chipLbl
                                anchors.centerIn: parent
                                text: modelData.label
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                color: theme.secondaryText
                            }

                            MouseArea {
                                id: chipArea
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !bezz.busy
                                cursorShape: Qt.PointingHandCursor
                                onClicked: bezz.sendMessage(modelData.prompt)
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: theme.hairline
            }

            // Conversation & Declarative Smart Channel Cards feed
            ListView {
                id: feedList
                objectName: "bezzFeed"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Tokens.spaceMd
                model: bezz.chatEntries
                onCountChanged: Qt.callLater(positionViewAtEnd)

                delegate: ColumnLayout {
                    id: msgDelegate
                    required property var modelData
                    readonly property bool isUser: modelData.sender === "operator"
                    readonly property bool isSystem: modelData.sender === "system"
                    readonly property var card: modelData.card || ({})
                    readonly property bool hasCard: card && card.kind !== undefined && card.kind.length > 0
                    readonly property var cardItems: card.items || []
                    readonly property int extraCount: Math.max(0, cardItems.length - 5)

                    width: feedList.width
                    spacing: 8

                    // Message bubble with rich StyledText formatting
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: msgCol.implicitHeight + 20
                        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                        color: msgDelegate.isUser ? theme.accentSoft
                             : (msgDelegate.isSystem ? theme.surface1 : theme.surface2)
                        border.width: 1
                        border.color: msgDelegate.isUser ? theme.accentGlow : theme.hairline

                        // Subtle accent bar on Bezz replies
                        Rectangle {
                            visible: !msgDelegate.isUser && !msgDelegate.isSystem
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.margins: 6
                            width: 2.5
                            radius: 1.5
                            color: theme.accent
                            opacity: 0.7
                        }

                        ColumnLayout {
                            id: msgCol
                            anchors.fill: parent
                            anchors.margins: 10
                            anchors.leftMargin: (!msgDelegate.isUser && !msgDelegate.isSystem) ? 14 : 10
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: msgDelegate.isUser ? qsTr("You")
                                        : (msgDelegate.isSystem ? qsTr("System") : "Bezz")
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                    color: msgDelegate.isUser ? theme.accent
                                         : (msgDelegate.isSystem ? theme.warningColor : theme.accent)
                                }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: msgDelegate.modelData.at || ""
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 10
                                    color: theme.mutedText
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: msgDelegate.modelData.richText || msgDelegate.modelData.text || ""
                                textFormat: Text.StyledText
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontBodySmall
                                lineHeight: 1.28
                                color: theme.foreground
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    // Declarative Native Playlist Card (Play, Save, Edit in Studio, Share)
                    Rectangle {
                        visible: msgDelegate.hasCard
                        Layout.fillWidth: true
                        implicitHeight: cardCol.implicitHeight + 24
                        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                        color: theme.surface1
                        border.width: 1
                        border.color: msgDelegate.card.savedChannelId ? theme.accent : theme.accentGlow

                        ColumnLayout {
                            id: cardCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Icon {
                                    name: msgDelegate.card.savedChannelId ? "check" : "layers"
                                    size: 14
                                    color: msgDelegate.card.savedChannelId ? theme.successColor : theme.accent
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        text: msgDelegate.card.title || ""
                                        font.family: Tokens.sansFamily
                                        font.pixelSize: Tokens.fontBody
                                        font.weight: Font.DemiBold
                                        color: theme.foreground
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        visible: (msgDelegate.card.sourceNote || "").length > 0
                                                 || (msgDelegate.card.totalDurationLabel || "").length > 0
                                                 || Boolean(msgDelegate.card.savedChannelId)
                                        Layout.fillWidth: true
                                        text: {
                                            var parts = []
                                            if (msgDelegate.card.savedChannelId)
                                                parts.push(qsTr("Saved in Archive"))
                                            if ((msgDelegate.card.totalDurationLabel || "").length > 0)
                                                parts.push(msgDelegate.card.totalDurationLabel)
                                            if ((msgDelegate.card.sourceNote || "").length > 0)
                                                parts.push(msgDelegate.card.sourceNote)
                                            return parts.join(" · ")
                                        }
                                        font.family: Tokens.monoFamily
                                        font.pixelSize: 10
                                        color: msgDelegate.card.savedChannelId ? theme.accent : theme.mutedText
                                        elide: Text.ElideRight
                                    }
                                }

                                PillBadge {
                                    visible: msgDelegate.cardItems.length > 0
                                    text: qsTr("%Ln tracks", "", msgDelegate.cardItems.length)
                                    variant: msgDelegate.card.savedChannelId ? "accent" : "mono"
                                }
                            }

                            // Up to 5 playable track rows inside card
                            Repeater {
                                model: msgDelegate.cardItems.slice(0, 5)

                                Rectangle {
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: true
                                    implicitHeight: 44
                                    radius: 6
                                    color: itemMouse.containsMouse ? theme.surfaceRaised : theme.surface2
                                    border.width: 1
                                    border.color: itemMouse.containsMouse ? theme.accentGlow : theme.hairline

                                    MouseArea {
                                        id: itemMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: bezz.playCardItem(modelData)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 7

                                        Text {
                                            Layout.preferredWidth: 16
                                            text: String(index + 1).padStart(2, "0")
                                            font.family: Tokens.monoFamily
                                            font.pixelSize: 10
                                            color: itemMouse.containsMouse ? theme.accent : theme.mutedText
                                        }

                                        Icon {
                                            name: "play"
                                            size: 11
                                            color: itemMouse.containsMouse ? theme.accent : theme.secondaryText
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1

                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData.title || ""
                                                font.family: Tokens.sansFamily
                                                font.pixelSize: Tokens.fontBodySmall
                                                font.weight: Font.Medium
                                                color: theme.foreground
                                                elide: Text.ElideRight
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                text: (modelData.creator || "")
                                                      + (modelData.durationLabel ? (" · " + modelData.durationLabel) : "")
                                                font.family: Tokens.sansFamily
                                                font.pixelSize: 10
                                                color: theme.mutedText
                                                elide: Text.ElideRight
                                            }
                                        }

                                        PillBadge {
                                            text: String(modelData.connector || "").toUpperCase()
                                            variant: modelData.live ? "live" : "mono"
                                            pulsing: false
                                        }
                                    }
                                }
                            }

                            // "+N more tracks" link into Playlist Studio
                            Rectangle {
                                visible: msgDelegate.extraCount > 0 && msgDelegate.card.kind === "smart_channel"
                                Layout.fillWidth: true
                                implicitHeight: 26
                                radius: 6
                                color: moreArea.containsMouse ? theme.surfaceRaised : "transparent"

                                Text {
                                    anchors.centerIn: parent
                                    text: qsTr("+ %1 more tracks — open in Playlist Studio").arg(msgDelegate.extraCount)
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 10
                                    font.weight: Font.Medium
                                    color: theme.accent
                                }

                                MouseArea {
                                    id: moreArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        if (msgDelegate.card.savedChannelId) {
                                            root.editPlaylistRequested(msgDelegate.card.savedChannelId)
                                        } else {
                                            const id = bezz.saveSmartChannelFromCard(
                                                msgDelegate.modelData.seq, msgDelegate.card.title,
                                                msgDelegate.card.query || "", msgDelegate.cardItems, false)
                                            if (id.length > 0)
                                                root.editPlaylistRequested(id)
                                        }
                                    }
                                }
                            }

                            // Responsive Save / Watch / Edit in Studio / Share action bar
                            Flow {
                                visible: msgDelegate.card.kind === "smart_channel" && msgDelegate.cardItems.length > 0
                                Layout.fillWidth: true
                                Layout.topMargin: 2
                                spacing: 6

                                ActionButton {
                                    variant: "primary"
                                    iconName: "play"
                                    iconSize: 12
                                    implicitHeight: 30
                                    leftPadding: 10
                                    rightPadding: 10
                                    text: msgDelegate.card.savedChannelId ? qsTr("Watch") : qsTr("Save & Watch")
                                    onClicked: {
                                        if (msgDelegate.card.savedChannelId)
                                            bezz.tuneChannelId(msgDelegate.card.savedChannelId)
                                        else
                                            bezz.saveSmartChannelFromCard(
                                                msgDelegate.modelData.seq, msgDelegate.card.title,
                                                msgDelegate.card.query || "", msgDelegate.cardItems, true)
                                    }
                                }

                                ActionButton {
                                    variant: "subtle"
                                    iconName: "edit-3"
                                    iconSize: 12
                                    implicitHeight: 30
                                    leftPadding: 10
                                    rightPadding: 10
                                    text: msgDelegate.card.savedChannelId ? qsTr("Edit") : qsTr("Save & Edit")
                                    onClicked: {
                                        if (msgDelegate.card.savedChannelId) {
                                            root.editPlaylistRequested(msgDelegate.card.savedChannelId)
                                        } else {
                                            const id = bezz.saveSmartChannelFromCard(
                                                msgDelegate.modelData.seq, msgDelegate.card.title,
                                                msgDelegate.card.query || "", msgDelegate.cardItems, false)
                                            if (id.length > 0)
                                                root.editPlaylistRequested(id)
                                        }
                                    }
                                }

                                ActionButton {
                                    visible: !msgDelegate.card.savedChannelId
                                    variant: "ghost"
                                    iconName: "plus"
                                    iconSize: 12
                                    implicitHeight: 30
                                    leftPadding: 9
                                    rightPadding: 9
                                    text: qsTr("Save")
                                    onClicked: bezz.saveSmartChannelFromCard(
                                        msgDelegate.modelData.seq, msgDelegate.card.title,
                                        msgDelegate.card.query || "", msgDelegate.cardItems, false)
                                }

                                ActionButton {
                                    visible: Boolean(msgDelegate.card.savedChannelId)
                                    variant: "ghost"
                                    iconName: "share-2"
                                    iconSize: 12
                                    implicitHeight: 30
                                    leftPadding: 9
                                    rightPadding: 9
                                    text: qsTr("Share")
                                    onClicked: root.sharePlaylistRequested(msgDelegate.card.savedChannelId)
                                }
                            }
                        }
                    }
                }
            }

            // Streaming / active tool indicator
            Rectangle {
                visible: bezz.busy || bezz.streamingText.length > 0
                Layout.fillWidth: true
                implicitHeight: streamRow.implicitHeight + 14
                radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                color: theme.surface2
                border.width: 1
                border.color: theme.accentGlow

                RowLayout {
                    id: streamRow
                    anchors.fill: parent
                    anchors.margins: 7
                    spacing: Tokens.spaceSm

                    Icon {
                        name: "sparkles"
                        size: 14
                        color: theme.accent
                        RotationAnimator on rotation {
                            from: 0
                            to: 360
                            duration: 2400
                            loops: Animation.Infinite
                            running: bezz.busy
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: bezz.streamingText.length > 0 ? bezz.streamingRichText : bezz.activeToolLabel
                        textFormat: bezz.streamingText.length > 0 ? Text.StyledText : Text.PlainText
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBodySmall
                        color: theme.secondaryText
                        wrapMode: Text.Wrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                    }
                }
            }

            // Prompt input bar + Dictation badge
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    SearchField {
                        id: promptField
                        Layout.fillWidth: true
                        iconName: "sparkles"
                        placeholderText: qsTr("Drop a vibe, artist, or archive topic...")
                        showClear: false
                        onAccepted: {
                            if (text.trim().length > 0 && !bezz.busy) {
                                const msg = text
                                text = ""
                                bezz.sendMessage(msg)
                            }
                        }
                    }

                    IconButton {
                        objectName: "bezzSendBtn"
                        iconName: "send"
                        iconSize: 15
                        buttonSize: 38
                        prominent: true
                        enabled: promptField.text.trim().length > 0 && !bezz.busy
                        tooltip: qsTr("Send to Bezz")
                        onClicked: {
                            const msg = promptField.text
                            promptField.text = ""
                            bezz.sendMessage(msg)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Icon {
                        visible: (bezz.hostInfo.dictationBackend || "").length > 0
                        name: "mic"
                        size: 11
                        color: theme.mutedText
                    }

                    Text {
                        visible: (bezz.hostInfo.dictationBackend || "").length > 0
                        Layout.fillWidth: true
                        text: qsTr("Voice ready: %1").arg(bezz.hostInfo.dictationBackend || "")
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        color: theme.mutedText
                        elide: Text.ElideRight
                    }

                    Item {
                        visible: (bezz.hostInfo.dictationBackend || "").length === 0
                        Layout.fillWidth: true
                    }

                    Text {
                        readonly property int activeSources: (bezz.youtubeEnabled ? 1 : 0)
                                                             + (bezz.peertubeEnabled ? 1 : 0)
                                                             + (bezz.archiveEnabled ? 1 : 0)
                                                             + (bezz.nasaEnabled ? 1 : 0)
                                                             + (bezz.cccEnabled ? 1 : 0)
                                                             + (bezz.iptvOrgEnabled ? 1 : 0)
                                                             + (bezz.localMediaEnabled ? 1 : 0)
                        text: qsTr("%1/7 sources").arg(activeSources)
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        color: theme.mutedText
                    }
                }
            }
        }
    }
}
