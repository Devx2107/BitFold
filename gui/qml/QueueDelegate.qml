import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3

Item {
    id: row
    required property int index
    required property string jobId
    required property string name
    required property string sizeText
    required property string operation
    required property string status
    required property string state
    required property int progress
    required property bool isActive
    required property var controller
    property bool selected: false
    signal clicked()
    signal openDetails()
    width: 400; height: 58
    Rectangle {
        anchors.fill: parent; radius: 5
        color: row.selected ? Qt.rgba(0.15, 0.38, 0.85, 0.16) : hover.hovered ? Qt.rgba(0.5, 0.5, 0.5, 0.08) : "transparent"
        border.color: row.isActive ? "#2563eb" : "transparent"
        border.width: row.isActive ? 1 : 0
        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: 150 } }
    }
    Rectangle {
        x: 1; width: 3; height: parent.height - 18; anchors.verticalCenter: parent.verticalCenter
        radius: 2; color: "#3b82f6"; opacity: row.isActive ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
    }
    HoverHandler { id: hover }
    TapHandler {
        acceptedButtons: Qt.LeftButton
        gesturePolicy: TapHandler.DragThreshold
        onTapped: function(point) { if (tapCount === 1 && point.position.x > 40) row.clicked() }
        onDoubleTapped: row.openDetails()
    }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.popup() }
    Row {
        anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
        CheckBox {
            anchors.verticalCenter: parent.verticalCenter
            checked: row.selected
            onClicked: row.clicked()
            Accessible.name: "Select " + row.name
        }
        Column {
            width: Math.max(120, parent.width - 300); anchors.verticalCenter: parent.verticalCenter
            Label { width: parent.width; text: row.name; elide: Text.ElideMiddle; font.weight: Font.Medium }
            Label { width: parent.width; text: row.isActive ? "Currently processing" : row.sizeText; elide: Text.ElideRight; opacity: 0.6; font.pixelSize: 12 }
        }
        Label { width: 90; anchors.verticalCenter: parent.verticalCenter; text: row.operation; opacity: 0.75 }
        Item { width: 125; height: parent.height
            Column { anchors.verticalCenter: parent.verticalCenter; width: parent.width; spacing: 3
                Label { text: row.status; color: row.state === "Failed" ? "#c42b1c" : row.state === "Completed" ? "#107c10" : row.state === "Cancelled" ? "#8a6200" : undefined; font.pixelSize: 12 }
                ProgressBar {
                    visible: row.state === "Processing"; value: row.progress / 100; width: parent.width; height: 4
                    Behavior on value { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                }
            }
        }
    }
    Menu {
        id: menu
        MenuItem { text: "Details"; onTriggered: row.openDetails() }
        MenuSeparator { }
        MenuItem { text: "Remove"; enabled: !row.isActive && !row.controller.busy; onTriggered: row.controller.remove([row.jobId]) }
    }
}
