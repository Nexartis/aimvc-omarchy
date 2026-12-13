import QtQuick

// Asynchronous, mipmap-filtered dual-buffer image crossfade for flicker-free thumbnails & art.
Item {
    id: root

    property url source: ""
    property int fillMode: Image.PreserveAspectCrop
    property int radius: 0
    property int decodeWidth: 256
    property int decodeHeight: 160
    readonly property bool ready: activeSlot === 0
                                  ? (imgA.status === Image.Ready)
                                  : (imgB.status === Image.Ready)

    property int activeSlot: 0
    clip: true

    onSourceChanged: {
        const s = source ? source.toString() : ""
        if (s.length === 0) {
            imgA.source = ""
            imgB.source = ""
            return
        }
        if (activeSlot === 0) {
            if (imgA.source.toString() === s)
                return
            imgB.source = source
            if (imgB.status === Image.Ready)
                activeSlot = 1
        } else {
            if (imgB.source.toString() === s)
                return
            imgA.source = source
            if (imgA.status === Image.Ready)
                activeSlot = 0
        }
    }

    Image {
        id: imgA
        anchors.fill: parent
        asynchronous: true
        cache: true
        smooth: true
        mipmap: true
        fillMode: root.fillMode
        sourceSize: Qt.size(root.decodeWidth, root.decodeHeight)
        opacity: (root.activeSlot === 0 && status === Image.Ready) ? 1.0 : 0.0
        onStatusChanged: {
            if (status === Image.Ready && source.toString() === root.source.toString())
                root.activeSlot = 0
        }
        Behavior on opacity {
            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
        }
    }

    Image {
        id: imgB
        anchors.fill: parent
        asynchronous: true
        cache: true
        smooth: true
        mipmap: true
        fillMode: root.fillMode
        sourceSize: Qt.size(root.decodeWidth, root.decodeHeight)
        opacity: (root.activeSlot === 1 && status === Image.Ready) ? 1.0 : 0.0
        onStatusChanged: {
            if (status === Image.Ready && source.toString() === root.source.toString())
                root.activeSlot = 1
        }
        Behavior on opacity {
            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
        }
    }
}
