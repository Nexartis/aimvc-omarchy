import QtQuick

// Multi-stop smooth gradient scrim inspired by Omarchy shell's EdgeMist.qml.
// Keeps floating HUD text and controls legible over any video brightness
// without harsh opaque toolbars.
Rectangle {
    id: root

    property color tint: "#000000"
    property string edge: "bottom" // "top", "bottom", "left", "right"
    property real maxOpacity: 0.72

    readonly property bool vertical: edge === "left" || edge === "right"
    readonly property bool near: edge === "top" || edge === "left"

    function stopColor(weight) {
        return Qt.rgba(tint.r, tint.g, tint.b, weight * maxOpacity)
    }

    gradient: Gradient {
        orientation: root.vertical ? Gradient.Horizontal : Gradient.Vertical
        GradientStop { position: 0.00; color: root.stopColor(root.near ? 1.00 : 0.00) }
        GradientStop { position: 0.16; color: root.stopColor(root.near ? 0.92 : 0.03) }
        GradientStop { position: 0.34; color: root.stopColor(root.near ? 0.74 : 0.14) }
        GradientStop { position: 0.52; color: root.stopColor(root.near ? 0.48 : 0.34) }
        GradientStop { position: 0.72; color: root.stopColor(root.near ? 0.20 : 0.66) }
        GradientStop { position: 0.88; color: root.stopColor(root.near ? 0.05 : 0.90) }
        GradientStop { position: 1.00; color: root.stopColor(root.near ? 0.00 : 1.00) }
    }
}
