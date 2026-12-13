import QtQuick
import QtQuick.Shapes

// GPU-evaluated (CurveRenderer) broadcast viewfinder corner ticks for CinemaStage.
Item {
    id: root

    property int inset: 12
    property int tickLength: 10
    property color strokeColor: theme.inkTitle
    property real bracketOpacity: 0.70
    property bool pulsing: false

    opacity: bracketOpacity
    Behavior on opacity {
        NumberAnimation { duration: Tokens.durationFast; easing.type: Easing.OutCubic }
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        // Top-left bracket
        ShapePath {
            strokeColor: root.strokeColor
            strokeWidth: 1.25
            fillColor: "transparent"
            startX: root.inset
            startY: root.inset + root.tickLength
            PathLine { x: root.inset; y: root.inset }
            PathLine { x: root.inset + root.tickLength; y: root.inset }
        }

        // Top-right bracket
        ShapePath {
            strokeColor: root.strokeColor
            strokeWidth: 1.25
            fillColor: "transparent"
            startX: root.width - root.inset - root.tickLength
            startY: root.inset
            PathLine { x: root.width - root.inset; y: root.inset }
            PathLine { x: root.width - root.inset; y: root.inset + root.tickLength }
        }

        // Bottom-left bracket
        ShapePath {
            strokeColor: root.strokeColor
            strokeWidth: 1.25
            fillColor: "transparent"
            startX: root.inset
            startY: root.height - root.inset - root.tickLength
            PathLine { x: root.inset; y: root.height - root.inset }
            PathLine { x: root.inset + root.tickLength; y: root.height - root.inset }
        }

        // Bottom-right bracket
        ShapePath {
            strokeColor: root.strokeColor
            strokeWidth: 1.25
            fillColor: "transparent"
            startX: root.width - root.inset - root.tickLength
            startY: root.height - root.inset
            PathLine { x: root.width - root.inset; y: root.height - root.inset }
            PathLine { x: root.width - root.inset; y: root.height - root.inset - root.tickLength }
        }
    }
}
