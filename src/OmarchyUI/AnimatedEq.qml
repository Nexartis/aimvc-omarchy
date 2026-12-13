import QtQuick

// 3-bar audio-reactive broadcast equalizer indicator.
// Automatically binds to real AudioMeter band levels when active, falling back
// to subtle synthetic motion when audio frames are unavailable (e.g. preroll/offscreen).
Item {
    id: root

    property bool running: true
    property bool muted: false
    property color barColor: theme.accent
    property real barWidth: 2.5
    property real scaleFactor: 1.0
    property real bassLevel: -1.0
    property real midLevel: -1.0
    property real highLevel: -1.0
    readonly property bool liveAudioDriven: bassLevel >= 0.0 && midLevel >= 0.0 && highLevel >= 0.0

    implicitWidth: eqRow.implicitWidth
    implicitHeight: Math.ceil(17 * scaleFactor)

    Row {
        id: eqRow
        anchors.centerIn: parent
        spacing: Math.max(2, Math.round(2.5 * root.scaleFactor))
        height: root.implicitHeight

        Repeater {
            model: [
                { band: 0, minH: 4.0, maxH: 14.0, restH: 6.5, dur: 370 },
                { band: 1, minH: 5.5, maxH: 16.5, restH: 10.5, dur: 300 },
                { band: 2, minH: 3.5, maxH: 12.5, restH: 6.5, dur: 430 }
            ]

            Rectangle {
                id: eqBar
                required property var modelData
                readonly property real bandValue: modelData.band === 0 ? root.bassLevel
                                                 : (modelData.band === 1 ? root.midLevel : root.highLevel)

                width: root.barWidth
                height: {
                    if (root.muted)
                        return 3.5 * root.scaleFactor
                    if (!root.running)
                        return modelData.restH * root.scaleFactor
                    if (root.liveAudioDriven) {
                        const clamped = Math.max(0.0, Math.min(1.0, bandValue))
                        return (modelData.minH + clamped * (modelData.maxH - modelData.minH)) * root.scaleFactor
                    }
                    return modelData.maxH * root.scaleFactor
                }
                radius: root.barWidth * 0.5
                anchors.verticalCenter: parent.verticalCenter
                color: root.barColor

                Behavior on height {
                    enabled: root.liveAudioDriven || root.muted || !root.running
                    SmoothedAnimation { velocity: 120; duration: 75 }
                }

                SequentialAnimation on height {
                    running: root.visible && root.running && !root.muted && !root.liveAudioDriven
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
