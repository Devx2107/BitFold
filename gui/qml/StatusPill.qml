import QtQuick

Rectangle {
    id: pill
    property string state: "Queued"
    property string text: state === "Completed" ? "Done" : state
    property bool darkMode: false
    property bool reducedMotion: false
    readonly property color accent: state === "Failed" ? (darkMode ? "#ffaaa1" : "#b42318")
                                    : state === "Completed" ? (darkMode ? "#83dcb1" : "#16734a")
                                    : state === "Cancelled" ? (darkMode ? "#e4ca85" : "#83641d")
                                    : state === "Processing" ? (darkMode ? "#98bbff" : "#255ec3")
                                    : darkMode ? "#b0bdd1" : "#596b83"
    implicitWidth: caption.implicitWidth + 31; implicitHeight: 25
    radius: height / 2
    color: Qt.rgba(accent.r, accent.g, accent.b, 0.10)
    border.color: Qt.rgba(accent.r, accent.g, accent.b, 0.15)
    Rectangle { width: 5; height: 5; radius: 3; x: 10; anchors.verticalCenter: parent.verticalCenter; color: pill.accent }
    Text { id: caption; x: 21; anchors.verticalCenter: parent.verticalCenter; text: pill.text; color: pill.accent; font.pixelSize: 11; font.weight: Font.Medium }
    Behavior on color { ColorAnimation { duration: pill.reducedMotion ? 0 : 160 } }
}
