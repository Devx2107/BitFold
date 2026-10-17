import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3
import QtQuick.Layouts

Frame {
    id: root
    required property var controller
    property var job: null
    property bool showCloseButton: false
    signal closeRequested()
    padding: 16
    background: Rectangle {
        radius: 20
        color: root.palette.window.hsvValue < 0.5 ? Qt.rgba(0.11, 0.14, 0.20, 0.90) : Qt.rgba(1, 1, 1, 0.82)
        border.width: 1
        border.color: root.palette.window.hsvValue < 0.5 ? Qt.rgba(0.79, 0.85, 1, 0.14) : Qt.rgba(0.22, 0.34, 0.54, 0.14)
        Behavior on color { ColorAnimation { duration: 220 } }
    }

    Item {
        anchors.fill: parent

        RowLayout {
            id: heading
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            Label { text: root.job ? "File details" : "File inspector"; font.pixelSize: 18; font.weight: Font.DemiBold }
            Item { Layout.fillWidth: true }
            ToolButton { text: "Close"; visible: root.showCloseButton; onClicked: root.closeRequested() }
        }

        Label {
            anchors.centerIn: parent
            width: parent.width
            visible: root.job === null
            text: "Select a file from the queue"
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            opacity: 0.75
        }

        Label {
            id: fileName
            anchors.top: heading.bottom
            anchors.topMargin: 12
            anchors.left: parent.left
            anchors.right: parent.right
            visible: root.job !== null
            text: root.job ? root.job.name : ""
            font.weight: Font.Medium
            wrapMode: Text.Wrap
        }

        ScrollView {
            anchors.top: fileName.bottom
            anchors.topMargin: 12
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            visible: root.job !== null
            clip: true

            ColumnLayout {
                width: parent.width
                spacing: 10
                Label { text: "SOURCE"; font.pixelSize: 11; opacity: 0.6 }
                TextArea { text: root.job ? root.job.inputPath : ""; readOnly: true; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true; implicitHeight: 54 }
                Label { text: "OUTPUT"; font.pixelSize: 11; opacity: 0.6 }
                TextField {
                    text: root.job ? root.job.outputPath : ""
                    readOnly: !root.job || !root.job.canEdit
                    Layout.fillWidth: true
                    onEditingFinished: if (root.job) root.controller.setOutput(root.job.jobId, text)
                }
                RowLayout {
                    Button { text: "Copy path"; enabled: root.job !== null; onClicked: if (root.job) root.controller.copyOutputPath(root.job.jobId) }
                    Button { text: "Open folder"; enabled: root.job && root.job.state === "Completed"; onClicked: if (root.job) root.controller.openOutputFolder(root.job.jobId) }
                }
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: palette.mid }
                Label { text: "RESULTS"; font.pixelSize: 11; opacity: 0.6 }
                GridLayout {
                    columns: 2; Layout.fillWidth: true; visible: root.job && root.job.state === "Completed"
                    Label { text: "Original"; opacity: 0.65 }
                    Label { text: Number(root.job ? root.job.originalBytes : 0).toLocaleString() + " bytes"; Layout.alignment: Qt.AlignRight }
                    Label { text: "Archive"; opacity: 0.65 }
                    Label { text: Number(root.job ? root.job.archiveBytes : 0).toLocaleString() + " bytes"; Layout.alignment: Qt.AlignRight }
                    Label { text: root.job && root.job.savings < 0 ? "Size increase" : "Space saved"; opacity: 0.65 }
                    Label {
                        text: Math.abs(root.job ? root.job.savings : 0).toFixed(2) + "%"
                        Layout.alignment: Qt.AlignRight
                        color: root.job && root.job.savings < 0 ? "#c42b1c" : palette.text
                    }
                    Label { text: "Engine time"; opacity: 0.65 }
                    Label { text: (root.job ? root.job.elapsed : 0).toFixed(3) + " s"; Layout.alignment: Qt.AlignRight }
                }
                Label {
                    text: root.job ? root.job.detail : ""
                    visible: root.job && root.job.detail !== ""
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    color: root.job && root.job.state === "Failed" ? "#c42b1c" : palette.text
                }
            }
        }
    }
}
