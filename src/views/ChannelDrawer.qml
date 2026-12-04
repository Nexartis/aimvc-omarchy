import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Floating frosted-glass slide-over channel guide with instant search,
// category filter chips, favorite stars, and rich channel cards.
Item {
    id: root

    property Item backdropSource: null
    property bool open: false
    property bool rightToLeft: false

    signal closeRequested()
    signal openAddPlaylistRequested()
    signal openSettingsRequested()
    signal channelSelected(int sourceIndex)

    function focusSearch() {
        searchField.focusInput()
    }

    readonly property bool searchFocused: root.open && searchField.activeFocusField

    onOpenChanged: {
        if (!open)
            searchField.clearFocus()
    }

    width: Math.min(344, parent ? parent.width - 28 : 344)
    anchors.top: parent.top
    anchors.bottom: parent.bottom
    anchors.margins: 14
    x: {
        if (!parent)
            return 14
        if (root.rightToLeft)
            return root.open ? (parent.width - width - 14) : (parent.width + 20)
        return root.open ? 14 : (-width - 20)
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

            // Drawer Header
            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                Icon {
                    name: "tv"
                    size: 18
                    color: theme.accent
                }

                Text {
                    text: qsTr("Channel Guide")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontTitle
                    font.weight: Font.Bold
                    color: theme.foreground
                    Layout.fillWidth: true
                }

                IconButton {
                    iconName: "plus"
                    iconSize: 15
                    buttonSize: 30
                    circular: true
                    tooltip: qsTr("Add M3U playlist (A)")
                    onClicked: root.openAddPlaylistRequested()
                }

                IconButton {
                    iconName: "settings"
                    iconSize: 15
                    buttonSize: 30
                    circular: true
                    tooltip: qsTr("Channel settings (S)")
                    onClicked: root.openSettingsRequested()
                }

                IconButton {
                    iconName: "close"
                    iconSize: 15
                    buttonSize: 30
                    circular: true
                    tooltip: qsTr("Close guide (G)")
                    onClicked: root.closeRequested()
                }
            }

            // Live search input
            SearchField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: qsTr("Filter channels...")
                shortcutHint: "/"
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
                            { key: "favorites", label: qsTr("Favorites") },
                            { key: "open", label: qsTr("Open") },
                            { key: "m3u", label: qsTr("Custom") }
                        ]

                        Rectangle {
                            required property var modelData
                            readonly property bool selected: backend.filteredChannels.categoryFilter === modelData.key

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

            // Channel count subheader
            Text {
                Layout.fillWidth: true
                text: qsTr("%Ln channels", "", backend.filteredChannels.count)
                font.family: Tokens.monoFamily
                font.pixelSize: Tokens.fontCaption
                color: theme.mutedText
            }

            // Filtered channel list
            ListView {
                id: channelList
                objectName: "channelList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: backend.filteredChannels

                delegate: Rectangle {
                    id: rowCard
                    required property string channelId
                    required property string title
                    required property string subtitle
                    required property string category
                    required property string badge
                    required property bool live
                    required property bool favorite
                    required property int sourceIndex

                    readonly property bool isCurrent: backend.currentIndex === sourceIndex

                    width: channelList.width
                    height: 68
                    radius: theme.controlRadius > 0 ? theme.controlRadius : 10
                    color: isCurrent ? theme.accentSoft
                         : (cardHover.containsMouse ? theme.surfaceRaised : theme.surface2)
                    border.width: 1
                    border.color: isCurrent ? theme.accent : (cardHover.containsMouse ? theme.hairlineStrong : theme.hairline)

                    Behavior on color { ColorAnimation { duration: Tokens.durationMicro } }
                    Behavior on border.color { ColorAnimation { duration: Tokens.durationMicro } }

                    // Active left accent bar
                    Rectangle {
                        visible: rowCard.isCurrent
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.margins: 8
                        width: 3
                        radius: 2
                        color: theme.accent
                    }

                    MouseArea {
                        id: cardHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.channelSelected(rowCard.sourceIndex)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: rowCard.isCurrent ? 16 : 12
                        anchors.rightMargin: 10
                        spacing: Tokens.spaceSm

                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                            color: rowCard.isCurrent ? theme.accent : theme.surface1

                            Icon {
                                anchors.centerIn: parent
                                name: rowCard.live ? "radio" : "film"
                                size: 16
                                color: rowCard.isCurrent ? theme.accentForeground : theme.secondaryText
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                text: rowCard.title
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontBody
                                font.weight: rowCard.isCurrent ? Font.Bold : Font.Medium
                                color: theme.foreground
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                text: rowCard.subtitle.length > 0 ? rowCard.subtitle : rowCard.category
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                color: theme.mutedText
                                elide: Text.ElideRight
                            }
                        }

                        PillBadge {
                            text: rowCard.badge
                            variant: rowCard.live ? "live" : "subtle"
                            pulsing: rowCard.live && rowCard.isCurrent
                        }

                        IconButton {
                            iconName: rowCard.favorite ? "star-filled" : "star"
                            iconSize: 14
                            buttonSize: 28
                            circular: true
                            active: rowCard.favorite
                            opacity: rowCard.favorite || cardHover.containsMouse ? 1.0 : 0.35
                            tooltip: qsTr("Toggle favorite")
                            onClicked: backend.toggleFavorite(rowCard.channelId)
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
                            backend.filteredChannels.searchQuery = ""
                            backend.filteredChannels.categoryFilter = "all"
                        }
                    }
                }
            }
        }
    }
}
