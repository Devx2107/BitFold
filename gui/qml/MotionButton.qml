import QtQuick
import QtQuick.Templates as T

T.Button {
    id: control
    property bool primary: false
    property bool destructive: false
    property bool reducedMotion: false
    readonly property bool darkMode: palette.window.hsvValue < 0.5
    implicitWidth: Math.max(88, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: 38
    leftPadding: 15; rightPadding: 15; topPadding: 9; bottomPadding: 9
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    font.pixelSize: 13
    font.weight: primary ? Font.DemiBold : Font.Medium
    scale: down && !reducedMotion ? 0.975 : 1
    Behavior on scale { NumberAnimation { duration: control.reducedMotion ? 0 : 100; easing.type: Easing.OutCubic } }
    contentItem: Text {
        text: control.text; font: control.font
        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        color: !control.enabled ? (control.darkMode ? "#748198" : "#8a95a6")
               : control.primary ? "white" : control.destructive ? (control.darkMode ? "#ffaaa1" : "#b42318") : control.palette.text
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: 10
        color: !control.enabled ? (control.darkMode ? "#212a38" : "#edf1f7")
               : control.primary ? (control.down ? "#1d4fb8" : control.hovered ? "#3577ef" : "#2563eb")
               : control.down ? (control.darkMode ? "#35435b" : "#e0e9f7")
               : control.hovered ? (control.darkMode ? "#303d52" : "#eef4ff")
               : control.darkMode ? "#252f40" : Qt.rgba(1, 1, 1, 0.85)
        border.width: control.visualFocus ? 2 : 1
        border.color: control.visualFocus ? "#6a9eff" : control.primary && control.enabled ? "#417af0"
                      : control.darkMode ? "#3a465c" : "#d6dfed"
        Behavior on color { ColorAnimation { duration: control.reducedMotion ? 0 : 130 } }
        Behavior on border.color { ColorAnimation { duration: control.reducedMotion ? 0 : 130 } }
    }
    HoverHandler { cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor }
}
