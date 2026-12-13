import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import OmarchyUI

// "Have a video to share?" — Native OCME Creator Video Upload, Authoritative
// Collaborator Split Sheet, & Multi-Showrunner Publisher speaking directly to
// RIC Gateway (`gateway.theric.link` / `gateway-dev.theric.link`).
ModalSheet {
    id: root
    objectName: "shareVideoSheet"

    signal openEnrollRequested()

    title: qsTr("Have a video to share?")
    subtitle: qsTr("Upload to your OCME Creator collection or submit directly to Showrunners with a full Split Sheet")
    iconName: "upload"
    sheetWidth: 660
    closePolicy: uploader.busy ? Basic.Popup.NoAutoClose : (Basic.Popup.CloseOnEscape | Basic.Popup.CloseOnPressOutside)

    property bool shareWithShowrunners: true
    property string selectedGenre: "music_video"
    property string videoTitle: ""
    property string videoDescription: ""
    property string keywordsCsv: ""

    readonly property var genreChoices: [
        { id: "music_video", label: qsTr("Music Video") },
        { id: "narrative",   label: qsTr("Narrative") },
        { id: "documentary", label: qsTr("Documentary") },
        { id: "interview",   label: qsTr("Interview") },
        { id: "premiere",    label: qsTr("Premiere") },
        { id: "movie",       label: qsTr("Film") },
        { id: "bumper",      label: qsTr("Bumper") }
    ]

    function formatDuration(sec) {
        const s = Math.max(0, Math.round(sec))
        const m = Math.floor(s / 60)
        const r = s % 60
        return m + ":" + (r < 10 ? "0" + r : String(r))
    }

    function nextRole(current) {
        if (current === "primary")
            return "collaborator"
        if (current === "collaborator")
            return "featured"
        return "primary"
    }

    function roleLabel(role) {
        if (role === "primary")
            return qsTr("Primary")
        if (role === "featured")
            return qsTr("Featured")
        return qsTr("Collaborator")
    }

    onOpened: {
        if (backend.enrolled && backend.hasCreatorSession) {
            if (uploader.showrunnerSites.length === 0 && !uploader.sitesLoading)
                uploader.loadShowrunners()
            if (uploader.splitAllocations.length === 0)
                uploader.resetSplitSheet()
        }
    }

    onClosed: {
        titleInput.clearFocus()
        keywordsInput.clearFocus()
        collabSearchInput.clearFocus()
        if (typeof descInput !== "undefined" && descInput)
            descInput.focus = false
    }

    Connections {
        target: uploader
        function onFileChanged() {
            if (uploader.fileName.length > 0 && root.videoTitle.trim().length === 0) {
                const base = uploader.fileName.replace(/\.[^/.]+$/, "").replace(/[_-]+/g, " ").trim()
                root.videoTitle = base
                titleInput.text = base
            }
        }
    }

    FileDialog {
        id: videoFileDialog
        title: qsTr("Choose a video to upload")
        nameFilters: [
            qsTr("Video files (*.mp4 *.mov *.m4v *.webm *.avi *.mkv)"),
            qsTr("All files (*)")
        ]
        onAccepted: {
            if (selectedFile.toString().length > 0)
                uploader.selectVideoFile(selectedFile.toString())
        }
    }

    // -------------------------------------------------------------------------
    // Gate: Require active aimvc-omarchy Creator Pass + Sentinel session
    // -------------------------------------------------------------------------
    Rectangle {
        visible: !backend.enrolled || !backend.hasCreatorSession
        Layout.fillWidth: true
        implicitHeight: gateCol.implicitHeight + 28
        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
        color: theme.surface1
        border.width: 1
        border.color: theme.accentGlow

        ColumnLayout {
            id: gateCol
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Icon {
                    name: "shield"
                    size: 16
                    color: theme.accent
                }

                Text {
                    Layout.fillWidth: true
                    text: backend.enrolled
                          ? qsTr("Refresh your OCME Creator session to upload")
                          : qsTr("Connect your optional OCME Creator Pass to upload")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBody
                    font.weight: Font.DemiBold
                    color: theme.foreground
                    wrapMode: Text.Wrap
                }
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("Already in OCME? Enter your email to link this machine once. New to OCME? One email click activates your OCME Creator DID for direct-to-R2 video uploads and Split Sheets across musicvideoshow.ai and omarchyrocks.com. Watching channels & using Bezz never require sign-in.")
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontCaption
                color: theme.secondaryText
                lineHeight: 1.38
                wrapMode: Text.Wrap
            }

            Flow {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                ActionButton {
                    variant: "primary"
                    iconName: "sparkles"
                    text: backend.enrolled ? qsTr("Re-verify email") : qsTr("Connect email")
                    onClicked: root.openEnrollRequested()
                }

                ActionButton {
                    variant: "ghost"
                    text: qsTr("Not now — keep watching")
                    onClicked: root.close()
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // Main Upload & Split Sheet Studio (shown when enrolled with Creator session)
    // -------------------------------------------------------------------------
    ColumnLayout {
        visible: backend.enrolled && backend.hasCreatorSession
        Layout.fillWidth: true
        spacing: Tokens.spaceMd

        // Post-publish Success Receipt
        Rectangle {
            visible: uploader.phase === "done"
            Layout.fillWidth: true
            implicitHeight: doneCol.implicitHeight + 28
            radius: theme.controlRadius > 0 ? theme.controlRadius : 10
            color: theme.accentSoft
            border.width: 1
            border.color: theme.accent

            ColumnLayout {
                id: doneCol
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Icon {
                        name: "check"
                        size: 18
                        color: theme.accent
                    }

                    Text {
                        Layout.fillWidth: true
                        text: uploader.sharedShowrunnerResults.length > 0
                              ? qsTr("Published & shared with %Ln Showrunners!", "", uploader.sharedShowrunnerResults.length)
                              : qsTr("Published to your OCME personal collection!")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontSubtitle
                        font.weight: Font.Bold
                        color: theme.foreground
                        wrapMode: Text.Wrap
                    }

                    PillBadge {
                        visible: uploader.publishedStatus.length > 0
                        text: uploader.publishedStatus.toUpperCase()
                        variant: "accent"
                    }
                }

                // Canonical Content DID + Copy
                RowLayout {
                    visible: uploader.publishedContentDid.length > 0
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        text: qsTr("CONTENT DID")
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        color: theme.mutedText
                    }

                    Text {
                        Layout.fillWidth: true
                        text: uploader.publishedContentDid
                        textFormat: Text.PlainText
                        font.family: Tokens.monoFamily
                        font.pixelSize: 11
                        color: theme.foreground
                        elide: Text.ElideMiddle
                    }

                    IconButton {
                        iconName: "copy"
                        iconSize: 13
                        buttonSize: 26
                        circular: true
                        tooltip: qsTr("Copy Content DID")
                        onClicked: uploader.copyToClipboard(uploader.publishedContentDid, qsTr("Content DID"))
                    }
                }

                // Split Sheet DID + Copy
                RowLayout {
                    visible: uploader.publishedSplitSheetDid.length > 0
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        text: qsTr("SPLIT SHEET")
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        color: theme.mutedText
                    }

                    Text {
                        Layout.fillWidth: true
                        text: uploader.publishedSplitSheetDid
                        textFormat: Text.PlainText
                        font.family: Tokens.monoFamily
                        font.pixelSize: 11
                        color: theme.secondaryText
                        elide: Text.ElideMiddle
                    }

                    IconButton {
                        iconName: "copy"
                        iconSize: 13
                        buttonSize: 26
                        circular: true
                        tooltip: qsTr("Copy Split Sheet DID")
                        onClicked: uploader.copyToClipboard(uploader.publishedSplitSheetDid, qsTr("Split Sheet DID"))
                    }
                }

                // Showrunner share outcome badges
                Flow {
                    visible: uploader.sharedShowrunnerResults.length > 0
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: uploader.sharedShowrunnerResults
                        PillBadge {
                            required property var modelData
                            text: (modelData.ok ? "✓ " : "✕ ") + (modelData.name || modelData.siteDid)
                            variant: modelData.ok ? "subtle" : "live"
                            pulsing: false
                        }
                    }
                }

                // Collaborator invite summary / retry warning
                RowLayout {
                    visible: uploader.invitationsSent > 0 || uploader.pendingInvites > 0 || uploader.invitationWarning.length > 0
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: uploader.invitationWarning.length > 0
                              ? uploader.invitationWarning
                              : qsTr("Split Sheet collaborator invites sent: %1 (pending acceptance: %2)")
                                    .arg(uploader.invitationsSent)
                                    .arg(uploader.pendingInvites)
                        textFormat: Text.PlainText
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: uploader.invitationWarning.length > 0 ? theme.liveColor : theme.secondaryText
                        wrapMode: Text.Wrap
                    }

                    ActionButton {
                        visible: uploader.invitationWarning.length > 0
                        variant: "subtle"
                        text: qsTr("Resend invites")
                        implicitHeight: 28
                        onClicked: uploader.resendCollaboratorInvites()
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: Tokens.spaceSm

                    ActionButton {
                        variant: "primary"
                        iconName: "external-link"
                        text: qsTr("Build your CubiCube®")
                        onClicked: backend.openExternalEcosystemUrl(uploader.cubicubeLaunchUrl())
                    }

                    ActionButton {
                        variant: "subtle"
                        iconName: "upload"
                        text: qsTr("Upload another")
                        onClicked: {
                            uploader.reset()
                            root.videoTitle = ""
                            root.videoDescription = ""
                            root.keywordsCsv = ""
                            titleInput.text = ""
                            descInput.text = ""
                            keywordsInput.text = ""
                        }
                    }

                    ActionButton {
                        variant: "ghost"
                        text: qsTr("Done")
                        onClicked: root.close()
                    }
                }
            }
        }

        // Form sections (hidden after publish completes so receipt stays uncluttered)
        ColumnLayout {
            visible: uploader.phase !== "done"
            Layout.fillWidth: true
            spacing: Tokens.spaceMd

            // -----------------------------------------------------------------
            // Section 1 — Destination: Personal Collection vs 1-to-Many Showrunners
            // -----------------------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: qsTr("1 · WHERE SHOULD THIS VIDEO GO?")
                    font.family: Tokens.monoFamily
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.letterSpacing: 1.2
                    color: theme.mutedText
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    ActionButton {
                        Layout.fillWidth: true
                        variant: root.shareWithShowrunners ? "primary" : "subtle"
                        iconName: "radio"
                        text: qsTr("Share with Showrunners")
                        enabled: !uploader.busy
                        onClicked: {
                            root.shareWithShowrunners = true
                            if (uploader.showrunnerSites.length === 0 && !uploader.sitesLoading)
                                uploader.loadShowrunners()
                        }
                    }

                    ActionButton {
                        Layout.fillWidth: true
                        variant: !root.shareWithShowrunners ? "primary" : "subtle"
                        iconName: "folder"
                        text: qsTr("Personal Collection Only")
                        enabled: !uploader.busy
                        onClicked: root.shareWithShowrunners = false
                    }
                }

                // Multi-select Showrunner checklist
                Rectangle {
                    visible: root.shareWithShowrunners
                    Layout.fillWidth: true
                    implicitHeight: sitesCol.implicitHeight + 20
                    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                    color: theme.surface1
                    border.width: 1
                    border.color: theme.hairline

                    ColumnLayout {
                        id: sitesCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                Layout.fillWidth: true
                                text: uploader.sitesLoading
                                      ? qsTr("Loading active OCME Showrunners...")
                                      : qsTr("Select one or more Showrunners (%1 selected)").arg(uploader.selectedShowrunnerCount)
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                font.weight: Font.DemiBold
                                color: theme.secondaryText
                            }

                            ActionButton {
                                visible: uploader.showrunnerSites.length > 0 && !uploader.busy
                                variant: "ghost"
                                text: qsTr("All")
                                implicitHeight: 24
                                leftPadding: 8
                                rightPadding: 8
                                onClicked: uploader.selectAllShowrunners(true)
                            }

                            ActionButton {
                                visible: uploader.selectedShowrunnerCount > 0 && !uploader.busy
                                variant: "ghost"
                                text: qsTr("Clear")
                                implicitHeight: 24
                                leftPadding: 8
                                rightPadding: 8
                                onClicked: uploader.selectAllShowrunners(false)
                            }

                            IconButton {
                                iconName: "refresh"
                                iconSize: 13
                                buttonSize: 24
                                circular: true
                                enabled: !uploader.sitesLoading && !uploader.busy
                                tooltip: qsTr("Refresh Showrunner directory")
                                onClicked: uploader.loadShowrunners()
                            }
                        }

                        Text {
                            visible: uploader.sitesError.length > 0
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: uploader.sitesError
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontCaption
                            color: theme.liveColor
                            wrapMode: Text.Wrap
                        }

                        Text {
                            visible: !uploader.sitesLoading && uploader.sitesError.length === 0 && uploader.showrunnerSites.length === 0
                            Layout.fillWidth: true
                            text: qsTr("No active Showrunners found yet. You can still upload to your Personal Collection Only.")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontCaption
                            color: theme.mutedText
                            wrapMode: Text.Wrap
                        }

                        Flow {
                            visible: uploader.showrunnerSites.length > 0
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: uploader.showrunnerSites

                                Rectangle {
                                    required property var modelData
                                    readonly property bool picked: !!modelData.selected
                                    implicitWidth: Math.min(sitesCol.width, siteChipRow.implicitWidth + 18)
                                    implicitHeight: 32
                                    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                                    color: picked ? theme.accentSoft : theme.surface2
                                    border.width: 1
                                    border.color: picked ? theme.accent : theme.hairline

                                    MouseArea {
                                        anchors.fill: parent
                                        enabled: !uploader.busy
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: uploader.toggleShowrunnerSite(modelData.siteDid)
                                    }

                                    RowLayout {
                                        id: siteChipRow
                                        anchors.centerIn: parent
                                        spacing: 6

                                        Icon {
                                            name: picked ? "check" : "radio"
                                            size: 13
                                            color: picked ? theme.accent : theme.mutedText
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: modelData.name || modelData.domain || modelData.showrunnerSlug
                                            font.family: Tokens.sansFamily
                                            font.pixelSize: Tokens.fontCaption
                                            font.weight: picked ? Font.DemiBold : Font.Medium
                                            color: picked ? theme.foreground : theme.secondaryText
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            visible: (modelData.domain || "").length > 0 && modelData.domain !== modelData.name
                                            textFormat: Text.PlainText
                                            text: modelData.domain
                                            font.family: Tokens.monoFamily
                                            font.pixelSize: 10
                                            color: theme.mutedText
                                            elide: Text.ElideRight
                                        }

                                        PillBadge {
                                            visible: !!modelData.isDefault
                                            text: qsTr("DEFAULT")
                                            variant: "accent"
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // Section 2 — Video File Picker, Preflight & Duplicate Fast-Path
            // -----------------------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: qsTr("2 · VIDEO FILE")
                    font.family: Tokens.monoFamily
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.letterSpacing: 1.2
                    color: theme.mutedText
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: fileRow.implicitHeight + 20
                    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                    color: theme.surface1
                    border.width: 1
                    border.color: uploader.filePath.length > 0 ? theme.accentGlow : theme.hairline

                    RowLayout {
                        id: fileRow
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 12

                        // Thumbnail preview or film icon badge
                        Rectangle {
                            implicitWidth: 76
                            implicitHeight: 46
                            radius: 6
                            color: theme.surface2
                            border.width: 1
                            border.color: theme.hairline
                            clip: true

                            Image {
                                anchors.fill: parent
                                visible: uploader.posterDataUrl.length > 0
                                source: uploader.posterDataUrl
                                fillMode: Image.PreserveAspectCrop
                            }

                            Icon {
                                anchors.centerIn: parent
                                visible: uploader.posterDataUrl.length === 0
                                name: "film"
                                size: 20
                                color: theme.mutedText
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Text {
                                Layout.fillWidth: true
                                text: uploader.fileName.length > 0 ? uploader.fileName : qsTr("No video selected")
                                textFormat: Text.PlainText
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontBody
                                font.weight: Font.DemiBold
                                color: uploader.fileName.length > 0 ? theme.foreground : theme.mutedText
                                elide: Text.ElideMiddle
                            }

                            Flow {
                                visible: uploader.filePath.length > 0
                                Layout.fillWidth: true
                                spacing: 6

                                PillBadge {
                                    visible: uploader.fileSizeLabel.length > 0
                                    text: uploader.fileSizeLabel
                                    variant: "mono"
                                }
                                PillBadge {
                                    visible: uploader.durationSeconds > 0
                                    text: root.formatDuration(uploader.durationSeconds)
                                    variant: "mono"
                                }
                                PillBadge {
                                    visible: uploader.videoWidth > 0 && uploader.videoHeight > 0
                                    text: uploader.videoWidth + "×" + uploader.videoHeight
                                    variant: "mono"
                                }
                                PillBadge {
                                    visible: uploader.fileHash.length >= 8
                                    text: "SHA " + uploader.fileHash.slice(0, 8)
                                    variant: "mono"
                                }
                            }
                        }

                        ActionButton {
                            variant: uploader.filePath.length > 0 ? "subtle" : "primary"
                            iconName: "folder"
                            text: uploader.filePath.length > 0 ? qsTr("Change") : qsTr("Choose video")
                            enabled: !uploader.busy
                            onClicked: videoFileDialog.open()
                        }
                    }
                }

                // Duplicate fast-path notice
                Rectangle {
                    visible: uploader.duplicateDetected && uploader.duplicateContentDid.length > 0
                    Layout.fillWidth: true
                    implicitHeight: dupLbl.implicitHeight + 16
                    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                    color: theme.accentSoft
                    border.width: 1
                    border.color: theme.accent

                    Text {
                        id: dupLbl
                        anchors.fill: parent
                        anchors.margins: 8
                        text: qsTr("Duplicate fast-path: this file is already in your OCME collection (%1). Submitting will share it immediately with your selected Showrunners without re-uploading!").arg(uploader.duplicateContentDid)
                        textFormat: Text.PlainText
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: theme.foreground
                        wrapMode: Text.Wrap
                    }
                }
            }

            // -----------------------------------------------------------------
            // Section 3 — Video Metadata (Title, Genre, Description, Tags)
            // -----------------------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: qsTr("3 · DETAILS")
                    font.family: Tokens.monoFamily
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.letterSpacing: 1.2
                    color: theme.mutedText
                }

                SearchField {
                    id: titleInput
                    Layout.fillWidth: true
                    iconName: "edit-3"
                    placeholderText: qsTr("Video title (required)")
                    enabled: !uploader.busy
                    onTextChanged: root.videoTitle = text
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 62
                    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                    color: theme.surface2
                    border.width: 1
                    border.color: descInput.activeFocus ? theme.accent : theme.hairline

                    Basic.ScrollView {
                        anchors.fill: parent
                        anchors.margins: 8

                        Basic.TextArea {
                            id: descInput
                            enabled: !uploader.busy
                            wrapMode: TextEdit.Wrap
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBodySmall
                            color: theme.foreground
                            placeholderText: qsTr("Short description, production credits, or story behind the video (optional)")
                            placeholderTextColor: theme.mutedText
                            background: Item {}
                            onTextChanged: root.videoDescription = text
                        }
                    }
                }

                // Canonical OCME 7-genre chips
                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: root.genreChoices

                        Rectangle {
                            required property var modelData
                            readonly property bool active: root.selectedGenre === modelData.id
                            implicitWidth: gLbl.implicitWidth + 18
                            implicitHeight: 28
                            radius: 14
                            color: active ? theme.accent : theme.surface2
                            border.width: active ? 0 : 1
                            border.color: theme.hairline

                            MouseArea {
                                anchors.fill: parent
                                enabled: !uploader.busy
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.selectedGenre = modelData.id
                            }

                            Text {
                                id: gLbl
                                anchors.centerIn: parent
                                text: modelData.label
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontCaption
                                font.weight: active ? Font.DemiBold : Font.Medium
                                color: active ? theme.accentForeground : theme.secondaryText
                            }
                        }
                    }
                }

                SearchField {
                    id: keywordsInput
                    Layout.fillWidth: true
                    iconName: "sparkles"
                    placeholderText: qsTr("Tags (comma-separated, e.g. omarchy, techno-optimist, ai-music)")
                    enabled: !uploader.busy
                    onTextChanged: root.keywordsCsv = text
                }
            }

            // -----------------------------------------------------------------
            // Section 4 — Authoritative OCME Collaborator Split Sheet (100.0%)
            // -----------------------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("4 · COLLABORATOR SPLIT SHEET (60% CREATOR POOL)")
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        font.letterSpacing: 1.2
                        color: theme.mutedText
                    }

                    PillBadge {
                        text: uploader.splitTotalPercent.toFixed(1) + "%"
                        variant: uploader.splitValid ? "accent" : "live"
                        pulsing: false
                    }

                    ActionButton {
                        visible: uploader.splitAllocations.length > 1 && !uploader.busy
                        variant: "ghost"
                        text: qsTr("Split evenly")
                        implicitHeight: 24
                        leftPadding: 8
                        rightPadding: 8
                        onClicked: uploader.splitEvenly()
                    }
                }

                // Collaborator allocation rows
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: splitCol.implicitHeight + 16
                    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                    color: theme.surface1
                    border.width: 1
                    border.color: uploader.splitValid ? theme.hairline : theme.liveColor

                    ColumnLayout {
                        id: splitCol
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 6

                        Repeater {
                            model: uploader.splitAllocations

                            Rectangle {
                                required property int index
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 42
                                radius: 6
                                color: theme.surface2
                                border.width: 1
                                border.color: theme.hairline

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 8
                                    spacing: 8

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Text {
                                                Layout.fillWidth: true
                                                textFormat: Text.PlainText
                                                text: modelData.creatorName || modelData.creatorEmail
                                                font.family: Tokens.sansFamily
                                                font.pixelSize: Tokens.fontCaption
                                                font.weight: Font.DemiBold
                                                color: theme.foreground
                                                elide: Text.ElideRight
                                            }

                                            PillBadge {
                                                text: modelData.isSelf
                                                      ? qsTr("YOU")
                                                      : (modelData.registered ? qsTr("OCME") : qsTr("INVITE"))
                                                variant: modelData.isSelf ? "accent" : "subtle"
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            textFormat: Text.PlainText
                                            text: modelData.creatorEmail
                                            font.family: Tokens.monoFamily
                                            font.pixelSize: 10
                                            color: theme.mutedText
                                            elide: Text.ElideRight
                                        }
                                    }

                                    // Role cycle chip
                                    ActionButton {
                                        variant: "ghost"
                                        text: root.roleLabel(modelData.role)
                                        implicitHeight: 26
                                        leftPadding: 8
                                        rightPadding: 8
                                        enabled: !uploader.busy
                                        onClicked: uploader.updateCollaboratorRole(index, root.nextRole(modelData.role))
                                    }

                                    // Percentage numeric input
                                    Rectangle {
                                        implicitWidth: 64
                                        implicitHeight: 28
                                        radius: 5
                                        color: theme.surface1
                                        border.width: 1
                                        border.color: pctField.activeFocus ? theme.accent : theme.hairline

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 6
                                            anchors.rightMargin: 6
                                            spacing: 2

                                            Basic.TextField {
                                                id: pctField
                                                Layout.fillWidth: true
                                                enabled: !uploader.busy
                                                text: Number(modelData.percentage).toFixed(1)
                                                horizontalAlignment: TextInput.AlignRight
                                                font.family: Tokens.monoFamily
                                                font.pixelSize: 11
                                                font.weight: Font.Bold
                                                color: theme.foreground
                                                background: Item {}
                                                inputMethodHints: Qt.ImhFormattedNumbersOnly
                                                validator: DoubleValidator { bottom: 0.0; top: 100.0; decimals: 1 }
                                                onEditingFinished: {
                                                    const parsed = parseFloat(text)
                                                    if (!isNaN(parsed) && parsed >= 0 && parsed <= 100)
                                                        uploader.updateCollaboratorPercent(index, parsed)
                                                    else
                                                        text = Number(modelData.percentage).toFixed(1)
                                                }
                                            }

                                            Text {
                                                text: "%"
                                                font.family: Tokens.monoFamily
                                                font.pixelSize: 10
                                                color: theme.mutedText
                                            }
                                        }
                                    }

                                    IconButton {
                                        iconName: "trash"
                                        iconSize: 13
                                        buttonSize: 26
                                        circular: true
                                        enabled: !modelData.isSelf && !uploader.busy
                                        opacity: modelData.isSelf ? 0.25 : 1.0
                                        tooltip: qsTr("Remove collaborator")
                                        onClicked: uploader.removeCollaborator(index)
                                    }
                                }
                            }
                        }

                        // Collaborator Registry Search & Auto-Invite Fallback
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: 2
                            spacing: 6

                            SearchField {
                                id: collabSearchInput
                                Layout.fillWidth: true
                                iconName: "search"
                                placeholderText: qsTr("Add collaborator by OCME name or email...")
                                enabled: !uploader.busy
                                onTextChanged: {
                                    if (text.trim().length >= 2)
                                        uploader.searchCreators(text)
                                    else
                                        uploader.clearCreatorSearch()
                                }
                                onAccepted: {
                                    const q = text.trim()
                                    if (q.indexOf("@") > 0 && q.indexOf(".") > q.indexOf("@")) {
                                        if (uploader.addCollaborator(q, "", "", false, "collaborator")) {
                                            text = ""
                                            uploader.clearCreatorSearch()
                                        }
                                    }
                                }
                            }

                            ActionButton {
                                readonly property bool looksLikeEmail: {
                                    const t = collabSearchInput.text.trim()
                                    const at = t.indexOf("@")
                                    return at > 0 && t.indexOf(".", at) > at + 1
                                }
                                visible: looksLikeEmail
                                variant: "subtle"
                                iconName: "plus"
                                text: qsTr("Invite email")
                                enabled: !uploader.busy
                                onClicked: {
                                    if (uploader.addCollaborator(collabSearchInput.text.trim(), "", "", false, "collaborator")) {
                                        collabSearchInput.text = ""
                                        uploader.clearCreatorSearch()
                                    }
                                }
                            }
                        }

                        // Live canonical Registry matches
                        Flow {
                            visible: uploader.creatorSearchResults.length > 0
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: uploader.creatorSearchResults

                                Rectangle {
                                    required property var modelData
                                    implicitWidth: Math.min(splitCol.width, matchRow.implicitWidth + 16)
                                    implicitHeight: 28
                                    radius: 6
                                    color: theme.accentSoft
                                    border.width: 1
                                    border.color: theme.accentGlow

                                    MouseArea {
                                        anchors.fill: parent
                                        enabled: !uploader.busy
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (uploader.addCollaborator(modelData.email, modelData.name, modelData.did, true, "collaborator")) {
                                                collabSearchInput.text = ""
                                                uploader.clearCreatorSearch()
                                            }
                                        }
                                    }

                                    RowLayout {
                                        id: matchRow
                                        anchors.centerIn: parent
                                        spacing: 5

                                        Icon {
                                            name: "plus"
                                            size: 12
                                            color: theme.accent
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: modelData.name + " · " + modelData.email
                                            font.family: Tokens.sansFamily
                                            font.pixelSize: 11
                                            color: theme.foreground
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }
                        }

                        Text {
                            visible: !uploader.splitValid && uploader.splitError.length > 0
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: uploader.splitError
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontCaption
                            color: theme.liveColor
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // Section 5 — Live Progress Bar, Errors, & Submit Action
            // -----------------------------------------------------------------
            Rectangle {
                visible: uploader.busy || uploader.statusText.length > 0
                Layout.fillWidth: true
                implicitHeight: progCol.implicitHeight + 18
                radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                color: theme.surface1
                border.width: 1
                border.color: uploader.busy ? theme.accentGlow : theme.hairline

                ColumnLayout {
                    id: progCol
                    anchors.fill: parent
                    anchors.margins: 9
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: uploader.statusText
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontCaption
                            font.weight: Font.Medium
                            color: theme.foreground
                            elide: Text.ElideRight
                        }

                        Text {
                            visible: uploader.busy && uploader.totalChunks > 0
                            text: qsTr("%1/%2 chunks").arg(uploader.completedChunks).arg(uploader.totalChunks)
                                  + (uploader.uploadSpeedMbps > 0.05 ? (" · " + uploader.uploadSpeedMbps.toFixed(1) + " MB/s") : "")
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            color: theme.secondaryText
                        }

                        Text {
                            visible: uploader.busy
                            text: Math.round(uploader.progress * 100) + "%"
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            color: theme.accent
                        }
                    }

                    Rectangle {
                        visible: uploader.busy
                        Layout.fillWidth: true
                        implicitHeight: 5
                        radius: 3
                        color: theme.surfaceRaised

                        Rectangle {
                            width: parent.width * Math.max(0.02, Math.min(1.0, uploader.progress))
                            height: parent.height
                            radius: 3
                            color: theme.accent
                            Behavior on width { NumberAnimation { duration: 160 } }
                        }
                    }
                }
            }

            Text {
                visible: uploader.errorText.length > 0
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: uploader.errorText
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontBodySmall
                color: theme.liveColor
                wrapMode: Text.Wrap
            }

            Flow {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                ActionButton {
                    variant: "primary"
                    iconName: "upload"
                    text: {
                        if (uploader.busy)
                            return qsTr("Uploading...")
                        if (root.shareWithShowrunners)
                            return qsTr("Upload & Share (%1)").arg(uploader.selectedShowrunnerCount)
                        return qsTr("Upload to Personal Collection")
                    }
                    enabled: !uploader.busy
                             && uploader.filePath.length > 0
                             && uploader.fileHash.length > 0
                             && root.videoTitle.trim().length > 0
                             && uploader.splitValid
                             && (!root.shareWithShowrunners || uploader.selectedShowrunnerCount > 0)
                    onClicked: uploader.startUploadAndPublish(
                        root.videoTitle,
                        root.videoDescription,
                        root.selectedGenre,
                        root.keywordsCsv,
                        root.shareWithShowrunners)
                }

                ActionButton {
                    visible: uploader.busy
                    variant: "danger"
                    text: qsTr("Cancel upload")
                    onClicked: uploader.cancelUpload()
                }

                ActionButton {
                    visible: !uploader.busy
                    variant: "ghost"
                    text: qsTr("Close")
                    onClicked: root.close()
                }
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("Canonical OCME 5-pool split: 60% Creator Pool (your Split Sheet above), 10% Showrunner, 7.5% Channel, 17.5% Platform, 5% Ecosystem.")
                font.family: Tokens.sansFamily
                font.pixelSize: Math.max(10, Tokens.fontCaption - 1)
                color: theme.mutedText
                wrapMode: Text.Wrap
            }
        }
    }
}
