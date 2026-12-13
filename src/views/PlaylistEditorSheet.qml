import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import OmarchyUI

// Playlist Studio: effortless creation, metadata authoring, drag or 1-click
// track reordering, quick URL additions, link health checks, and Bezz expansion.
ModalSheet {
    id: root
    objectName: "playlistEditorSheet"

    signal shareRequested(string channelId)

    title: qsTr("Playlist Studio")
    subtitle: backend.editorModel.count > 0
              ? qsTr("%Ln tracks · %1 · Drag or use ↑↓ to reorder", "", backend.editorModel.count)
                    .arg(backend.editorModel.totalDurationLabel)
              : qsTr("Add metadata, drop URLs, reorder tracks, or expand with Bezz")
    iconName: "layers"
    sheetWidth: 720

    property int selectedRow: -1
    property int draggingRow: -1
    property string draggingTitle: ""
    property bool showDetails: false
    readonly property bool editingMetaText: titleInput.activeFocusField
                                            || folderInput.activeFocusField
                                            || genreInput.activeFocusField
                                            || moodInput.activeFocusField
                                            || tagsInput.activeFocusField
                                            || descInput.activeFocusField
                                            || noteInput.activeFocusField
                                            || addUrlInput.activeFocusField

    Shortcut {
        sequence: "Up"
        enabled: root.opened && !root.editingMetaText && backend.editorModel.count > 0
        onActivated: root.selectedRow = Math.max(0, root.selectedRow - 1)
    }
    Shortcut {
        sequence: "Down"
        enabled: root.opened && !root.editingMetaText && backend.editorModel.count > 0
        onActivated: root.selectedRow = Math.min(backend.editorModel.count - 1, root.selectedRow + 1)
    }
    Shortcut {
        sequence: "Alt+Up"
        enabled: root.opened && !root.editingMetaText && root.selectedRow > 0
        onActivated: {
            const target = root.selectedRow - 1
            backend.editorMoveItem(root.selectedRow, target)
            root.selectedRow = target
        }
    }
    Shortcut {
        sequence: "Alt+Down"
        enabled: root.opened && !root.editingMetaText && root.selectedRow >= 0 && root.selectedRow < backend.editorModel.count - 1
        onActivated: {
            const target = root.selectedRow + 1
            backend.editorMoveItem(root.selectedRow, target)
            root.selectedRow = target
        }
    }
    Shortcut {
        sequence: "Delete"
        enabled: root.opened && !root.editingMetaText && root.selectedRow >= 0 && root.selectedRow < backend.editorModel.count
        onActivated: {
            backend.editorRemoveItem(root.selectedRow)
            root.selectedRow = Math.min(root.selectedRow, backend.editorModel.count - 1)
        }
    }

    onOpened: {
        titleInput.text = backend.editorTitle
        folderInput.text = backend.editorFolder
        genreInput.text = backend.editorGenre
        moodInput.text = backend.editorMood
        tagsInput.text = backend.editorTagsCsv
        descInput.text = backend.editorDescription
        noteInput.text = backend.editorCuratorNote
        addUrlInput.text = ""
        showDetails = (backend.editorModel.count === 0)
        selectedRow = backend.editorModel.count > 0 ? 0 : -1
        draggingRow = -1
    }

    onClosed: {
        root.commitMeta()
        titleInput.clearFocus()
        folderInput.clearFocus()
        genreInput.clearFocus()
        moodInput.clearFocus()
        tagsInput.clearFocus()
        descInput.clearFocus()
        noteInput.clearFocus()
        addUrlInput.clearFocus()
        draggingRow = -1
        backend.closePlaylistEditor()
    }

    Connections {
        target: backend
        function onEditorChanged() {
            if (!root.opened || root.editingMetaText)
                return
            titleInput.text = backend.editorTitle
            folderInput.text = backend.editorFolder
            genreInput.text = backend.editorGenre
            moodInput.text = backend.editorMood
            tagsInput.text = backend.editorTagsCsv
            descInput.text = backend.editorDescription
            noteInput.text = backend.editorCuratorNote
        }
    }

    function commitMeta(overrideMode) {
        if (backend.editorChannelId.length === 0)
            return
        const mode = overrideMode !== undefined ? overrideMode : backend.editorPlayMode
        backend.updatePlaylistMeta(
            backend.editorChannelId,
            titleInput.text,
            folderInput.text,
            mode,
            descInput.text,
            genreInput.text,
            moodInput.text,
            tagsInput.text,
            noteInput.text
        )
    }

    // Primary metadata row: Title, Folder, Play Mode
    GridLayout {
        Layout.fillWidth: true
        columns: root.width < 520 ? 1 : 3
        columnSpacing: Tokens.spaceSm
        rowSpacing: Tokens.spaceSm

        SearchField {
            id: titleInput
            Layout.fillWidth: true
            iconName: "edit-3"
            placeholderText: qsTr("Playlist title")
            onEditingFinished: root.commitMeta()
            onAccepted: root.commitMeta()
        }

        SearchField {
            id: folderInput
            Layout.fillWidth: root.width < 520
            Layout.preferredWidth: root.width < 520 ? -1 : 150
            iconName: "folder"
            placeholderText: qsTr("Folder")
            onEditingFinished: root.commitMeta()
            onAccepted: root.commitMeta()
        }

        // Play mode segmented selector
        Rectangle {
            implicitWidth: modeRow.implicitWidth + 6
            implicitHeight: 38
            radius: theme.controlRadius > 0 ? theme.controlRadius : 8
            color: theme.surface2
            border.width: 1
            border.color: theme.hairline

            Row {
                id: modeRow
                anchors.centerIn: parent
                spacing: 2

                Repeater {
                    model: [
                        { key: "sequential", label: qsTr("Seq") },
                        { key: "shuffle", label: qsTr("Shuf") },
                        { key: "loop", label: qsTr("Loop") }
                    ]

                    Rectangle {
                        required property var modelData
                        readonly property bool active: backend.editorPlayMode === modelData.key
                        width: mText.implicitWidth + 14
                        height: 30
                        radius: theme.controlRadius > 0 ? Math.max(4, theme.controlRadius - 2) : 6
                        color: active ? theme.accent : (mHover.containsMouse ? theme.surfaceRaised : "transparent")

                        Text {
                            id: mText
                            anchors.centerIn: parent
                            text: modelData.label
                            font.family: Tokens.sansFamily
                            font.pixelSize: 11
                            font.weight: active ? Font.DemiBold : Font.Medium
                            color: active ? theme.accentForeground : theme.secondaryText
                        }

                        MouseArea {
                            id: mHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.commitMeta(modelData.key)
                        }
                    }
                }
            }
        }
    }

    // Collapsible Rich Metadata Panel (Genre, Mood, Tags, Description, Curator Note)
    Rectangle {
        Layout.fillWidth: true
        visible: root.showDetails
        implicitHeight: metaCol.implicitHeight + 16
        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
        color: theme.surface1
        border.width: 1
        border.color: theme.hairline

        ColumnLayout {
            id: metaCol
            anchors.fill: parent
            anchors.margins: 8
            spacing: 6

            GridLayout {
                Layout.fillWidth: true
                columns: root.width < 520 ? 1 : 3
                columnSpacing: 6
                rowSpacing: 6

                SearchField {
                    id: genreInput
                    Layout.fillWidth: true
                    iconName: "film"
                    placeholderText: qsTr("Genre (e.g. e/acc & Future)")
                    onEditingFinished: root.commitMeta()
                    onAccepted: root.commitMeta()
                }

                SearchField {
                    id: moodInput
                    Layout.fillWidth: true
                    iconName: "sparkles"
                    placeholderText: qsTr("Mood (e.g. Nocturnal)")
                    onEditingFinished: root.commitMeta()
                    onAccepted: root.commitMeta()
                }

                SearchField {
                    id: tagsInput
                    Layout.fillWidth: true
                    iconName: "layers"
                    placeholderText: qsTr("Tags (omarchy, e/acc, synth)")
                    onEditingFinished: root.commitMeta()
                    onAccepted: root.commitMeta()
                }
            }

            SearchField {
                id: descInput
                Layout.fillWidth: true
                iconName: "edit-3"
                placeholderText: qsTr("Short description for discovery & sharing...")
                onEditingFinished: root.commitMeta()
                onAccepted: root.commitMeta()
            }

            SearchField {
                id: noteInput
                Layout.fillWidth: true
                iconName: "star"
                placeholderText: qsTr("Curator note or viewing tip (optional)...")
                onEditingFinished: root.commitMeta()
                onAccepted: root.commitMeta()
            }
        }
    }

    // Action toolbar
    Flow {
        Layout.fillWidth: true
        spacing: 6

        ActionButton {
            variant: "primary"
            iconName: "play"
            text: qsTr("Play")
            enabled: backend.editorModel.count > 0
            onClicked: {
                root.commitMeta()
                backend.tuneChannelById(backend.editorChannelId, false)
                root.close()
            }
        }

        ActionButton {
            variant: root.showDetails ? "primary" : "ghost"
            iconName: "edit-3"
            text: root.showDetails ? qsTr("Hide Metadata") : qsTr("Metadata")
            onClicked: root.showDetails = !root.showDetails
        }

        ActionButton {
            variant: "ghost"
            iconName: "sparkles"
            text: backend.editorBusy ? qsTr("Expanding...") : qsTr("Expand w/ Bezz")
            enabled: !backend.editorBusy
            onClicked: backend.editorExpandWithBezz()
        }

        ActionButton {
            variant: "ghost"
            iconName: "shuffle"
            text: qsTr("Shuffle")
            enabled: backend.editorModel.count > 1
            onClicked: backend.editorShuffle()
        }

        ActionButton {
            variant: "ghost"
            iconName: "layers"
            text: qsTr("Dedupe")
            enabled: backend.editorModel.count > 1
            onClicked: backend.editorDeduplicate()
        }

        ActionButton {
            variant: "ghost"
            iconName: "heart-pulse"
            text: backend.editorHealthChecking ? qsTr("Checking...") : qsTr("Check Links")
            enabled: backend.editorModel.count > 0 && !backend.editorHealthChecking
            onClicked: backend.editorCheckLinks()
        }

        ActionButton {
            variant: "ghost"
            iconName: "share-2"
            text: qsTr("Share")
            onClicked: {
                root.commitMeta()
                root.shareRequested(backend.editorChannelId)
            }
        }

        ActionButton {
            variant: "ghost"
            iconName: "undo-2"
            text: qsTr("Undo")
            visible: backend.canUndoPlaylist
            onClicked: backend.undoLastPlaylistChange()
        }

        ActionButton {
            variant: "danger"
            iconName: "trash"
            text: qsTr("Delete")
            onClicked: {
                const id = backend.editorChannelId
                root.close()
                backend.deleteSmartChannel(id)
            }
        }
    }

    // Quick-add track URL bar
    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        SearchField {
            id: addUrlInput
            Layout.fillWidth: true
            iconName: "plus"
            placeholderText: qsTr("Paste a YouTube, PeerTube, Archive, or HLS video URL to append...")
            onAccepted: {
                if (backend.editorAddTrackUrl(addUrlInput.text))
                    addUrlInput.text = ""
            }
        }

        ActionButton {
            variant: "ghost"
            iconName: "plus"
            text: qsTr("Add URL")
            enabled: addUrlInput.text.trim().length > 0
            onClicked: {
                if (backend.editorAddTrackUrl(addUrlInput.text))
                    addUrlInput.text = ""
            }
        }
    }

    // Track list container with drag-and-drop + instant ↑↓ reordering
    Item {
        id: listContainer
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(120, Math.min(root.showDetails ? 210 : 310, root.maxSheetHeight - (root.showDetails ? 450 : 345)))

        Rectangle {
            anchors.fill: parent
            radius: theme.controlRadius > 0 ? theme.controlRadius : 10
            color: theme.surface1
            border.width: 1
            border.color: theme.hairline
        }

        ListView {
            id: trackList
            objectName: "playlistEditorTrackList"
            anchors.fill: parent
            anchors.margins: 6
            clip: true
            spacing: 4
            model: backend.editorModel

            Basic.ScrollBar.vertical: Basic.ScrollBar {
                policy: Basic.ScrollBar.AsNeeded
            }

            displaced: Transition {
                NumberAnimation { properties: "y"; duration: 150; easing.type: Easing.OutCubic }
            }

            delegate: Item {
                id: trackRow
                required property int rowIndex
                required property string title
                required property string creator
                required property string connector
                required property string durationLabel
                required property string healthStatus

                readonly property bool isSelected: root.selectedRow === rowIndex
                readonly property bool isDraggingThis: root.draggingRow === rowIndex

                width: trackList.width
                height: 50

                // Drop target indicator line
                Rectangle {
                    visible: rowDrop.containsDrag && root.draggingRow !== trackRow.rowIndex
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: root.draggingRow > trackRow.rowIndex ? parent.top : undefined
                    anchors.bottom: root.draggingRow < trackRow.rowIndex ? parent.bottom : undefined
                    height: 2
                    radius: 1
                    color: theme.accent
                    z: 10
                }

                DropArea {
                    id: rowDrop
                    anchors.fill: parent
                    keys: ["playlist-track"]
                    onDropped: function(drop) {
                        const from = root.draggingRow
                        const to = trackRow.rowIndex
                        if (from >= 0 && from !== to)
                            backend.editorMoveItem(from, to)
                        drop.accept()
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    radius: theme.controlRadius > 0 ? Math.max(4, theme.controlRadius - 2) : 8
                    color: trackRow.isSelected ? theme.accentSoft
                         : (rowHover.containsMouse ? theme.surfaceRaised : theme.surface2)
                    border.width: 1
                    border.color: trackRow.isSelected ? theme.accent : theme.hairline
                    opacity: trackRow.isDraggingThis ? 0.35 : 1.0

                    Behavior on color { ColorAnimation { duration: Tokens.durationMicro } }

                    MouseArea {
                        id: rowHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectedRow = trackRow.rowIndex
                        onDoubleClicked: {
                            backend.editorPlayItem(trackRow.rowIndex)
                            root.close()
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 6

                        // Drag handle
                        Item {
                            implicitWidth: 20
                            implicitHeight: 34

                            Icon {
                                anchors.centerIn: parent
                                name: "grip-vertical"
                                size: 15
                                color: gripMouse.containsMouse || trackRow.isDraggingThis
                                       ? theme.accent : theme.mutedText
                            }

                            MouseArea {
                                id: gripMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                drag.target: trackGhost
                                drag.axis: Drag.YAxis
                                onPressed: function(mouse) {
                                    root.draggingRow = trackRow.rowIndex
                                    root.draggingTitle = trackRow.title
                                    const pt = mapToItem(listContainer, mouse.x, mouse.y)
                                    trackGhost.x = 10
                                    trackGhost.y = pt.y - trackGhost.height / 2
                                    trackGhost.Drag.active = true
                                }
                                onReleased: {
                                    trackGhost.Drag.drop()
                                    trackGhost.Drag.active = false
                                    root.draggingRow = -1
                                }
                                onCanceled: {
                                    trackGhost.Drag.active = false
                                    root.draggingRow = -1
                                }
                            }
                        }

                        // Position index
                        Text {
                            Layout.preferredWidth: 20
                            text: String(trackRow.rowIndex + 1).padStart(2, "0")
                            font.family: Tokens.monoFamily
                            font.pixelSize: 11
                            color: theme.mutedText
                            horizontalAlignment: Text.AlignRight
                        }

                        // Link health indicator dot
                        Rectangle {
                            visible: trackRow.healthStatus !== "unknown"
                            implicitWidth: 8
                            implicitHeight: 8
                            radius: 4
                            color: trackRow.healthStatus === "ok" ? theme.successColor
                                 : (trackRow.healthStatus === "dead" ? theme.liveColor : theme.warningColor)
                        }

                        // Title & Creator
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: trackRow.title
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontBodySmall
                                font.weight: Font.Medium
                                color: theme.foreground
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: trackRow.creator.length > 0
                                textFormat: Text.PlainText
                                text: trackRow.creator
                                font.family: Tokens.sansFamily
                                font.pixelSize: 11
                                color: theme.mutedText
                                elide: Text.ElideRight
                            }
                        }

                        // Connector badge
                        PillBadge {
                            visible: root.width >= 540
                            text: trackRow.connector.toUpperCase()
                            variant: trackRow.connector === "iptv_org" ? "live" : "subtle"
                        }

                        // Duration label
                        Text {
                            visible: root.width >= 480 && trackRow.durationLabel.length > 0
                            text: trackRow.durationLabel
                            font.family: Tokens.monoFamily
                            font.pixelSize: 11
                            color: theme.mutedText
                        }

                        // Instant 1-click Move Up / Move Down buttons
                        Rectangle {
                            implicitWidth: 24
                            implicitHeight: 24
                            radius: 6
                            color: upMouse.containsMouse && trackRow.rowIndex > 0 ? theme.accentSoft : "transparent"
                            opacity: trackRow.rowIndex > 0 ? 1.0 : 0.25

                            Text {
                                anchors.centerIn: parent
                                text: "↑"
                                font.family: Tokens.monoFamily
                                font.pixelSize: 12
                                font.weight: Font.Bold
                                color: upMouse.containsMouse && trackRow.rowIndex > 0 ? theme.accent : theme.secondaryText
                            }

                            MouseArea {
                                id: upMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: trackRow.rowIndex > 0
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    const target = trackRow.rowIndex - 1
                                    backend.editorMoveItem(trackRow.rowIndex, target)
                                    root.selectedRow = target
                                }
                            }
                        }

                        Rectangle {
                            implicitWidth: 24
                            implicitHeight: 24
                            radius: 6
                            color: downMouse.containsMouse && trackRow.rowIndex < backend.editorModel.count - 1 ? theme.accentSoft : "transparent"
                            opacity: trackRow.rowIndex < backend.editorModel.count - 1 ? 1.0 : 0.25

                            Text {
                                anchors.centerIn: parent
                                text: "↓"
                                font.family: Tokens.monoFamily
                                font.pixelSize: 12
                                font.weight: Font.Bold
                                color: downMouse.containsMouse && trackRow.rowIndex < backend.editorModel.count - 1 ? theme.accent : theme.secondaryText
                            }

                            MouseArea {
                                id: downMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: trackRow.rowIndex < backend.editorModel.count - 1
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    const target = trackRow.rowIndex + 1
                                    backend.editorMoveItem(trackRow.rowIndex, target)
                                    root.selectedRow = target
                                }
                            }
                        }

                        // Play this track
                        IconButton {
                            iconName: "play"
                            iconSize: 13
                            buttonSize: 26
                            circular: true
                            tooltip: qsTr("Play track")
                            onClicked: {
                                backend.editorPlayItem(trackRow.rowIndex)
                                root.close()
                            }
                        }

                        // Remove track
                        IconButton {
                            iconName: "trash"
                            iconSize: 13
                            buttonSize: 26
                            circular: true
                            tooltip: qsTr("Remove track")
                            onClicked: backend.editorRemoveItem(trackRow.rowIndex)
                        }
                    }
                }
            }

            // Empty playlist state
            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 40
                visible: trackList.count === 0
                spacing: Tokens.spaceSm

                Icon {
                    Layout.alignment: Qt.AlignHCenter
                    name: "layers"
                    size: 28
                    color: theme.mutedText
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("This playlist is empty — paste a URL above or let Bezz fill it")
                    horizontalAlignment: Text.AlignHCenter
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    font.weight: Font.Medium
                    color: theme.secondaryText
                    wrapMode: Text.Wrap
                }

                ActionButton {
                    Layout.alignment: Qt.AlignHCenter
                    variant: "primary"
                    iconName: "sparkles"
                    text: backend.editorBusy ? qsTr("Searching open sources...") : qsTr("Fill with Bezz")
                    enabled: !backend.editorBusy
                    onClicked: backend.editorExpandWithBezz()
                }
            }
        }

        // Floating ghost card during track drag
        Rectangle {
            id: trackGhost
            visible: root.draggingRow >= 0
            width: listContainer.width - 20
            height: 44
            radius: theme.controlRadius > 0 ? theme.controlRadius : 8
            color: theme.surfaceRaised
            border.width: 2
            border.color: theme.accent
            opacity: 0.94
            z: 50

            Drag.keys: ["playlist-track"]
            Drag.hotSpot.x: width / 2
            Drag.hotSpot.y: height / 2

            RowLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                Icon {
                    name: "grip-vertical"
                    size: 14
                    color: theme.accent
                }

                Text {
                    Layout.fillWidth: true
                    text: root.draggingTitle
                    textFormat: Text.PlainText
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    font.weight: Font.DemiBold
                    color: theme.foreground
                    elide: Text.ElideRight
                }
            }
        }
    }

    // Footer tip + Done
    RowLayout {
        Layout.fillWidth: true
        spacing: Tokens.spaceSm

        Text {
            Layout.fillWidth: true
            text: qsTr("Drag handle, click ↑↓, or press Alt+↑/↓ to reorder · Ctrl+Z undoes edits")
            font.family: Tokens.sansFamily
            font.pixelSize: 11
            color: theme.mutedText
            elide: Text.ElideRight
        }

        ActionButton {
            variant: "primary"
            text: qsTr("Done")
            onClicked: {
                root.commitMeta()
                root.close()
            }
        }
    }
}
