import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

// Animated frosted-glass modal dialog sheet with pinned header, responsive
// height clamping for Hyprland tiling, and automatic vertical scrolling.
Basic.Popup {
    id: root

    property string title: ""
    property string subtitle: ""
    property string iconName: ""
    property int sheetWidth: 480
    property bool rightToLeft: false

    default property alias body: bodyColumn.data

    readonly property int maxSheetHeight: parent ? Math.max(260, parent.height - 28) : 640
    readonly property int headerBlockHeight: headerRow.implicitHeight + Tokens.spaceLg + Tokens.spaceMd + 1
    readonly property int naturalHeight: headerBlockHeight + bodyColumn.implicitHeight + Tokens.spaceLg * 2

    modal: true
    focus: true
    closePolicy: Basic.Popup.CloseOnEscape | Basic.Popup.CloseOnPressOutside
    anchors.centerIn: parent
    width: Math.min(Tokens.px(sheetWidth), parent ? Math.max(300, parent.width - 28) : sheetWidth)
    height: Math.min(naturalHeight, maxSheetHeight)
    padding: 0

    onOpened: bodyFlick.contentY = 0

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

        // Pinned sheet header
        RowLayout {
            id: headerRow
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
                    textFormat: Text.PlainText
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
                    textFormat: Text.PlainText
                    font.family: Tokens.sansFamily
                    font.pixelSize: Tokens.fontBodySmall
                    color: theme.mutedText
                    wrapMode: Text.Wrap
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

        // Responsive scrollable body container with subtle bottom overflow fade
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Flickable {
                id: bodyFlick
                anchors.fill: parent
                contentWidth: bodyFlick.width
                contentHeight: bodyColumn.implicitHeight + Tokens.spaceLg * 2
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight > height + 2

                Basic.ScrollBar.vertical: Basic.ScrollBar {
                    policy: bodyFlick.contentHeight > bodyFlick.height + 2
                            ? Basic.ScrollBar.AsNeeded : Basic.ScrollBar.AlwaysOff
                }

                ColumnLayout {
                    id: bodyColumn
                    x: Tokens.spaceLg
                    y: Tokens.spaceLg
                    width: Math.max(0, bodyFlick.width - Tokens.spaceLg * 2)
                    spacing: Tokens.spaceMd
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 24
                visible: bodyFlick.contentHeight > bodyFlick.height + 4 && !bodyFlick.atYEnd
                radius: theme.cardRadius > 0 ? theme.cardRadius : 14
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 1.0; color: theme.glassFillStrong }
                }
            }
        }
    }
}
