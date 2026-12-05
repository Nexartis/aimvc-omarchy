import QtQuick
import QtQuick.Effects

// Crisp Retina-ready SVG icon tinted on the GPU via MultiEffect.
Item {
    id: root

    property string name: ""
    property int size: 16
    property color color: theme.foreground

    implicitWidth: size
    implicitHeight: size

    Image {
        id: glyph
        anchors.fill: parent
        source: root.name.length > 0
                ? (skin.iconRevision >= 0 ? skin.resolveIconUrl(root.name) : "")
                : ""
        sourceSize.width: root.size * 2
        sourceSize.height: root.size * 2
        fillMode: Image.PreserveAspectFit
        smooth: true
        visible: false
    }

    MultiEffect {
        anchors.fill: glyph
        source: glyph
        visible: root.name.length > 0
        colorization: 1.0
        colorizationColor: root.color
    }
}
