import QtQuick
import QtQuick.Layouts
import OmarchyUI

// Scoped Omarchy OS Agent Permission Grant sheet (mirrors dj-squircle-studio's
// AgentConsentCard): zero API keys, explicit scopes, instant Local-Only or Revoke.
ModalSheet {
    id: root

    title: bezz.consentGranted ? qsTr("Omarchy OS Agent Connected") : qsTr("Connect Bezz to Your Omarchy OS Agent?")
    subtitle: qsTr("Reuses your authenticated OS agent over ACP + local MCP with zero API keys")
    iconName: "shield"
    sheetWidth: 520

    property bool scopeAcp: true
    property bool scopeMcp: true
    property bool scopeTelemetry: true
    property bool scopeSafeWrites: true
    property string selectedMode: "codrive"

    onOpened: {
        bezz.refreshHost()
        if (bezz.consentGranted) {
            selectedMode = bezz.consent.defaultMode || "codrive"
            scopeAcp = Boolean(bezz.consent.scopeOsAgentAcp)
            scopeMcp = Boolean(bezz.consent.scopeExternalMcpRegister)
            scopeTelemetry = Boolean(bezz.consent.scopeLiveTelemetrySpotlight)
            scopeSafeWrites = Boolean(bezz.consent.scopeSafeLocalWrites)
        }
    }

    // Detected host capability pills
    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        PillBadge {
            text: bezz.hostInfo.isOmarchy ? "OMARCHY AGENT OS" : "OS AGENT BRIDGE"
            variant: "accent"
        }

        PillBadge {
            visible: (bezz.hostInfo.defaultAgent || "").length > 0
            text: bezz.hostInfo.defaultAgent || ""
            variant: "mono"
        }

        PillBadge {
            visible: bezz.hostInfo.ytDlpAvailable === true
            text: "yt-dlp"
            variant: "mono"
        }

        PillBadge {
            visible: (bezz.hostInfo.dictationBackend || "").length > 0
            text: bezz.hostInfo.dictationBackend || ""
            variant: "mono"
        }

        Item { Layout.fillWidth: true }
    }

    ToggleRow {
        Layout.fillWidth: true
        title: qsTr("In-app Co-Drive via OS Agent (ACP)")
        description: qsTr("Connect to your Omarchy agent (`agy acp`) using your existing OS subscription")
        checked: root.scopeAcp
        onToggled: function(v) { root.scopeAcp = v }
    }

    ToggleRow {
        Layout.fillWidth: true
        title: qsTr("Register live OmarchyTV MCP server")
        description: qsTr("Registers `omarchytv --mcp-bridge` with a 0600 loopback bearer token")
        checked: root.scopeMcp
        onToggled: function(v) { root.scopeMcp = v }
    }

    ToggleRow {
        Layout.fillWidth: true
        title: qsTr("Live guide & playback awareness")
        description: qsTr("Share active channel and watch history locally with Bezz (instant Take the Wheel)")
        checked: root.scopeTelemetry
        onToggled: function(v) { root.scopeTelemetry = v }
    }

    ToggleRow {
        Layout.fillWidth: true
        title: qsTr("Safe local channel building")
        description: qsTr("Search open connectors, build smart channels, and tune local playback")
        checked: root.scopeSafeWrites
        onToggled: function(v) { root.scopeSafeWrites = v }
    }

    // Startup authority mode selector
    RowLayout {
        Layout.fillWidth: true
        spacing: Tokens.spaceMd

        Text {
            text: qsTr("Startup authority")
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontBodySmall
            color: theme.secondaryText
        }

        Item { Layout.fillWidth: true }

        Rectangle {
            implicitWidth: 240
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
                        readonly property bool active: root.selectedMode === modelData.key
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
                            onClicked: root.selectedMode = modelData.key
                        }
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: Tokens.spaceSm
        spacing: Tokens.spaceSm

        ActionButton {
            visible: bezz.consentGranted
            variant: "danger"
            text: qsTr("Revoke")
            onClicked: {
                bezz.revokeOsAgent()
                root.close()
            }
        }

        ActionButton {
            variant: "ghost"
            text: qsTr("Local curator only")
            onClicked: {
                bezz.setLocalOnly()
                root.close()
            }
        }

        Item { Layout.fillWidth: true }

        ActionButton {
            variant: "primary"
            iconName: "check"
            text: bezz.consentGranted ? qsTr("Update Grant") : qsTr("Connect Agent")
            onClicked: {
                bezz.grantOsAgent(root.selectedMode, root.scopeAcp, root.scopeMcp,
                                  root.scopeTelemetry, root.scopeSafeWrites)
                root.close()
            }
        }
    }
}
