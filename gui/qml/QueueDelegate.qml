import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3
import QtQuick.Layouts

Item {
    id: row
    required property int index
    required property string jobId
    required property string name
    required property string inputPath
    required property string sizeText
    required property string operation
    required property string status
    required property string state
    required property int progress
    required property bool isActive
    required property var controller
    property bool selected: false
    property bool reducedMotion: false
    property bool darkMode: false
    property bool keyboardCurrent: false
    signal clicked()
    signal openDetails()
    width: 400; height: 72
    Rectangle {
        anchors.fill: parent; anchors.topMargin: 3; anchors.bottomMargin: 3; radius: 12
        color: row.selected ? Qt.rgba(0.18, 0.42, 0.88, row.darkMode ? 0.23 : 0.12)
               : hover.hovered ? (row.darkMode ? Qt.rgba(0.6, 0.7, 0.9, 0.07) : Qt.rgba(0.3, 0.5, 0.8, 0.045)) : "transparent"
        border.color: row.isActive || row.keyboardCurrent ? "#5287ef" : row.selected ? Qt.rgba(0.3, 0.5, 0.9, 0.16) : "transparent"
        Behavior on color { ColorAnimation { duration: row.reducedMotion ? 0 : 140; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: row.reducedMotion ? 0 : 140 } }
    }
    Rectangle {
        x: 1; width: 3; height: parent.height - 28; anchors.verticalCenter: parent.verticalCenter
        radius: 2; color: "#5b8df5"; opacity: row.isActive ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: row.reducedMotion ? 0 : 150 } }
    }
    HoverHandler { id: hover }
    TapHandler {
        acceptedButtons: Qt.LeftButton
        gesturePolicy: TapHandler.DragThreshold
        onTapped: function(point) { if (tapCount === 1 && point.position.x > 42) row.clicked() }
        onDoubleTapped: row.openDetails()
    }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.popup() }
    ToolTip.visible: hover.hovered
    ToolTip.delay: 900
    ToolTip.text: row.inputPath
    RowLayout {
        anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
        CheckBox {
            Layout.preferredWidth: 28
            checked: row.selected; onClicked: row.clicked()
            Accessible.name: "Select " + row.name
        }
        FileBadge { fileName: row.name; darkMode: row.darkMode; Layout.preferredWidth: 38; Layout.preferredHeight: 42 }
        ColumnLayout {
            Layout.fillWidth: true; Layout.minimumWidth: 60; spacing: 5
            Label { Layout.fillWidth: true; text: row.name; elide: Text.ElideMiddle; font.weight: Font.Medium }
            Label {
                Layout.fillWidth: true
                text: row.isActive && row.controller.busy
                      ? (row.controller.cancelling ? "Stopping safely…" : row.controller.status.split(" · ")[0])
                      : row.sizeText + (row.width < 660 ? " · " + row.operation : "")
                elide: Text.ElideRight; opacity: 0.6; font.pixelSize: 12
            }
        }
        Label { visible: row.width >= 660; Layout.preferredWidth: 66; text: row.operation; opacity: 0.65; font.pixelSize: 12 }
        ColumnLayout {
            Layout.preferredWidth: 94; Layout.minimumWidth: 94; Layout.maximumWidth: 94; spacing: 5
            StatusPill {
                state: row.state; text: row.state === "Processing" ? row.progress + "%" : row.state === "Completed" ? "Done" : row.state
                darkMode: row.darkMode; reducedMotion: row.reducedMotion
            }
            ProgressTrack {
                visible: row.state === "Processing"; Layout.fillWidth: true; Layout.preferredHeight: 3
                value: row.progress; busy: true; reducedMotion: row.reducedMotion; darkMode: row.darkMode
                animationActive: false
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
