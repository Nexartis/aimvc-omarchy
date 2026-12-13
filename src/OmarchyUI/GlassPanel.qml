import QtQuick
import QtQuick.Effects

// Frosted glass surface container with optional live backdrop blur,
// subtle luminous hairline border, and soft top specular edge.
Item {
    id: root

    property Item backdropSource: null
    property real blurAmount: 0.55
    property color fillColor: theme.glassFill
    property color borderColor: theme.glassBorder
    property int cornerRadius: theme.cardRadius > 0 ? theme.cardRadius : 12
    property bool elevated: true

    default property alias content: innerContainer.data

    // Soft ambient shadow & rounded mask behind elevated glass surfaces.
    Rectangle {
        id: shadowSource
        anchors.fill: parent
        radius: root.cornerRadius
        color: "#000000"
        visible: false
        layer.enabled: root.backdropSource !== null && root.cornerRadius > 0
        layer.smooth: true
    }

    MultiEffect {
        anchors.fill: shadowSource
        source: shadowSource
        visible: root.elevated
        shadowEnabled: true
        shadowColor: theme.light ? "#16000000" : "#66000000"
        shadowBlur: 0.9
        shadowVerticalOffset: theme.light ? 6 : 8
        shadowHorizontalOffset: 0
        opacity: theme.light ? 0.55 : 0.75
    }

    Rectangle {
        id: panelClip
        anchors.fill: parent
        radius: root.cornerRadius
        color: root.fillColor
        border.width: 1
        border.color: root.borderColor
        clip: true

        // Optional real-time blurred sampling of the item behind this panel (half-res for 4x GPU savings on HiDPI).
        ShaderEffectSource {
            id: capturedBackdrop
            visible: false
            sourceItem: root.backdropSource
            live: root.visible && root.backdropSource !== null
            recursive: false
            textureSize: Qt.size(Math.max(1, Math.round(root.width * 0.5)), Math.max(1, Math.round(root.height * 0.5)))
            sourceRect: {
                if (!root.backdropSource)
                    return Qt.rect(0, 0, 1, 1)
                // Reference reactive coordinates so sourceRect re-evaluates when drawers/rails slide in.
                const _rx = root.x + root.y + root.backdropSource.x + root.backdropSource.y
                            + (root.parent ? (root.parent.x + root.parent.y) : 0)
                void _rx
                const pt = root.mapToItem(root.backdropSource, 0, 0)
                return Qt.rect(pt.x, pt.y, Math.max(1, root.width), Math.max(1, root.height))
            }
        }

        MultiEffect {
            anchors.fill: parent
            source: capturedBackdrop
            visible: root.backdropSource !== null
            blurEnabled: true
            blur: root.blurAmount
            blurMax: 32
            saturation: 0.15
            maskEnabled: root.cornerRadius > 0
            maskSource: shadowSource
        }

        // Tinted frost wash on top of blurred backdrop for guaranteed legibility.
        Rectangle {
            anchors.fill: parent
            radius: root.cornerRadius
            color: root.fillColor
            border.width: 1
            border.color: root.borderColor
            visible: root.backdropSource !== null
        }

        // Subtle top-edge luminous specular highlight.
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: root.cornerRadius > 0 ? root.cornerRadius * 0.5 : 0
            anchors.rightMargin: root.cornerRadius > 0 ? root.cornerRadius * 0.5 : 0
            height: 1
            color: theme.light ? "#66ffffff" : "#22ffffff"
        }

        Item {
            id: innerContainer
            anchors.fill: parent
        }
    }
}
