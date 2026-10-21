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
    HoverHandler { id: hover }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.popup() }
    ToolTip.visible: hover.hovered
    ToolTip.delay: 900
    ToolTip.text: row.inputPath
    RowLayout {
        anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
        MotionButton {
            objectName: "selectButton"
            text: "Select"
            checkable: true
            checked: row.selected
            highlighted: row.selected
            primary: row.selected
            reducedMotion: row.reducedMotion
            onClicked: row.clicked()
            Accessible.name: "Select " + row.name
            Rectangle {
                anchors.fill: parent; anchors.margins: -2
                radius: 12; color: "transparent"
                border.width: row.keyboardCurrent ? 2 : 0
                border.color: "#6a9eff"
            }
        }
        Item {
            objectName: "fileInfo"
            Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.fillHeight: true
            TapHandler {
                acceptedButtons: Qt.LeftButton
                gesturePolicy: TapHandler.DragThreshold
                onTapped: if (tapCount === 1) row.clicked()
                onDoubleTapped: row.openDetails()
            }
            RowLayout {
                anchors.fill: parent; spacing: 12
                FileBadge { fileName: row.name; darkMode: row.darkMode; Layout.preferredWidth: 38; Layout.preferredHeight: 42 }
                ColumnLayout {
                    Layout.fillWidth: true; Layout.minimumWidth: 0; spacing: 5
                    Label { Layout.fillWidth: true; Layout.minimumWidth: 0; text: row.name; elide: Text.ElideMiddle; font.weight: Font.Medium }
                    Label {
                        Layout.fillWidth: true; Layout.minimumWidth: 0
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
                    FullWidthProgressBar {
                        visible: row.state === "Processing"; Layout.fillWidth: true; implicitHeight: 3
                        from: 0; to: 100; value: row.progress; reducedMotion: row.reducedMotion
                        Accessible.name: "Progress for " + row.name
                    }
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
