import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Multi-protocol LAN Casting & Second-Screen ModalSheet (Shortcut: C).
// Supports Google Chromecast, DLNA/UPnP Smart TVs & Roku, Apple AirPlay,
// Kodi, Hyprland HDMI/DP displays, and an opt-in LAN Web Receiver + native QR code.
ModalSheet {
    id: root
    objectName: "castSheet"

    title: qsTr("Cast to another screen")
    subtitle: qsTr("Chromecast · DLNA/UPnP TVs · AirPlay · Kodi · Any Browser QR")
    iconName: "cast"
    sheetWidth: 560

    readonly property bool narrowLayout: root.width < 470

    onOpened: {
        castManager.discoverDevices()
    }

    // Active casting banner & remote transport controls
    Rectangle {
        visible: castManager.casting
        Layout.fillWidth: true
        implicitHeight: activeCastCol.implicitHeight + 20
        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
        color: theme.accentSoft
        border.width: 1
        border.color: theme.accent

        ColumnLayout {
            id: activeCastCol
            anchors.fill: parent
            anchors.margins: 10
            spacing: Tokens.spaceSm

            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                Icon {
                    name: "cast"
                    size: 16
                    color: theme.accent
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: castManager.activeDeviceName
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.DemiBold
                            color: theme.foreground
                            elide: Text.ElideRight
                        }

                        PillBadge {
                            text: castManager.activeState === "paused"
                                  ? qsTr("PAUSED")
                                  : (castManager.activeState === "connecting" ? qsTr("CONNECTING") : qsTr("CASTING"))
                            variant: castManager.activeState === "playing" ? "live" : "accent"
                            pulsing: castManager.activeState === "playing"
                        }
                    }

                    Text {
                        visible: castManager.statusMessage.length > 0
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: castManager.statusMessage
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: theme.secondaryText
                        wrapMode: Text.Wrap
                    }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                ActionButton {
                    visible: castManager.activeProtocol !== "monitor"
                    variant: "subtle"
                    iconName: castManager.activeState === "paused" ? "play" : "pause"
                    text: castManager.activeState === "paused" ? qsTr("Resume") : qsTr("Pause")
                    onClicked: castManager.activeState === "paused" ? castManager.castPlay() : castManager.castPause()
                }

                ActionButton {
                    variant: "danger"
                    iconName: "close"
                    text: qsTr("Stop casting")
                    onClicked: castManager.stopCasting()
                }
            }
        }
    }

    // Section 1: Discovered LAN Devices & Screens
    ColumnLayout {
        Layout.fillWidth: true
        spacing: Tokens.spaceSm

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spaceSm

            Text {
                Layout.fillWidth: true
                text: castManager.discovering
                      ? qsTr("Scanning your local network...")
                      : (castManager.deviceCount > 0
                         ? qsTr("Devices on your network (%1)").arg(castManager.deviceCount)
                         : qsTr("Devices on your network"))
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontBodySmall
                font.weight: Font.DemiBold
                color: theme.secondaryText
                elide: Text.ElideRight
            }

            ActionButton {
                variant: "ghost"
                iconName: "refresh"
                text: castManager.discovering ? qsTr("Scanning...") : qsTr("Scan")
                enabled: !castManager.discovering
                onClicked: castManager.discoverDevices()
            }
        }

        // Empty state when no LAN TVs/Chromecasts/AirPlay targets responded yet
        Rectangle {
            visible: castManager.deviceCount === 0
            Layout.fillWidth: true
            implicitHeight: emptyCol.implicitHeight + 24
            radius: theme.controlRadius > 0 ? theme.controlRadius : 8
            color: theme.surface1
            border.width: 1
            border.color: theme.hairline

            ColumnLayout {
                id: emptyCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 4

                Text {
                    Layout.fillWidth: true
                    text: castManager.discovering
                          ? qsTr("Listening for Chromecast, DLNA/UPnP TVs, AirPlay, Kodi, and external HDMI screens...")
                          : qsTr("No LAN cast receivers found yet")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    font.weight: Font.Medium
                    color: theme.foreground
                    wrapMode: Text.Wrap
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Make sure your TV or receiver is on the same Wi-Fi, or use Throw to Any Screen below to connect any browser instantly.")
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontCaption
                    color: theme.mutedText
                    wrapMode: Text.Wrap
                }
            }
        }

        // Discovered devices list
        ColumnLayout {
            visible: castManager.deviceCount > 0
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: castManager.devices

                Rectangle {
                    required property var modelData
                    readonly property bool isCurrentTarget: castManager.casting && castManager.activeDeviceId === modelData.id

                    Layout.fillWidth: true
                    implicitHeight: devRow.implicitHeight + 16
                    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                    color: isCurrentTarget ? theme.accentSoft : theme.surface1
                    border.width: 1
                    border.color: isCurrentTarget ? theme.accent : theme.hairline

                    RowLayout {
                        id: devRow
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: Tokens.spaceSm

                        PillBadge {
                            text: modelData.badge || "CAST"
                            variant: isCurrentTarget ? "accent" : "mono"
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: modelData.name
                                font.family: Tokens.sansFamily
                                font.pixelSize: Tokens.fontBody
                                font.weight: Font.DemiBold
                                color: theme.foreground
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: {
                                    const parts = []
                                    if (modelData.model && modelData.model.length > 0)
                                        parts.push(modelData.model)
                                    if (modelData.host && modelData.host.length > 0)
                                        parts.push(modelData.host)
                                    if (modelData.requiresAirPlay2Pairing)
                                        parts.push(qsTr("AirPlay 2 · Safari QR ready"))
                                    return parts.join(" · ")
                                }
                                font.family: Tokens.monoFamily
                                font.pixelSize: 10
                                color: theme.mutedText
                                elide: Text.ElideRight
                            }
                        }

                        ActionButton {
                            variant: isCurrentTarget ? "subtle" : "primary"
                            iconName: isCurrentTarget ? "check" : "cast"
                            text: isCurrentTarget ? qsTr("Active") : qsTr("Cast")
                            onClicked: castManager.castToDevice(modelData.id)
                        }
                    }
                }
            }
        }
    }

    // Section 2: Universal "Throw to Any Screen" (Opt-in LAN Web Receiver + Crisp Native QR Code)
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: webCastCol.implicitHeight + 22
        radius: theme.controlRadius > 0 ? theme.controlRadius : 10
        color: theme.surface1
        border.width: 1
        border.color: castManager.relayActive ? theme.accentGlow : theme.hairline

        ColumnLayout {
            id: webCastCol
            anchors.fill: parent
            anchors.margins: 11
            spacing: Tokens.spaceSm

            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                Icon {
                    name: "tv"
                    size: 16
                    color: theme.accent
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Throw to any screen (QR / Browser)")
                            font.family: Tokens.sansFamily
                            font.pixelSize: Tokens.fontBody
                            font.weight: Font.DemiBold
                            color: theme.foreground
                            elide: Text.ElideRight
                        }

                        PillBadge {
                            visible: castManager.relayActive
                            text: castManager.relayClients > 0
                                  ? qsTr("%1 CONNECTED").arg(castManager.relayClients)
                                  : qsTr("READY")
                            variant: castManager.relayClients > 0 ? "live" : "accent"
                            pulsing: castManager.relayClients > 0
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Works on iPhone, iPad, Mac Safari, Android, Smart TV browsers, and tablets — no app install required.")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: theme.secondaryText
                        wrapMode: Text.Wrap
                    }
                }
            }

            // Expanded QR Code + Copy Link view when LAN Web Receiver is active
            GridLayout {
                visible: castManager.relayActive && castManager.qrSize > 0
                Layout.fillWidth: true
                columns: root.narrowLayout ? 1 : 2
                columnSpacing: Tokens.spaceMd
                rowSpacing: Tokens.spaceSm

                // Crisp ISO/IEC 18004 QR Code with white quiet zone
                Rectangle {
                    Layout.alignment: root.narrowLayout ? Qt.AlignHCenter : Qt.AlignTop
                    implicitWidth: 148
                    implicitHeight: 148
                    radius: 8
                    color: "#FFFFFF"
                    border.width: 1
                    border.color: theme.hairline

                    Canvas {
                        id: qrCanvas
                        anchors.fill: parent
                        anchors.margins: 10

                        property int matrixSize: castManager.qrSize
                        property var matrixModules: castManager.qrModules

                        onMatrixSizeChanged: requestPaint()
                        onMatrixModulesChanged: requestPaint()

                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.fillStyle = "#FFFFFF"
                            ctx.fillRect(0, 0, width, height)
                            const n = matrixSize
                            const mods = matrixModules
                            if (n <= 0 || !mods || mods.length !== n * n)
                                return
                            const cell = width / n
                            ctx.fillStyle = "#09090B"
                            for (let y = 0; y < n; ++y) {
                                for (let x = 0; x < n; ++x) {
                                    if (mods[y * n + x]) {
                                        ctx.fillRect(Math.floor(x * cell), Math.floor(y * cell),
                                                     Math.ceil(cell), Math.ceil(cell))
                                    }
                                }
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: Tokens.spaceSm

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Scan with your phone camera or open this private session link on your LAN:")
                        font.family: Tokens.sansFamily
                        font.pixelSize: Tokens.fontCaption
                        color: theme.secondaryText
                        wrapMode: Text.Wrap
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: urlText.implicitHeight + 12
                        radius: 6
                        color: theme.surface2
                        border.width: 1
                        border.color: theme.hairline

                        Text {
                            id: urlText
                            anchors.fill: parent
                            anchors.margins: 6
                            text: castManager.relayUrl
                            font.family: Tokens.monoFamily
                            font.pixelSize: 10
                            color: theme.foreground
                            wrapMode: Text.WrapAnywhere
                        }
                    }

                    Text {
                        visible: castManager.tailscaleUrl.length > 0
                        Layout.fillWidth: true
                        text: qsTr("Tailscale ready: %1").arg(castManager.tailscaleUrl)
                        font.family: Tokens.monoFamily
                        font.pixelSize: 10
                        color: theme.mutedText
                        elide: Text.ElideMiddle
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: Tokens.spaceSm

                        ActionButton {
                            variant: "primary"
                            iconName: "copy"
                            text: qsTr("Copy link")
                            onClicked: castManager.copyRelayUrl()
                        }

                        ActionButton {
                            variant: "ghost"
                            iconName: "close"
                            text: qsTr("Turn off")
                            onClicked: castManager.stopCasting()
                        }
                    }
                }
            }

            // Start button when LAN Web Receiver is not yet active
            Flow {
                visible: !castManager.relayActive
                Layout.fillWidth: true
                spacing: Tokens.spaceSm

                ActionButton {
                    variant: "primary"
                    iconName: "sparkles"
                    text: qsTr("Start LAN Web Receiver & QR")
                    onClicked: castManager.startLanWebCast()
                }
            }
        }
    }

    // Security note & close button
    RowLayout {
        Layout.fillWidth: true
        spacing: Tokens.spaceSm

        Icon {
            name: "shield"
            size: 13
            color: theme.mutedText
        }

        Text {
            Layout.fillWidth: true
            text: castManager.lanIp.length > 0
                  ? qsTr("Opt-in read-only LAN relay (%1) · stops immediately when you close cast").arg(castManager.lanIp)
                  : qsTr("Opt-in read-only LAN relay · stops immediately when you close cast")
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontCaption
            color: theme.mutedText
            wrapMode: Text.Wrap
        }

        ActionButton {
            variant: "ghost"
            text: qsTr("Done")
            onClicked: root.close()
        }
    }
}
