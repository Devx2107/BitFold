import QtQuick
import QtQuick.Templates as T

T.ProgressBar {
    id: control
    property bool reducedMotion: false
    implicitWidth: 200
    implicitHeight: 6
    padding: 0

    background: Rectangle {
        radius: height / 2
        color: control.palette.window.hsvValue < 0.5 ? "#414957" : "#dce2eb"
    }
    contentItem: Item {
        Rectangle {
            objectName: "progressFill"
            width: control.position * parent.width
            height: parent.height
            radius: height / 2
            color: control.palette.accent
            Behavior on width { enabled: !control.reducedMotion; NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
        }
    }
}
