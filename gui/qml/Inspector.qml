import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3
import QtQuick.Layouts

Frame {
    id: root
    required property var controller
    property var job: null
    property bool showCloseButton: false
    property bool reducedMotion: false
    readonly property bool darkMode: palette.window.hsvValue < 0.5
    readonly property string inspectedId: job ? job.jobId : ""
    property bool ready: false
    property real revealOffset: 0
    signal closeRequested()
    Component.onCompleted: ready = true
    onInspectedIdChanged: {
        copyReset.stop()
        if (ready && !reducedMotion) detailsReveal.restart()
    }
    Timer { id: copyReset; interval: 1500 }
    SequentialAnimation {
        id: detailsReveal
        PropertyAction { target: body; property: "opacity"; value: 0.55 }
        ParallelAnimation {
            NumberAnimation { target: body; property: "opacity"; to: 1; duration: 180; easing.type: Easing.OutCubic }
            NumberAnimation { target: root; property: "revealOffset"; from: 5; to: 0; duration: 200; easing.type: Easing.OutCubic }
        }
    }
    function formatSize(value) {
        let size = Math.max(0, Number(value) || 0)
        const units = ["B", "KiB", "MiB", "GiB", "TiB", "PiB"]
        let unit = 0
        while (size >= 1024 && unit < units.length - 1) {
            size /= 1024
            ++unit
        }
        return size.toLocaleString(Qt.locale(), "f", unit === 0 ? 0 : 2) + " " + units[unit]
    }
    function formatTime(value) {
        const seconds = Math.max(0, Number(value) || 0)
        return seconds < 1
            ? Math.round(seconds * 1000).toLocaleString(Qt.locale(), "f", 0) + " ms"
            : seconds.toLocaleString(Qt.locale(), "f", 2) + " s"
    }
    padding: 16
    background: Rectangle {
        radius: 20
        color: root.palette.window.hsvValue < 0.5 ? Qt.rgba(0.11, 0.14, 0.20, 0.90) : Qt.rgba(1, 1, 1, 0.82)
        border.width: 1
        border.color: root.palette.window.hsvValue < 0.5 ? Qt.rgba(0.79, 0.85, 1, 0.14) : Qt.rgba(0.22, 0.34, 0.54, 0.14)
        Behavior on color { ColorAnimation { duration: root.reducedMotion ? 0 : 220 } }
    }

    Item {
        id: body
        anchors.fill: parent
        transform: Translate { y: root.revealOffset }

        RowLayout {
            id: heading
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            Label { text: root.job ? "File details" : "File inspector"; font.pixelSize: 18; font.weight: Font.DemiBold }
            Item { Layout.fillWidth: true }
            ToolButton { text: "Close"; visible: root.showCloseButton; onClicked: root.closeRequested() }
        }

        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width
            visible: root.job === null
            spacing: 12
            FileBadge { fileName: "file"; darkMode: root.darkMode; Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 48; Layout.preferredHeight: 54 }
            Label { text: "Your file, at a glance."; font.weight: Font.DemiBold; Layout.alignment: Qt.AlignHCenter }
            Label { text: "Select a file to view its output path\nand compression results."; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; opacity: 0.6; Layout.fillWidth: true }
        }

        RowLayout {
            id: fileName
            anchors.top: heading.bottom
            anchors.topMargin: 10
            anchors.left: parent.left
            anchors.right: parent.right
            visible: root.job !== null
            spacing: 12
            FileBadge { fileName: root.job ? root.job.name : ""; darkMode: root.darkMode; Layout.preferredWidth: 38; Layout.preferredHeight: 42 }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 6
                Label { text: root.job ? root.job.name : ""; font.weight: Font.Medium; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
                StatusPill { state: root.job ? root.job.state : "Queued"; darkMode: root.darkMode; reducedMotion: root.reducedMotion }
            }
        }

        ScrollView {
            id: scroll
            contentWidth: availableWidth
            anchors.top: fileName.bottom
            anchors.topMargin: 10
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            visible: root.job !== null
            clip: true

            ColumnLayout {
                width: scroll.availableWidth
                spacing: 8
                Label { text: "SOURCE"; font.pixelSize: 11; opacity: 0.6 }
                TextEdit {
                    text: root.job ? root.job.inputPath : ""
                    textFormat: TextEdit.PlainText
                    readOnly: true; selectByMouse: true; wrapMode: TextEdit.WrapAnywhere
                    font: root.font; color: root.palette.text
                    selectionColor: root.palette.highlight
                    selectedTextColor: root.palette.highlightedText
                    Layout.fillWidth: true
                    Layout.minimumHeight: contentHeight
                    Layout.preferredHeight: contentHeight
                    Layout.topMargin: 4; Layout.bottomMargin: 4
                }
                Label { text: "OUTPUT"; font.pixelSize: 11; opacity: 0.6 }
                TextField {
                    objectName: "outputEditor"
                    text: root.job ? root.job.outputPath : ""
                    readOnly: root.controller.busy || !root.job || !root.job.canEdit
                    Layout.fillWidth: true
                    onTextEdited: if (root.job) root.controller.setOutput(root.job.jobId, text)
                }
                RowLayout {
                    MotionButton { text: copyReset.running ? "Copied" : "Copy path"; reducedMotion: root.reducedMotion; enabled: root.job !== null; onClicked: if (root.job) { root.controller.copyOutputPath(root.job.jobId); copyReset.restart() } }
                    MotionButton { text: "Open folder"; reducedMotion: root.reducedMotion; enabled: root.job && root.job.state === "Completed"; onClicked: if (root.job) root.controller.openOutputFolder(root.job.jobId) }
                }
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: palette.mid }
                Label {
                    text: root.job && root.job.operation === "Restore" ? "Restoration result" : "Compression result"
                    font.pixelSize: 14; font.weight: Font.DemiBold
                    visible: root.job && root.job.state === "Completed"
                }
                GridLayout {
                    columns: 2; columnSpacing: 16; rowSpacing: 10
                    Layout.fillWidth: true; visible: root.job && root.job.state === "Completed"
                    Label { text: "Original size"; opacity: 0.65; Layout.fillWidth: true }
                    Label {
                        objectName: "originalSizeLabel"
                        text: root.formatSize(root.job ? root.job.originalBytes : 0)
                        Layout.alignment: Qt.AlignRight; font.weight: Font.DemiBold
                        ToolTip.visible: originalHover.hovered
                        ToolTip.text: Number(root.job ? root.job.originalBytes : 0).toLocaleString(Qt.locale(), "f", 0) + " bytes"
                        HoverHandler { id: originalHover }
                    }
                    Label { text: "Compressed size"; opacity: 0.65 }
                    Label {
                        objectName: "archiveSizeLabel"
                        text: root.formatSize(root.job ? root.job.archiveBytes : 0)
                        Layout.alignment: Qt.AlignRight; font.weight: Font.DemiBold
                        ToolTip.visible: archiveHover.hovered
                        ToolTip.text: Number(root.job ? root.job.archiveBytes : 0).toLocaleString(Qt.locale(), "f", 0) + " bytes"
                        HoverHandler { id: archiveHover }
                    }
                    Label { text: root.job && root.job.savings < 0 ? "Size increase" : "Space saved"; opacity: 0.65 }
                    Label {
                        objectName: "savingsLabel"
                        text: root.job && root.job.originalBytes > 0 ? Math.abs(root.job.savings).toFixed(2) + "%" : "N/A"
                        Layout.alignment: Qt.AlignRight; font.weight: Font.DemiBold
                        color: root.job && root.job.savings < 0 ? (palette.window.hsvValue < 0.5 ? "#ff998e" : "#b42318") : root.job && root.job.savings > 0 ? (palette.window.hsvValue < 0.5 ? "#78d69b" : "#16713b") : palette.text
                    }
                    Label { text: "Time taken"; opacity: 0.65 }
                    Label { text: root.formatTime(root.job ? root.job.elapsed : 0); Layout.alignment: Qt.AlignRight; font.weight: Font.DemiBold }
                }
                Label {
                    text: root.job ? root.job.detail : ""
                    visible: root.job && root.job.state !== "Completed" && root.job.detail !== ""
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    color: root.job && root.job.state === "Failed" ? (palette.window.hsvValue < 0.5 ? "#ff998e" : "#b42318") : palette.text
                }
            }
        }
    }
}
