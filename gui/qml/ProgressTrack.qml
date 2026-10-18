import QtQuick

Item {
    id: track
    property real value: 0
    property bool busy: false
    property bool reducedMotion: false
    property bool animationActive: true
    property bool darkMode: false
    implicitHeight: 6
    Rectangle { anchors.fill: parent; radius: height / 2; color: track.darkMode ? "#313e53" : "#dce5f2" }
    Rectangle {
        id: fill
        height: parent.height; width: parent.width * Math.max(0, Math.min(100, track.value)) / 100
        radius: height / 2; clip: true
        color: !track.busy && track.value >= 100 ? "#1c9c74" : "#3b78ef"
        Behavior on width { enabled: !track.reducedMotion && track.value > 0; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: track.reducedMotion ? 0 : 180 } }
        Rectangle {
            id: sheen
            width: Math.max(40, fill.width * 0.35); height: parent.height
            visible: track.busy && !track.reducedMotion
            gradient: Gradient {
                orientation: Qt.Horizontal
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 0.5; color: "#70ffffff" }
                GradientStop { position: 1; color: "transparent" }
            }
            NumberAnimation on x {
                from: -sheen.width; to: fill.width; duration: 1500; loops: Animation.Infinite
                running: track.busy && !track.reducedMotion && track.animationActive && fill.width > 0
            }
        }
    }
}
