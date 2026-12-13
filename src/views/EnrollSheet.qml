import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Optional one-time passwordless aimvc-omarchy machine authorization & OCME Creator Pass.
// ONLY needed for the hosted 24/7 AI Music Video Channel live broadcast & OCME uploads.
// Bezz AI curation, playlists, open-stream connectors (YouTube, PeerTube, Internet Archive,
// NASA 4K, CCC, iptv-org), custom M3U lists, local videos, and LAN casting NEVER require an account.
ModalSheet {
    id: root
    objectName: "enrollSheet"

    title: qsTr("Enroll This Omarchy Machine")
    subtitle: qsTr("Unlock the 24/7 AI Music Video Channel, Community Playlist Hub sharing, and Creator Uploads")
    iconName: "radio"
    sheetWidth: 550

    onOpened: {
        if (!backend.enrollWaiting)
            emailInput.focusInput()
    }

    onClosed: {
        emailInput.clearFocus()
    }

    Connections {
        target: backend
        function onEnrollmentCompleted() {
            root.close()
        }
    }

    // Reassurance callout: app is NEVER locked/corked without signing in
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: freeCol.implicitHeight + 20
        radius: theme.controlRadius > 0 ? theme.controlRadius : 8
        color: theme.surface2
        border.width: 1
        border.color: theme.hairline

        ColumnLayout {
            id: freeCol
            anchors.fill: parent
            anchors.margins: 10
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Icon {
                    name: "check"
                    size: 14
                    color: theme.accent
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Watching, Bezz curation, and local playlists work right away")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    font.weight: Font.DemiBold
                    color: theme.foreground
                    wrapMode: Text.Wrap
                }
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("Bezz curation, your local playlists, featured discovery, YouTube, PeerTube, Internet Archive, NASA 4K, CCC, iptv-org, custom M3U streams, local videos, and LAN casting all work right away without enrolling.")
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontCaption
                color: theme.secondaryText
                lineHeight: 1.35
                wrapMode: Text.Wrap
            }
        }
    }

    // Clear two-path explanation: Existing OCME member vs Brand-new Creator
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: infoCol.implicitHeight + 24
        radius: theme.controlRadius > 0 ? theme.controlRadius : 8
        color: theme.surface1
        border.width: 1
        border.color: theme.accentGlow

        ColumnLayout {
            id: infoCol
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Icon {
                    name: "shield"
                    size: 14
                    color: theme.accent
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("One passwordless link for AI Music Video Channel & OCME")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    font.weight: Font.DemiBold
                    color: theme.foreground
                    wrapMode: Text.Wrap
                }
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("• Already in OCME? Enter your email to authorize this Omarchy machine once — your existing account & Creator DID stay unchanged.")
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontCaption
                color: theme.foreground
                lineHeight: 1.35
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("• New to OCME? One click activates your Open Commercial Media Ecosystem (OCME) Creator Pass & DID across musicvideochannel.ai, musicvideoshow.ai, omarchyrocks.com, ocmeco.org, and cubicube.com — plus a 6-month Creator CubiCube® trial + .link domain.*")
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontCaption
                color: theme.secondaryText
                lineHeight: 1.35
                wrapMode: Text.Wrap
            }
        }
    }

    // Step 1: Enter email
    ColumnLayout {
        visible: !backend.enrollWaiting
        Layout.fillWidth: true
        spacing: Tokens.spaceSm

        SearchField {
            id: emailInput
            Layout.fillWidth: true
            iconName: "send"
            placeholderText: qsTr("you@example.com")
            onAccepted: {
                if (text.trim().length > 0 && !backend.enrollBusy)
                    backend.startEnrollment(text)
            }
        }

        Text {
            visible: backend.enrollError.length > 0
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: backend.enrollError
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontBodySmall
            color: theme.liveColor
            wrapMode: Text.Wrap
        }

        Flow {
            Layout.fillWidth: true
            Layout.topMargin: Tokens.spaceXs
            spacing: Tokens.spaceSm

            ActionButton {
                variant: "primary"
                iconName: "sparkles"
                text: backend.enrollBusy ? qsTr("Sending link...") : qsTr("Send 1-Click Link")
                enabled: emailInput.text.trim().length > 3 && !backend.enrollBusy
                onClicked: backend.startEnrollment(emailInput.text)
            }

            ActionButton {
                variant: "subtle"
                text: qsTr("Skip — Use Channels & Bezz Without Signing In")
                onClicked: root.close()
            }
        }
    }

    // Step 2: Waiting for 1-click magic link (works on desktop OR phone!)
    ColumnLayout {
        visible: backend.enrollWaiting
        Layout.fillWidth: true
        spacing: Tokens.spaceMd

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: waitRow.implicitHeight + 24
            radius: theme.controlRadius > 0 ? theme.controlRadius : 8
            color: theme.accentSoft
            border.width: 1
            border.color: theme.accent

            RowLayout {
                id: waitRow
                anchors.fill: parent
                anchors.margins: 12
                spacing: Tokens.spaceMd

                Icon {
                    name: "refresh"
                    size: 18
                    color: theme.accent
                    RotationAnimator on rotation {
                        from: 0
                        to: 360
                        duration: 1800
                        loops: Animation.Infinite
                        running: backend.enrollWaiting
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Waiting for 1-click email confirmation...")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBody
                        font.weight: Font.DemiBold
                        color: theme.foreground
                    }

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: backend.enrollStatus
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: theme.secondaryText
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: Tokens.spaceSm

            ActionButton {
                variant: "subtle"
                text: qsTr("Use a different email")
                onClicked: {
                    backend.cancelEnrollment()
                    emailInput.focusInput()
                }
            }

            ActionButton {
                variant: "ghost"
                text: qsTr("Cancel")
                onClicked: {
                    backend.cancelEnrollment()
                    root.close()
                }
            }
        }
    }

    Text {
        Layout.fillWidth: true
        text: qsTr("*Presence tier 180-day introductory access; first-year standard .link registration. Powered by Sentinel Authentication.")
        font.family: Tokens.sansFamily
        font.pixelSize: Math.max(10, Tokens.fontCaption - 1)
        color: theme.mutedText
        lineHeight: 1.3
        wrapMode: Text.Wrap
    }
}
