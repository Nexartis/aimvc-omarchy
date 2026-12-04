import QtQuick
import QtQuick.Layouts
import OmarchyUI

// One-time passwordless aimvc-omarchy Creator Pass & machine enrollment modal.
// Unlocks the hosted 24/7 AI Music Video Channel live stream AND provisions
// an OCME Creator identity + DID usable across musicvideochannel.ai,
// musicvideoshow.ai, ocmeco.org, and cubicube.com.
// Bezz & personal VoD archive features remain 100% local and account-free.
ModalSheet {
    id: root
    objectName: "enrollSheet"

    title: qsTr("Unlock AI Music Video Channel")
    subtitle: qsTr("Free one-time email verification · aimvc-omarchy Creator Pass")
    iconName: "radio"
    sheetWidth: 530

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

    // Ecosystem creator value + local privacy callout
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
                    text: qsTr("Start as a Creator across the Open Commercial Media Ecosystem (OCME)")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    font.weight: Font.DemiBold
                    color: theme.foreground
                    wrapMode: Text.Wrap
                }
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("Verify once to unlock 24/7 1080p streaming on this Omarchy desktop and activate your free OCME Creator identity — one passwordless login across musicvideochannel.ai, musicvideoshow.ai, ocmeco.org, and cubicube.com.")
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontCaption
                color: theme.secondaryText
                lineHeight: 1.35
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("Share your videos with Showrunners (including AI Music Video Show & the upcoming omarchyrocks.link), set up collaborator split sheets, and claim your OCME Creator CubiCube® free for 6 months with a .link domain.*")
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontCaption
                color: theme.foreground
                lineHeight: 1.35
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("Bezz and your personal VoD archive always stay 100% local and account-free.")
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontCaption
                color: theme.mutedText
                lineHeight: 1.3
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
                text: backend.enrollBusy ? qsTr("Sending link...") : qsTr("Send Magic Link")
                enabled: emailInput.text.trim().length > 3 && !backend.enrollBusy
                onClicked: backend.startEnrollment(emailInput.text)
            }

            ActionButton {
                variant: "ghost"
                text: qsTr("Keep browsing local archive")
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
                        text: qsTr("Waiting for magic link click...")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontBody
                        font.weight: Font.DemiBold
                        color: theme.foreground
                    }

                    Text {
                        Layout.fillWidth: true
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
        text: qsTr("*Presence tier 180-day free trial; first-year standard .link registration. Powered by Sentinel Authentication.")
        font.family: Tokens.sansFamily
        font.pixelSize: Math.max(10, Tokens.fontCaption - 1)
        color: theme.mutedText
        lineHeight: 1.3
        wrapMode: Text.Wrap
    }
}
