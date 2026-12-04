import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Bezz — Right-side frosted-glass Omarchy Agent OS Co-Drive Rail.
// Mirrors dj-squircle-studio's AgentCoDriveRail with Observe/Co-Drive/Autopilot,
// instant Take the Wheel, OS Grant badge, Superwhisper dictation indicator,
// streaming replies, and clickable Declarative Smart Channel Cards.
Item {
    id: root

    property Item backdropSource: null
    property bool open: false
    property bool rightToLeft: false

    signal closeRequested()
    signal openConsentRequested()

    readonly property bool inputFocused: root.open && promptField.activeFocusField

    onOpenChanged: {
        if (!open)
            promptField.clearFocus()
    }

    function focusPrompt() {
        promptField.focusInput()
    }

    width: Math.min(388, parent ? parent.width - 28 : 388)
    anchors.top: parent.top
    anchors.bottom: parent.bottom
    anchors.margins: 14
    x: {
        if (!parent)
            return 14
        if (root.rightToLeft)
            return root.open ? 14 : (-width - 20)
        return root.open ? (parent.width - width - 14) : (parent.width + 20)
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
        backdropSource: root.backdropSource
        fillColor: theme.glassFillStrong
        borderColor: theme.glassBorder
        cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 14

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Tokens.spaceLg
            spacing: Tokens.spaceMd
            LayoutMirroring.enabled: root.rightToLeft
            LayoutMirroring.childrenInherit: true

            // Top Header Bar
            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                Rectangle {
                    implicitWidth: 8
                    implicitHeight: 8
                    radius: 4
                    color: bezz.wheelHeld ? theme.warningColor
                         : (bezz.osAgentActive ? theme.successColor : theme.accent)
                }

                Icon {
                    name: "bot"
                    size: 17
                    color: theme.accent
                }

                Text {
                    text: "Bezz"
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontTitle
                    font.weight: Font.Bold
                    color: theme.foreground
                }

                PillBadge {
                    text: bezz.effectiveHarnessBadge
                    variant: bezz.osAgentActive ? "accent" : "mono"
                }

                PillBadge {
                    visible: bezz.mcpRunning && root.width >= 350
                    text: "MCP"
                    variant: "mono"
                }

                Item { Layout.fillWidth: true }

                ActionButton {
                    objectName: "bezzOsGrantBtn"
                    variant: bezz.consentGranted ? "ghost" : "subtle"
                    iconName: "shield"
                    iconSize: 13
                    text: qsTr("OS Grant")
                    implicitHeight: 28
                    leftPadding: 10
                    rightPadding: 10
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
                }
            }

            // Quick starter prompt chips
            Flickable {
                Layout.fillWidth: true
                implicitHeight: 28
                contentWidth: chipsRow.implicitWidth
                contentHeight: 28
                clip: true

                Row {
                    id: chipsRow
                    spacing: 6

                    Repeater {
                        model: [
                            { label: qsTr("What's on AIMVC?"), prompt: "What's live right now?" },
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
                    required property var modelData
                    readonly property bool isUser: modelData.sender === "operator"
                    readonly property var card: modelData.card || ({})
                    readonly property bool hasCard: card && card.kind !== undefined && card.kind.length > 0

                    width: feedList.width
                    spacing: 6

                    // Message bubble
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: msgCol.implicitHeight + 20
                        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                        color: isUser ? theme.accentSoft : theme.surface2
                        border.width: 1
                        border.color: isUser ? theme.accentGlow : theme.hairline

                        ColumnLayout {
                            id: msgCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: isUser ? qsTr("You") : (modelData.sender === "system" ? qsTr("System") : "Bezz")
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                    color: isUser ? theme.accent : theme.mutedText
                                }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: modelData.at || ""
                                    font.family: Tokens.monoFamily
                                    font.pixelSize: 10
                                    color: theme.mutedText
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: modelData.text || ""
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontBodySmall
                                color: theme.foreground
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    // Declarative Native Card (Playable Smart Channel / Picks)
                    Rectangle {
                        visible: hasCard
                        Layout.fillWidth: true
                        implicitHeight: cardCol.implicitHeight + 24
                        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                        color: theme.surface1
                        border.width: 1
                        border.color: theme.accentGlow

                        ColumnLayout {
                            id: cardCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Icon {
                                    name: "layers"
                                    size: 14
                                    color: theme.accent
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: card.title || ""
                                    font.family: Tokens.sansFamily
                                    font.pixelSize: Tokens.fontBody
                                    font.weight: Font.DemiBold
                                    color: theme.foreground
                                    elide: Text.ElideRight
                                }

                                PillBadge {
                                    visible: (card.items || []).length > 0
                                    text: String((card.items || []).length)
                                    variant: "mono"
                                }
                            }

                            // Up to 5 playable track rows inside card
                            Repeater {
                                model: (card.items || []).slice(0, 5)

                                Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 44
                                    radius: 6
                                    color: itemMouse.containsMouse ? theme.surfaceRaised : theme.surface2
                                    border.width: 1
                                    border.color: theme.hairline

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
                                        spacing: 8

                                        Icon {
                                            name: "play"
                                            size: 12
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

                            // Save as Smart Channel action bar
                            RowLayout {
                                visible: card.kind === "smart_channel" && (card.items || []).length > 0
                                Layout.fillWidth: true
                                Layout.topMargin: 2
                                spacing: 6

                                ActionButton {
                                    Layout.fillWidth: true
                                    variant: "primary"
                                    iconName: "play"
                                    iconSize: 13
                                    implicitHeight: 32
                                    text: card.savedChannelId ? qsTr("Tune In") : qsTr("Save & Watch Channel")
                                    onClicked: {
                                        if (card.savedChannelId)
                                            bezz.tuneChannelId(card.savedChannelId)
                                        else
                                            bezz.saveSmartChannelFromCard(modelData.seq, card.title, card.query || "", card.items, true)
                                    }
                                }

                                ActionButton {
                                    visible: !card.savedChannelId
                                    variant: "subtle"
                                    iconName: "plus"
                                    iconSize: 13
                                    implicitHeight: 32
                                    text: qsTr("Save")
                                    onClicked: bezz.saveSmartChannelFromCard(modelData.seq, card.title, card.query || "", card.items, false)
                                }
                            }
                        }
                    }
                }
            }

            // Streaming / active tool indicator
            RowLayout {
                visible: bezz.busy || bezz.streamingText.length > 0
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                Icon {
                    name: "refresh"
                    size: 14
                    color: theme.accent
                    RotationAnimator on rotation {
                        from: 0
                        to: 360
                        duration: 1000
                        loops: Animation.Infinite
                        running: bezz.busy
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: bezz.streamingText.length > 0 ? bezz.streamingText : bezz.activeToolLabel
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    color: theme.secondaryText
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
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
                        placeholderText: qsTr("Ask Bezz to find or build a channel...")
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
                        text: qsTr("Voice ready: %1").arg(bezz.hostInfo.dictationBackend || "")
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        color: theme.mutedText
                    }

                    Item { Layout.fillWidth: true }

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
