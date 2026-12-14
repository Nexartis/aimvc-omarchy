import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Bezz — Clean, contextual AI VJ & crate-digging rail.
// Configuration (harness, model, driving mode, OS grant, connectors) lives in Settings.
Item {
    id: root

    property Item backdropSource: null
    property bool open: false
    property bool embedded: false
    property bool rightToLeft: false
    property bool tiled: false
    property bool tiledBottom: false
    property real tiledWidth: 388
    property real tiledHeight: 300

    signal closeRequested()
    signal openConsentRequested()
    signal editPlaylistRequested(string channelId)
    signal sharePlaylistRequested(string channelId)

    readonly property bool inputFocused: root.open && promptField.activeFocusField
    readonly property int edgeMargin: root.tiled ? 0 : ((parent && parent.width < 520) ? 10 : 14)

    onOpenChanged: {
        if (!open)
            promptField.clearFocus()
    }

    function focusPrompt() {
        promptField.focusInput()
    }

    width: root.embedded
           ? (parent ? parent.width : 360)
           : (root.tiled
              ? (root.tiledBottom ? (parent ? parent.width : 460) : root.tiledWidth)
              : Math.min(Tokens.px(396), parent ? Math.max(280, parent.width - edgeMargin * 2) : 396))
    height: root.embedded
            ? (parent ? parent.height : 600)
            : (root.tiled
               ? (root.tiledBottom ? root.tiledHeight : (parent ? parent.height : 700))
               : (parent ? Math.max(200, parent.height - edgeMargin * 2) : 672))
    x: {
        if (root.embedded || !parent)
            return 0
        if (root.tiled && root.tiledBottom)
            return 0
        if (root.rightToLeft)
            return root.open ? edgeMargin : (-width - 20)
        return root.open ? (parent.width - width - edgeMargin) : (parent.width + 20)
    }
    y: {
        if (root.embedded || !parent)
            return 0
        if (root.tiled && root.tiledBottom)
            return root.open ? (parent.height - height) : (parent.height + 20)
        return edgeMargin
    }
    opacity: root.embedded ? 1.0 : (root.open ? 1.0 : 0.0)
    visible: root.embedded ? root.open : (opacity > 0.01)

    Behavior on x {
        enabled: !root.embedded
        NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint }
    }
    Behavior on y {
        enabled: !root.embedded
        NumberAnimation { duration: Tokens.durationNormal; easing.type: Easing.OutQuint }
    }
    Behavior on opacity {
        enabled: !root.embedded
        NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic }
    }

    GlassPanel {
        anchors.fill: parent
        clip: true
        elevated: !root.embedded
        liquidRim: !root.embedded
        backdropSource: root.embedded ? null : root.backdropSource
        fillColor: root.embedded ? "transparent" : theme.glassFillStrong
        borderColor: (root.tiled || root.embedded) ? "transparent" : theme.glassBorder
        cornerRadius: (root.tiled || root.embedded) ? 0 : (theme.cardRadius > 0 ? theme.cardRadius : 14)

        // Absorb stray clicks on rail whitespace so they never fall through to CinemaStage.
        MouseArea {
            anchors.fill: parent
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: (root.width < 340 || root.height < 280) ? Tokens.spaceSm : Tokens.spaceLg
            spacing: root.height < 280 ? Tokens.spaceSm : Tokens.spaceMd
            LayoutMirroring.enabled: root.rightToLeft
            LayoutMirroring.childrenInherit: true

            // Clean Minimal Header: Animated EQ Avatar + "Bezz" + Contextual Utility Icons
            RowLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: parent.width
                spacing: 8

                // Animated VJ EQ Avatar badge
                Rectangle {
                    id: eqAvatar
                    implicitWidth: 26
                    implicitHeight: 26
                    radius: 8
                    color: bezz.wheelHeld
                         ? Qt.rgba(theme.warningColor.r, theme.warningColor.g, theme.warningColor.b, 0.22)
                         : (bezz.busy ? theme.accent : theme.accentSoft)
                    border.width: 1
                    border.color: bezz.wheelHeld ? theme.warningColor : theme.accent

                    Behavior on color { ColorAnimation { duration: Tokens.durationFast } }

                    AnimatedEq {
                        anchors.centerIn: parent
                        running: root.open && bezz.busy
                        muted: bezz.wheelHeld
                        barWidth: 2.5
                        barColor: bezz.wheelHeld
                                  ? theme.warningColor
                                  : (bezz.busy ? theme.accentForeground : theme.accent)
                    }
                }

                Text {
                    Layout.minimumWidth: 0
                    text: "Bezz"
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontTitle
                    font.weight: Font.Bold
                    color: theme.foreground
                    elide: Text.ElideRight
                }

                Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

                IconButton {
                    objectName: "bezzOsGrantBtn"
                    visible: true
                    active: bezz.privacyShieldActive
                    iconName: "shield"
                    iconSize: 13
                    buttonSize: 28
                    circular: true
                    tooltip: qsTr("Bezz OS Agent permissions")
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

            // Contextual Take-the-wheel banner (zero space unless operator took the wheel)
            Rectangle {
                visible: bezz.wheelHeld
                Layout.fillWidth: true
                implicitHeight: 34
                radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                color: Qt.rgba(theme.warningColor.r, theme.warningColor.g, theme.warningColor.b, 0.14)
                border.width: 1
                border.color: Qt.rgba(theme.warningColor.r, theme.warningColor.g, theme.warningColor.b, 0.42)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 6
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("You have the wheel — Bezz paused")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        font.weight: Font.Medium
                        color: theme.warningColor
                        elide: Text.ElideRight
                    }

                    ActionButton {
                        variant: "primary"
                        text: qsTr("Resume")
                        implicitHeight: 24
                        leftPadding: 10
                        rightPadding: 10
                        onClicked: bezz.resumeAgent()
                    }
                }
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

                    // Clean conversational message bubble (zero noisy sender/clock metadata clutter)
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: msgText.implicitHeight + 20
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

                        Text {
                            id: msgText
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 10
                            anchors.leftMargin: (!msgDelegate.isUser && !msgDelegate.isSystem) ? 14 : 10
                            text: msgDelegate.modelData.richText || msgDelegate.modelData.text || ""
                            textFormat: Text.StyledText
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBodySmall
                            lineHeight: 1.32
                            color: msgDelegate.isSystem ? theme.secondaryText : theme.foreground
                            wrapMode: Text.Wrap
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
                                        textFormat: Text.PlainText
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
                                        textFormat: Text.PlainText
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
                                                textFormat: Text.PlainText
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
                                                textFormat: Text.PlainText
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
                            running: root.visible && bezz.busy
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

            // Clean Prompt Input Bar
            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                SearchField {
                    id: promptField
                    Layout.fillWidth: true
                    Layout.minimumWidth: 40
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
        }
    }
}
