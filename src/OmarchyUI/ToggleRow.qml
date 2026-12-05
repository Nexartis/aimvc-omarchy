import QtQuick
import QtQuick.Layouts

// Editorial settings row with title, muted description, and animated capsule toggle.
Rectangle {
    id: root

    property string title: ""
    property string description: ""
    property bool checked: false

    signal toggled(bool checked)

    implicitHeight: row.implicitHeight + 20
    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
    color: rowHover.containsMouse ? theme.surface2 : "transparent"
    border.width: root.activeFocus ? 1 : 0
    border.color: theme.accent
    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: root.title
    Accessible.checked: root.checked

    Keys.onSpacePressed: function(event) {
        event.accepted = true
        root.toggled(!root.checked)
    }
    Keys.onReturnPressed: function(event) {
        event.accepted = true
        root.toggled(!root.checked)
    }

    Behavior on color {
        ColorAnimation { duration: Tokens.durationMicro }
    }

    MouseArea {
        id: rowHover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggled(!root.checked)
    }

    RowLayout {
        id: row
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: Tokens.spaceMd
        anchors.rightMargin: Tokens.spaceMd
        spacing: Tokens.spaceMd

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Text {
                Layout.fillWidth: true
                text: root.title
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontBody
                font.weight: Font.Medium
                color: theme.foreground
                wrapMode: Text.Wrap
            }

            Text {
                visible: root.description.length > 0
                Layout.fillWidth: true
                text: root.description
                font.family: Tokens.sansFamily
                font.pixelSize: Tokens.fontBodySmall
                color: theme.mutedText
                wrapMode: Text.Wrap
            }
        }

        // Custom smooth capsule switch (zero Material dependency).
        Rectangle {
            implicitWidth: 42
            implicitHeight: 24
            radius: 12
            color: root.checked ? theme.accent : theme.surfaceRaised
            border.width: 1
            border.color: root.checked ? theme.accent : theme.hairlineStrong

            Behavior on color {
                ColorAnimation { duration: Tokens.durationFast }
            }

            Rectangle {
                width: 18
                height: 18
                radius: 9
                y: 3
                x: root.checked ? parent.width - width - 3 : 3
                color: root.checked ? theme.accentForeground : theme.foreground

                Behavior on x {
                    NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic }
                }
            }
        }
    }
}
