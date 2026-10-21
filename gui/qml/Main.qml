import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3
import QtQuick.Dialogs
import QtQuick.Layouts
import QtCore

ApplicationWindow {
    id: root
    required property var controller
    required property string savedTheme
    width: 1180
    height: 780
    minimumWidth: 800
    minimumHeight: 600
    visible: false
    title: "BitFold Installer"
    property string selectedId: ""
    property var selectedJob: null
    property bool splitReady: false
    property var selectedIdsList: []
    property int selectedCount: selectedIdsList.length
    property string themeChoice: "system"
    property bool darkMode: false
    property int elapsedSeconds: 0
    property string folderDraft: ""
    property bool folderDraftDirty: false
    readonly property bool motionActive: !reducedMotion && visible && visibility !== Window.Minimized
                                        && Qt.application.state === Qt.ApplicationActive
    readonly property bool textEditing: activeFocusItem !== null && typeof activeFocusItem.selectAll === "function"
    property alias reducedMotion: preferences.reducedMotion
    Settings {
        id: preferences
        property bool reducedMotion: false
        property real inspectorWidth: 320
        property real inspectorRatio: -1
    }
    SystemPalette { id: systemPalette }

    function updateTheme() {
        darkMode = themeChoice === "dark" || (themeChoice === "system" && systemPalette.window.hsvValue < 0.5)
    }
    function resizeInspector(width) {
        const span = Math.max(0, workspace.width - 16)
        const requested = Math.max(0, Math.min(width, span))
        inlineInspector.SplitView.preferredWidth = requested
        preferences.inspectorWidth = requested
        if (span > 0) preferences.inspectorRatio = requested / span
    }
    function rememberSplit() {
        if (!splitReady || workspace.width <= 16) return
        preferences.inspectorWidth = inlineInspector.width
        preferences.inspectorRatio = Math.max(0, Math.min(1, inlineInspector.width / (workspace.width - 16)))
    }
    function restoreSplit() {
        if (!splitReady || workspace.resizing) return
        const span = Math.max(0, workspace.width - 16)
        inlineInspector.SplitView.preferredWidth = preferences.inspectorRatio >= 0
            ? Math.max(0, Math.min(1, preferences.inspectorRatio)) * span
            : Math.max(0, Math.min(preferences.inspectorWidth, span))
    }
    function revealInspector() {
        if (inlineInspector.width < 240) resizeInspector(320)
    }
    function jobById(id) {
        const item = controller.queue.getById(id)
        return item.jobId ? item : null
    }
    function startBatch() {
        // Keyboard activation must commit the output-folder draft too.
        controller.startWithOutputFolder(outputFolderField.text)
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
    function selectAll() {
        let ids = []
        for (let i = 0; i < controller.queueCount; ++i)
            ids.push(controller.queue.get(i).jobId)
        selectedIdsList = ids
    }
    function removeSelection() {
        controller.remove(selectedIdsList)
        selectedIdsList = []
        reconcileSelection()
    }
    function reconcileSelection() {
        let valid = []
        for (let i = 0; i < selectedIdsList.length; ++i)
            if (jobById(selectedIdsList[i])) valid.push(selectedIdsList[i])
        selectedIdsList = valid
        selectedJob = selectedId === "" ? null : jobById(selectedId)
        if (!selectedJob) selectedId = ""
    }
    Connections {
        target: systemPalette
        function onPaletteChanged() { if (root.themeChoice === "system") root.updateTheme() }
    }

    color: darkMode ? "#202020" : "#f5f6f8"
    palette.window: darkMode ? "#202020" : "#f5f6f8"
    palette.windowText: darkMode ? "#f5f5f5" : "#202020"
    palette.base: darkMode ? "#252525" : "#ffffff"
    palette.alternateBase: darkMode ? "#2b2b2b" : "#f3f3f3"
    palette.text: darkMode ? "#f5f5f5" : "#202020"
    palette.placeholderText: darkMode ? "#a4afc0" : "#596579"
    palette.button: darkMode ? "#2b2b2b" : "#ffffff"
    palette.buttonText: darkMode ? "#f5f5f5" : "#202020"
    palette.mid: darkMode ? "#484848" : "#dedede"
    palette.accent: "#2563eb"
    palette.highlight: "#2563eb"
    palette.highlightedText: "white"
    palette.disabled.buttonText: darkMode ? "#7f8b9e" : "#8991a0"
    palette.disabled.text: darkMode ? "#7f8b9e" : "#8991a0"

    background: Rectangle {
        objectName: "windowBackground"
        color: root.color
    }

    Component.onCompleted: {
        themeChoice = savedTheme
        controller.setTheme(themeChoice)
        themeBox.currentIndex = savedTheme === "light" ? 1 : savedTheme === "dark" ? 2 : 0
        updateTheme()
    }

    Connections {
        target: root.controller.queue
        function onModelReset() { root.reconcileSelection() }
        function onRowsRemoved() { root.reconcileSelection() }
        function onDataChanged() {
            if (root.selectedId !== "") root.selectedJob = root.jobById(root.selectedId)
        }
    }
    Connections {
        target: controller
        function onCloseReady() { root.close() }
        function onBusyChanged() {
            if (controller.busy) root.elapsedSeconds = 0
            else if (root.folderDraftDirty && root.folderDraft === controller.outputFolder) root.folderDraftDirty = false
        }
    }
    Timer { interval: 1000; running: controller.busy; repeat: true; onTriggered: root.elapsedSeconds++ }
    onClosing: function(close) {
        if (controller.busy) {
            close.accepted = false
            controller.requestClose()
        }
    }

    FileDialog {
        id: filesDialog
        objectName: "filesDialog"
        title: "Add files to BitFold Installer"
        fileMode: FileDialog.OpenFiles
        onAccepted: controller.addUrls(selectedFiles)
    }
    FolderDialog {
        id: folderDialog
        title: "Save batch outputs to"
        onAccepted: { root.folderDraftDirty = false; controller.setOutputFolder(selectedFolder.toString()) }
    }

    header: ToolBar {
        implicitHeight: 76
        background: Rectangle {
            color: root.darkMode ? Qt.rgba(0.10, 0.12, 0.17, 0.78) : Qt.rgba(1, 1, 1, 0.64)
            border.width: 1
            border.color: root.darkMode ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(0.22, 0.34, 0.54, 0.08)
            Behavior on color { ColorAnimation { duration: root.reducedMotion ? 0 : 220 } }
        }
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 28; anchors.rightMargin: 28; spacing: 14
            Image { source: Qt.resolvedUrl("../../resources/bitfold.png"); Layout.preferredWidth: 34; Layout.preferredHeight: 34; smooth: true; mipmap: true }
            Label { text: "BitFold Installer"; font.pixelSize: 25; font.weight: Font.DemiBold }
            Label { text: "Lossless file compression"; visible: root.width >= 1050; opacity: 0.65; Layout.alignment: Qt.AlignVCenter }
            Item { Layout.fillWidth: true }
            MotionButton {
                text: "Add files"
                reducedMotion: root.reducedMotion
                enabled: !controller.busy
                onClicked: filesDialog.open()
            }
            ComboBox {
                id: themeBox; objectName: "themeBox"; Layout.preferredWidth: 115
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

    Shortcut { sequence: "Ctrl+O"; enabled: !controller.busy; onActivated: filesDialog.open() }
    Shortcut { sequences: ["Ctrl+Return", "Ctrl+Enter"]; enabled: controller.canStart; onActivated: root.startBatch() }
    Shortcut { sequence: "Alt+C"; onActivated: controller.cancel() }
    Shortcut { sequence: "Delete"; enabled: !root.textEditing && !controller.busy; onActivated: root.removeSelection() }
    Shortcut { sequence: "Ctrl+A"; enabled: !root.textEditing; onActivated: root.selectAll() }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 24; spacing: 16
        Frame {
            Layout.fillWidth: true
            background: Rectangle {
                radius: 16
                color: root.darkMode ? Qt.rgba(0.12, 0.15, 0.21, 0.76) : Qt.rgba(1, 1, 1, 0.62)
                border.width: 1
                border.color: root.darkMode ? Qt.rgba(0.79, 0.85, 1, 0.12) : Qt.rgba(0.22, 0.34, 0.54, 0.12)
                Behavior on color { ColorAnimation { duration: root.reducedMotion ? 0 : 220 } }
            }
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
                TextField {
                    id: outputFolderField; objectName: "outputFolderField"
                    text: root.folderDraftDirty ? root.folderDraft : controller.outputFolder
                    placeholderText: "Beside each source file"; enabled: !controller.busy
                    Layout.fillWidth: true; Layout.minimumWidth: 80
                    onTextEdited: { root.folderDraft = text; root.folderDraftDirty = true }
                }
                MotionButton { text: "Choose folder"; reducedMotion: root.reducedMotion; enabled: !controller.busy; onClicked: folderDialog.open() }
            }
        }

        SplitView {
            id: workspace
            objectName: "workspaceSplit"
            Layout.fillWidth: true; Layout.fillHeight: true
            orientation: Qt.Horizontal
            Component.onCompleted: { root.splitReady = true; root.restoreSplit() }
            onWidthChanged: root.restoreSplit()
            onResizingChanged: if (!resizing) root.rememberSplit()
            handle: Rectangle {
                id: divider
                objectName: "workspaceDivider"
                implicitWidth: 16
                color: "transparent"
                activeFocusOnTab: true
                Accessible.role: Accessible.Separator
                Accessible.name: "Resize file details"
                HoverHandler { id: dividerHover; cursorShape: Qt.SplitHCursor }
                ToolTip.visible: SplitHandle.hovered
                ToolTip.delay: 700
                ToolTip.text: "Drag to either edge to collapse a panel. Double-click or Home to reset."
                // SplitView owns the pointer grab; observe its handle instead of
                // intercepting mouse events, so resetting never interferes with dragging.
                property bool handlePressed: SplitHandle.pressed
                property real pressX: 0
                property real pressY: 0
                property real pressedAt: 0
                property bool dragged: false
                property real lastClickAt: 0
                property real lastClickX: 0
                property real lastClickY: 0
                onXChanged: if (handlePressed && Math.abs(x - pressX) > Qt.styleHints.startDragDistance) dragged = true
                onHandlePressedChanged: {
                    if (handlePressed) {
                        pressX = x
                        pressY = dividerHover.point.position.y
                        pressedAt = Date.now()
                        dragged = false
                    } else if (dragged || Date.now() - pressedAt > Qt.styleHints.mousePressAndHoldInterval) {
                        lastClickAt = 0
                    } else {
                        const now = Date.now()
                        if (lastClickAt > 0 && now - lastClickAt <= Qt.styleHints.mouseDoubleClickInterval
                                && Math.abs(x - lastClickX) <= Qt.styleHints.startDragDistance
                                && Math.abs(pressY - lastClickY) <= Qt.styleHints.startDragDistance) {
                            lastClickAt = 0
                            Qt.callLater(function() { root.resizeInspector(320) })
                        } else {
                            lastClickAt = now
                            lastClickX = x
                            lastClickY = pressY
                        }
                    }
                }
                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Left) root.resizeInspector(inlineInspector.width + 24)
                    else if (event.key === Qt.Key_Right) root.resizeInspector(inlineInspector.width - 24)
                    else if (event.key === Qt.Key_Home) root.resizeInspector(320)
                    else return
                    event.accepted = true
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: divider.SplitHandle.pressed || divider.activeFocus ? 4 : 3
                    height: 52; radius: 2
                    color: divider.SplitHandle.hovered || divider.SplitHandle.pressed || divider.activeFocus
                           ? "#2563eb" : root.darkMode ? "#64748b" : "#b2bfd2"
                    Behavior on color { ColorAnimation { duration: root.reducedMotion ? 0 : 140 } }
                }
            }
            Frame {
                objectName: "queuePanel"
                SplitView.fillWidth: true; SplitView.minimumWidth: 0
                clip: true
                background: Rectangle {
                    radius: 20
                    color: root.darkMode ? Qt.rgba(0.11, 0.14, 0.20, 0.80) : Qt.rgba(1, 1, 1, 0.68)
                    border.width: 1
                    border.color: root.darkMode ? Qt.rgba(0.79, 0.85, 1, 0.13) : Qt.rgba(0.22, 0.34, 0.54, 0.13)
                    Behavior on color { ColorAnimation { duration: root.reducedMotion ? 0 : 220 } }
                }
                ColumnLayout {
                    anchors.fill: parent; spacing: 10
                    Flickable {
                        id: queueActions
                        Layout.fillWidth: true
                        Layout.preferredHeight: queueHeader.implicitHeight + 12
                        contentWidth: queueHeader.implicitWidth
                        contentHeight: queueHeader.implicitHeight
                        flickableDirection: Flickable.HorizontalFlick
                        boundsBehavior: Flickable.StopAtBounds
                        clip: true
                        ScrollBar.horizontal: ScrollBar { }
                        RowLayout {
                            id: queueHeader
                            width: Math.max(queueActions.width, implicitWidth)
                            Label { text: "File queue"; font.pixelSize: 18; font.weight: Font.DemiBold }
                            Label { text: controller.queueCount + " file" + (controller.queueCount === 1 ? "" : "s"); opacity: 0.6 }
                            Item { Layout.fillWidth: true }
                            MotionButton { objectName: "selectAllButton"; text: "Select All"; reducedMotion: root.reducedMotion; enabled: root.selectedCount < controller.queueCount; onClicked: root.selectAll() }
                            MotionButton { text: "Remove"; reducedMotion: root.reducedMotion; destructive: true; enabled: !controller.busy && root.selectedCount > 0; onClicked: root.removeSelection() }
                            MotionButton { text: "Clear completed"; reducedMotion: root.reducedMotion; enabled: !controller.busy && controller.successCount > 0; onClicked: controller.clearCompleted() }
                            MotionButton { text: "Details"; reducedMotion: root.reducedMotion; visible: inlineInspector.width < 240 && root.selectedId !== ""; onClicked: root.revealInspector() }
                        }
                    }
                    Label { text: controller.queueCount ? (root.selectedCount ? root.selectedCount + " selected · Select a file to inspect its results." : "Select a file to inspect its settings and results.") : "Compress and restore files on your device."; opacity: 0.65; Layout.fillWidth: true; elide: Text.ElideRight }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: palette.mid }
                    Item {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        ListView {
                            id: queueView; objectName: "queueView"; anchors.fill: parent; clip: true
                            model: controller.queue; boundsBehavior: Flickable.StopAtBounds
                            contentWidth: Math.max(width, 340)
                            flickableDirection: Flickable.AutoFlickDirection
                            activeFocusOnTab: true
                            Keys.onPressed: function(event) {
                                if (!count) return
                                if (currentIndex < 0) currentIndex = 0
                                if (event.key === Qt.Key_Down) currentIndex = Math.min(count - 1, currentIndex + 1)
                                else if (event.key === Qt.Key_Up) currentIndex = Math.max(0, currentIndex - 1)
                                else if (event.key === Qt.Key_Space) root.toggleSelection(controller.queue.get(currentIndex).jobId)
                                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) root.revealInspector()
                                else return
                                root.selectJob(controller.queue.get(currentIndex).jobId)
                                positionViewAtIndex(currentIndex, ListView.Contain)
                                event.accepted = true
                            }
                            add: Transition {
                                ParallelAnimation {
                                    NumberAnimation { property: "opacity"; from: 0; duration: root.reducedMotion ? 0 : 170; easing.type: Easing.OutCubic }
                                }
                            }
                            displaced: Transition {
                                NumberAnimation { properties: "x,y"; duration: root.reducedMotion ? 0 : 150; easing.type: Easing.OutCubic }
                            }
                            remove: Transition {
                                NumberAnimation { property: "opacity"; to: 0; duration: root.reducedMotion ? 0 : 140 }
                            }
                            delegate: QueueDelegate {
                                width: queueView.contentWidth
                                controller: root.controller
                                reducedMotion: root.reducedMotion
                                darkMode: root.darkMode
                                keyboardCurrent: queueView.activeFocus && queueView.currentIndex === index
                                selected: root.selectedIdsList.indexOf(jobId) >= 0
                                onClicked: { queueView.currentIndex = index; root.toggleSelection(jobId) }
                                onOpenDetails: { queueView.currentIndex = index; root.selectJob(jobId); root.revealInspector() }
                            }
                            ScrollBar.vertical: ScrollBar { }
                            ScrollBar.horizontal: ScrollBar { }
                        }
                        ColumnLayout {
                            objectName: "queueEmptyState"
                            anchors.centerIn: parent
                            width: Math.max(0, Math.min(parent.width - 40, 360))
                            visible: controller.queueCount === 0
                            spacing: 14
                            FileBadge { visible: queueView.height >= 240; fileName: "files.huf"; darkMode: root.darkMode; Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 58; Layout.preferredHeight: 64 }
                            Label { text: "Drop files to begin."; font.pixelSize: 22; font.weight: Font.DemiBold; Layout.alignment: Qt.AlignHCenter }
                            Label { text: "Add PDFs, images, documents, or .huf archives.\nYour files stay on your device."; opacity: 0.65; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; Layout.fillWidth: true }
                            MotionButton { text: "Add files"; primary: true; reducedMotion: root.reducedMotion; enabled: !controller.busy; Layout.alignment: Qt.AlignHCenter; onClicked: filesDialog.open() }
                            Label { visible: queueView.height >= 210; text: "Ctrl+O to browse · Ctrl+Enter to start"; opacity: 0.5; font.pixelSize: 11; Layout.alignment: Qt.AlignHCenter }
                        }
                        DropArea {
                            id: queueDropArea
                            objectName: "queueDropArea"
                            anchors.fill: parent
                            onEntered: function(drag) { drag.accepted = drag.hasUrls && !controller.busy }
                            onDropped: function(drop) {
                                if (drop.hasUrls && !controller.busy) {
                                    controller.addUrls(drop.urls)
                                    drop.acceptProposedAction()
                                }
                            }
                        }
                        Rectangle {
                            anchors.fill: parent
                            visible: queueDropArea.containsDrag
                            radius: 12
                            color: root.darkMode ? "#263755" : "#e3edff"
                            border.color: "#2563eb"
                            border.width: 2
                            Label { anchors.centerIn: parent; text: "Drop files to add to the batch"; font.weight: Font.Medium }
                        }
                    }
                }
            }
            Inspector {
                id: inlineInspector
                objectName: "inlineInspector"
                SplitView.preferredWidth: preferences.inspectorWidth
                SplitView.minimumWidth: 0
                SplitView.maximumWidth: Math.max(0, workspace.width - 16)
                clip: true
                controller: root.controller; job: root.selectedJob
                reducedMotion: root.reducedMotion
                onCloseRequested: root.resizeInspector(0)
            }
        }
    }

    footer: ToolBar {
        implicitHeight: 120
        leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
        background: Rectangle {
            color: root.darkMode ? Qt.rgba(0.10, 0.12, 0.17, 0.82) : Qt.rgba(1, 1, 1, 0.72)
            border.width: 1
            border.color: root.darkMode ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(0.22, 0.34, 0.54, 0.08)
            Behavior on color { ColorAnimation { duration: root.reducedMotion ? 0 : 220 } }
        }
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 16; anchors.leftMargin: 28; anchors.rightMargin: 28; spacing: 8
            RowLayout {
                Layout.fillWidth: true; spacing: 12
                StatusPill { state: controller.busy ? "Processing" : controller.failedCount ? "Failed" : controller.cancelledCount && !controller.pendingCount ? "Cancelled" : controller.successCount && !controller.pendingCount ? "Completed" : "Queued"; text: controller.busy ? "Working" : controller.failedCount ? "Needs attention" : controller.cancelledCount && !controller.pendingCount ? "Stopped" : controller.successCount && !controller.pendingCount ? "Complete" : "Ready"; darkMode: root.darkMode; reducedMotion: root.reducedMotion }
                Label { text: controller.status; elide: Text.ElideRight; Layout.fillWidth: true; ToolTip.visible: statusHover.hovered; ToolTip.text: text; HoverHandler { id: statusHover } }
                Label { visible: controller.busy; text: root.elapsedSeconds + "s elapsed"; opacity: 0.6; font.pixelSize: 12 }
                Label { text: (controller.preparing ? controller.preparationProgress : controller.overallProgress) + "%"; opacity: 0.7; font.weight: Font.DemiBold }
            }
                FullWidthProgressBar {
                    objectName: "overallProgressBar"
                    from: 0; to: 100
                    value: controller.preparing ? controller.preparationProgress : controller.overallProgress
                    Layout.fillWidth: true; Layout.preferredHeight: 6
                    reducedMotion: root.reducedMotion
                    Accessible.name: "Overall batch progress"
                }
            RowLayout {
            Layout.fillWidth: true; spacing: 10
            Label { text: controller.pendingCount + " queued · " + controller.successCount + " complete · " + controller.failedCount + " failed · " + controller.cancelledCount + " cancelled"; opacity: 0.65; Layout.fillWidth: true; elide: Text.ElideRight }
            MotionButton { text: "Retry unsuccessful"; visible: controller.failedCount > 0 || controller.cancelledCount > 0; reducedMotion: root.reducedMotion; enabled: !controller.busy; onClicked: controller.retryUnsuccessful() }
            MotionButton { objectName: "cancelButton"; text: controller.cancelling ? "Cancelling…" : "Cancel"; visible: controller.busy; reducedMotion: root.reducedMotion; enabled: !controller.cancelling; onClicked: controller.cancel() }
            MotionButton {
                objectName: "startButton"
                text: controller.preparing ? "Preparing…" : controller.busy ? "Working…" : "Start batch"; enabled: controller.canStart; primary: true; reducedMotion: root.reducedMotion; onClicked: root.startBatch()
            }
            }
        }
    }
}
