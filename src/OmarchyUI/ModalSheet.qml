import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

// Animated frosted-glass modal dialog sheet with consistent header and scrim.
Basic.Popup {
    id: root

    property string title: ""
    property string subtitle: ""
    property string iconName: ""
    property int sheetWidth: 480
    property bool rightToLeft: false

    default property alias body: bodyColumn.data

    modal: true
    focus: true
    closePolicy: Basic.Popup.CloseOnEscape | Basic.Popup.CloseOnPressOutside
    anchors.centerIn: parent
    width: Math.min(sheetWidth, parent ? parent.width - 40 : sheetWidth)
    padding: 0

    Basic.Overlay.modal: Rectangle {
        color: theme.light ? "#48000000" : "#80000000"
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Tokens.durationFast; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: Tokens.durationNormal; easing.type: Easing.OutQuint }
        }
    }

    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Tokens.durationMicro; easing.type: Easing.InCubic }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: Tokens.durationMicro; easing.type: Easing.InCubic }
        }
    }

    background: GlassPanel {
        fillColor: theme.glassFillStrong
        borderColor: theme.glassBorder
        cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 14
    }

    contentItem: ColumnLayout {
        spacing: 0
        LayoutMirroring.enabled: root.rightToLeft
        LayoutMirroring.childrenInherit: true

        // Sheet header
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Tokens.spaceLg
            Layout.bottomMargin: Tokens.spaceMd
            spacing: Tokens.spaceMd

            Rectangle {
                visible: root.iconName.length > 0
                implicitWidth: 34
                implicitHeight: 34
                radius: theme.controlRadius > 0 ? theme.controlRadius : 8
                color: theme.accentSoft
                border.width: 1
                border.color: theme.accentGlow

                Icon {
                    anchors.centerIn: parent
                    name: root.iconName
                    size: 17
                    color: theme.accent
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Text {
                    Layout.fillWidth: true
                    text: root.title
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontTitle
                    font.weight: Font.DemiBold
                    color: theme.foreground
                    elide: Text.ElideRight
                }

                Text {
                    visible: root.subtitle.length > 0
                    Layout.fillWidth: true
                    text: root.subtitle
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    color: theme.mutedText
                    elide: Text.ElideRight
                }
            }

            IconButton {
                iconName: "close"
                iconSize: 15
                buttonSize: 30
                circular: true
                onClicked: root.close()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: theme.hairline
        }

        ColumnLayout {
            id: bodyColumn
            Layout.fillWidth: true
            Layout.margins: Tokens.spaceLg
            spacing: Tokens.spaceMd
        }
    }
}
