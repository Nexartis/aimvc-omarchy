import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

// Clean keyboard-first input field with leading icon, shortcut hint, and clear action.
Rectangle {
    id: root

    property alias text: input.text
    property alias placeholderText: input.placeholderText
    property alias activeFocusField: input.activeFocus
    property string iconName: "search"
    property string shortcutHint: ""
    property bool showClear: true

    signal accepted()
    signal editingFinished()

    function focusInput() {
        input.forceActiveFocus()
        input.selectAll()
    }

    function clearFocus() {
        input.focus = false
    }

    implicitHeight: 38
    radius: theme.controlRadius > 0 ? theme.controlRadius : 8
    color: theme.surface2
    border.width: 1
    border.color: input.activeFocus ? theme.accent : theme.hairline

    Behavior on border.color {
        ColorAnimation { duration: Tokens.durationMicro }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Tokens.spaceMd
        anchors.rightMargin: Tokens.spaceSm
        spacing: Tokens.spaceSm

        Icon {
            visible: root.iconName.length > 0
            name: root.iconName
            size: 15
            color: input.activeFocus ? theme.accent : theme.mutedText
        }

        Basic.TextField {
            id: input
            Layout.fillWidth: true
            Layout.fillHeight: true
            font.family: Tokens.sansFamily
            font.pixelSize: Tokens.fontBody
            color: theme.foreground
            placeholderTextColor: theme.mutedText
            selectionColor: theme.accentGlow
            selectedTextColor: theme.foreground
            verticalAlignment: TextInput.AlignVCenter
            background: Item {}
            onAccepted: root.accepted()
            onEditingFinished: root.editingFinished()
        }

        Rectangle {
            visible: root.shortcutHint.length > 0 && input.text.length === 0 && !input.activeFocus
            implicitWidth: kbdText.implicitWidth + 10
            implicitHeight: 20
            radius: 4
            color: theme.surface1
            border.width: 1
            border.color: theme.hairline

            Text {
                id: kbdText
                anchors.centerIn: parent
                text: root.shortcutHint
                font.family: Tokens.monoFamily
                font.pixelSize: 10
                color: theme.mutedText
            }
        }

        IconButton {
            visible: root.showClear && input.text.length > 0
            iconName: "close"
            iconSize: 13
            buttonSize: 24
            circular: true
            onClicked: input.text = ""
        }
    }
}
