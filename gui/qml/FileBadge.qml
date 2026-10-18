import QtQuick

Rectangle {
    id: badge
    property string fileName: ""
    property bool darkMode: false
    readonly property string extension: fileName.lastIndexOf(".") > 0 ? fileName.slice(fileName.lastIndexOf(".") + 1).toUpperCase().slice(0, 4) : "FILE"
    readonly property color accent: extension === "PDF" ? (darkMode ? "#ffaaa1" : "#b94648")
                                    : extension === "HUF" ? (darkMode ? "#afaaff" : "#6551ca")
                                    : ["PNG", "JPG", "JPEG", "WEBP"].indexOf(extension) >= 0 ? (darkMode ? "#d6a2ed" : "#8b459f")
                                    : darkMode ? "#74d9cd" : "#147d79"
    implicitWidth: 38; implicitHeight: 42
    radius: 10
    color: Qt.rgba(accent.r, accent.g, accent.b, darkMode ? 0.14 : 0.08)
    border.color: Qt.rgba(accent.r, accent.g, accent.b, 0.17)
    Text { anchors.centerIn: parent; text: badge.extension; color: badge.accent; font.pixelSize: 10; font.weight: Font.Bold }
}
