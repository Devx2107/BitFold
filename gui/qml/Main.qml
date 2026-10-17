import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property var controller
    required property string savedTheme
    width: 1180
    height: 780
    minimumWidth: 800
    minimumHeight: 600
    visible: false
    title: "BitFold"
    property string selectedId: ""
    property var selectedJob: null
    property bool inspectorOpen: width >= 1100
    property var selectedIdsList: []
    property int selectedCount: selectedIdsList.length
    property string themeChoice: "system"
    property bool darkMode: false
    SystemPalette { id: systemPalette }

    function updateTheme() {
        darkMode = themeChoice === "dark" || (themeChoice === "system" && systemPalette.window.hsvValue < 0.5)
    }
    function jobById(id) {
        for (let i = 0; i < controller.queueCount; ++i) {
            const item = controller.queue.get(i)
            if (item.jobId === id) return item
        }
        return null
    }
    function selectJob(id) {
        selectedId = id
        selectedJob = jobById(id)
    }
    function toggleSelection(id) {
        let next = selectedIdsList.slice()
        const item = next.indexOf(id)
        if (item >= 0) next.splice(item, 1); else next.push(id)
        selectedIdsList = next
        selectJob(id)
    }
    function removeSelection() {
        controller.remove(selectedIdsList)
        selectedIdsList = []
        if (selectedId !== "" && selectedIdsList.indexOf(selectedId) < 0) {
            selectedId = ""
            selectedJob = null
        }
    }

    color: darkMode ? "#202020" : "#f5f6f8"
    palette.window: darkMode ? "#202020" : "#f5f6f8"
    palette.windowText: darkMode ? "#f5f5f5" : "#202020"
    palette.base: darkMode ? "#252525" : "#ffffff"
    palette.alternateBase: darkMode ? "#2b2b2b" : "#f3f3f3"
    palette.text: darkMode ? "#f5f5f5" : "#202020"
    palette.button: darkMode ? "#2b2b2b" : "#ffffff"
    palette.buttonText: darkMode ? "#f5f5f5" : "#202020"
    palette.mid: darkMode ? "#484848" : "#dedede"
    palette.accent: "#2563eb"
    palette.highlight: "#2563eb"
    palette.highlightedText: "white"

    Component.onCompleted: {
        themeChoice = savedTheme
        themeBox.currentIndex = savedTheme === "light" ? 1 : savedTheme === "dark" ? 2 : 0
        updateTheme()
        visible = true
    }
    onWidthChanged: if (width >= 1100) inspectorOpen = true

    Connections {
        target: root.controller.queue
        function onModelReset() {
            let valid = []
            for (let i = 0; i < root.selectedIdsList.length; ++i)
                if (root.jobById(root.selectedIdsList[i])) valid.push(root.selectedIdsList[i])
            root.selectedIdsList = valid
            root.selectedJob = root.selectedId === "" ? null : root.jobById(root.selectedId)
            if (!root.selectedJob) root.selectedId = ""
        }
        function onDataChanged() {
            if (root.selectedId !== "") root.selectedJob = root.jobById(root.selectedId)
        }
    }
    Connections {
        target: controller
        function onCloseReady() { root.close() }
    }
    onClosing: function(close) {
        if (controller.busy) {
            close.accepted = false
            controller.requestClose()
        }
    }

    FileDialog {
        id: filesDialog
        title: "Add files to BitFold"
        fileMode: FileDialog.OpenFiles
        onAccepted: controller.addUrls(selectedFiles)
    }
    FolderDialog {
        id: folderDialog
        title: "Save batch outputs to"
        onAccepted: controller.setOutputFolder(selectedFolder.toString())
    }

    header: ToolBar {
        implicitHeight: 64
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 28; anchors.rightMargin: 28; spacing: 14
            Label { text: "BitFold"; font.pixelSize: 25; font.weight: Font.DemiBold }
            Label { text: "Lossless file compression"; opacity: 0.65; Layout.alignment: Qt.AlignVCenter }
            Item { Layout.fillWidth: true }
            Button { text: "Add files"; onClicked: filesDialog.open() }
            ComboBox {
                id: themeBox; Layout.preferredWidth: 115
                model: ["System", "Light", "Dark"]
                onActivated: {
                    const values = ["system", "light", "dark"]
                    root.themeChoice = values[currentIndex]
                    controller.setTheme(root.themeChoice)
                    root.updateTheme()
                }
                ToolTip.visible: hovered; ToolTip.text: "Theme"
            }
        }
    }

    Shortcut { sequence: "Ctrl+O"; onActivated: filesDialog.open() }
    Shortcut { sequence: "Ctrl+Enter"; onActivated: controller.start() }
    Shortcut { sequence: "Alt+C"; onActivated: controller.cancel() }
    Shortcut { sequence: "Delete"; onActivated: if (!controller.busy) root.removeSelection() }
    Shortcut { sequence: "Ctrl+A"; onActivated: {
        let ids = []
        for (let i = 0; i < controller.queueCount; ++i) ids.push(controller.queue.get(i).jobId)
        root.selectedIdsList = ids
    } }
    Shortcut { sequence: "Return"; onActivated: if (root.selectedId !== "" && root.width < 1100) root.inspectorOpen = true }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 24; spacing: 16
        Frame {
            Layout.fillWidth: true
            RowLayout {
                anchors.fill: parent; spacing: 14
                Label { text: "Operation" }
                ComboBox {
                    id: operationBox; model: ["Compress to .huf", "Restore archive", "Auto-detect each file"]
                    currentIndex: controller.operation; enabled: !controller.busy
                    onActivated: controller.operation = currentIndex
                    Layout.preferredWidth: 220
                }
                Label { text: "Output" }
                TextField { text: controller.outputFolder; placeholderText: "Beside each source file"; enabled: !controller.busy; Layout.fillWidth: true; onEditingFinished: controller.outputFolder = text }
                Button { text: "Choose folder"; enabled: !controller.busy; onClicked: folderDialog.open() }
            }
        }

        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 16
            Frame {
                Layout.fillWidth: true; Layout.fillHeight: true
                ColumnLayout {
                    anchors.fill: parent; spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "File queue"; font.pixelSize: 18; font.weight: Font.DemiBold }
                        Label { text: controller.queueCount + " file" + (controller.queueCount === 1 ? "" : "s"); opacity: 0.6 }
                        Item { Layout.fillWidth: true }
                        Button { text: "Remove"; enabled: !controller.busy && root.selectedCount > 0; onClicked: root.removeSelection() }
                        Button { text: "Clear completed"; enabled: !controller.busy; onClicked: controller.clearCompleted() }
                        Button { text: "Details"; visible: root.width < 1100 && root.selectedId !== ""; onClicked: root.inspectorOpen = true }
                    }
                    Label { text: controller.queueCount ? "Select files to inspect their settings and results." : "Drop files here or choose Add files to get started."; opacity: 0.65 }
                    Rectangle { Layout.fillWidth: true; height: 1; color: palette.mid }
                    Item {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        ListView {
                            id: queueView; anchors.fill: parent; clip: true
                            model: controller.queue; boundsBehavior: Flickable.StopAtBounds
                            delegate: QueueDelegate {
                                width: queueView.width
                                controller: root.controller
                                selected: root.selectedIdsList.indexOf(jobId) >= 0
                                onClicked: root.toggleSelection(jobId)
                                onOpenDetails: { root.selectJob(jobId); root.inspectorOpen = true }
                            }
                            ScrollBar.vertical: ScrollBar { }
                        }
                        DropArea {
                            anchors.fill: parent
                            onDropped: function(drop) {
                                if (drop.hasUrls && !controller.busy) {
                                    controller.addUrls(drop.urls)
                                    drop.acceptProposedAction()
                                }
                            }
                        }
                    }
                }
            }
            Inspector {
                Layout.preferredWidth: 320; Layout.fillHeight: true
                visible: root.width >= 1100
                controller: root.controller; job: root.selectedJob
                onCloseRequested: root.inspectorOpen = false
            }
        }
    }

    Popup {
        id: inspectorPopup; modal: true; focus: true; anchors.centerIn: Overlay.overlay
        width: Math.min(root.width - 40, 390); height: Math.min(root.height - 80, 610)
        visible: root.width < 1100 && root.inspectorOpen && root.selectedJob !== null
        onClosed: root.inspectorOpen = false
        Inspector { anchors.fill: parent; controller: root.controller; job: root.selectedJob; showCloseButton: true; onCloseRequested: inspectorPopup.close() }
    }

    footer: ToolBar {
        implicitHeight: 82
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 28; anchors.rightMargin: 28; spacing: 14
            ColumnLayout {
                Layout.fillWidth: true; spacing: 3
                Label { text: controller.activeName !== "" ? controller.activeName : controller.status; elide: Text.ElideRight; Layout.fillWidth: true }
                ProgressBar { from: 0; to: 100; value: controller.overallProgress; Layout.fillWidth: true }
            }
            Label { text: controller.pendingCount + " queued · " + controller.successCount + " complete · " + controller.failedCount + " failed · " + controller.cancelledCount + " cancelled"; opacity: 0.65 }
            Button { text: "Retry unsuccessful"; enabled: !controller.busy && (controller.failedCount > 0 || controller.cancelledCount > 0); onClicked: controller.retryUnsuccessful() }
            Button { text: "Cancel"; enabled: controller.busy; onClicked: controller.cancel() }
            Button { text: "Start batch"; enabled: controller.canStart; highlighted: controller.canStart; onClicked: controller.start() }
        }
    }
}
