import QtQuick

// Reusable 3-bar Teenage Engineering VJ equalizer indicator used by Bezz & pre-roll chyrons.
Item {
    id: root

    property bool running: true
    property bool muted: false
    property color barColor: theme.accent
    property real barWidth: 2.5
    property real scaleFactor: 1.0

    implicitWidth: eqRow.implicitWidth
    implicitHeight: Math.ceil(17 * scaleFactor)

    Row {
        id: eqRow
        anchors.centerIn: parent
        spacing: Math.max(2, Math.round(2.5 * root.scaleFactor))
        height: root.implicitHeight

        Repeater {
            model: [
                { minH: 4.5, maxH: 13.5, restH: 7.0, dur: 370 },
                { minH: 6.5, maxH: 16.5, restH: 11.0, dur: 300 },
                { minH: 4.0, maxH: 12.0, restH: 7.0, dur: 430 }
            ]

            Rectangle {
                required property var modelData
                width: root.barWidth
                height: (root.muted ? 4.0 : (root.running ? modelData.maxH : modelData.restH)) * root.scaleFactor
                radius: root.barWidth * 0.5
                anchors.verticalCenter: parent.verticalCenter
                color: root.barColor

                SequentialAnimation on height {
                    running: root.visible && root.running && !root.muted
                    loops: Animation.Infinite
                    NumberAnimation {
                        from: modelData.minH * root.scaleFactor
                        to: modelData.maxH * root.scaleFactor
                        duration: modelData.dur
                        easing.type: Easing.InOutSine
                    }
                    NumberAnimation {
                        from: modelData.maxH * root.scaleFactor
                        to: modelData.minH * root.scaleFactor
                        duration: modelData.dur
                        easing.type: Easing.InOutSine
                    }
                }
            }
        }
    }
}
