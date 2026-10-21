import QtQuick
import QtTest
import "../../gui/qml" as UI

TestCase {
    id: testCase
    name: "Installer"
    when: windowShown
    property var ui: null

    QtObject {
        id: controller
        property ListModel queue: ListModel {
            function getById(id) {
                for (let i = 0; i < count; ++i) {
                    const item = get(i)
                    if (item.jobId === id) return item
                }
                return {}
            }
        }
        property int queueCount: queue.count
        property bool busy: false
        property bool preparing: false
        property int preparationProgress: 0
        property bool cancelling: false
        property bool canStart: queueCount > 0 && !busy
        property string status: "Ready"
        property string activeName: ""
        property int overallProgress: 0
        property int pendingCount: queueCount
        property int successCount: 0
        property int failedCount: 0
        property int cancelledCount: 0
        property string outputFolder: ""
        property int operation: 2
        signal closeReady()
        function setTheme(theme) { }
        function setOutput(id, output) { }
        function remove(ids) {
            for (let i = queue.count - 1; i >= 0; --i)
                if (ids.indexOf(queue.get(i).jobId) >= 0) queue.remove(i)
        }
    }
    Component { id: windowComponent; UI.Main { } }

    function addJobs(count) {
        for (let i = 0; i < count; ++i) {
            controller.queue.append({
                jobId: "job-" + i, name: "example-" + i + ".txt", sizeText: "1 KiB",
                inputPath: "C:/input/example-" + i + ".txt", outputPath: "C:/output/example-" + i + ".huf",
                operation: "Compress", status: "Queued", state: "Queued", progress: 0,
                isActive: false, canEdit: true, detail: "", originalBytes: 0, archiveBytes: 0,
                elapsed: 0, savings: 0
            })
        }
    }
    function init() {
        controller.queue.clear()
        controller.overallProgress = 0
        controller.busy = false
        addJobs(3)
        ui = createTemporaryObject(windowComponent, testCase, {controller: controller, savedTheme: "light"})
        verify(ui !== null)
        ui.show()
        verify(waitForRendering(ui.contentItem))
        ui.resizeInspector(320)
        tryCompare(findChild(ui, "inlineInspector"), "width", 320)
    }
    function cleanup() {
        ui.close()
        ui = null
    }
    function firstRow() {
        const queue = findChild(ui.contentItem, "queueView")
        tryVerify(function() { return queue.itemAtIndex(0) !== null })
        return queue.itemAtIndex(0)
    }
    function test_nameAndSolidBackground() {
        compare(ui.title, "BitFold Installer")
        const background = findChild(ui, "windowBackground")
        verify(background !== null)
        verify(!background.gradient)
        compare(background.color, ui.color)
    }
    function dragDetailsTo(width) {
        const handle = findChild(ui, "workspaceDivider")
        const inspector = findChild(ui, "inlineInspector")
        const origin = handle.mapToItem(ui.contentItem, handle.width / 2, handle.height / 2)
        const delta = inspector.width - width
        mousePress(ui.contentItem, origin.x, origin.y)
        mouseMove(ui.contentItem, origin.x + (delta < 0 ? -20 : 20), origin.y, 30)
        mouseMove(ui.contentItem, origin.x + delta, origin.y, 50)
        mouseRelease(ui.contentItem, origin.x + delta, origin.y)
        tryVerify(function() { return Math.abs(inspector.width - width) < 1 })
        verify(handle.visible)
    }
    function test_dividerFullRange_data() {
        return [{tag: "wide", windowWidth: 1180}, {tag: "compact", windowWidth: 800}]
    }
    function test_dividerFullRange(data) {
        ui.width = data.windowWidth
        const workspace = findChild(ui, "workspaceSplit")
        const inspector = findChild(ui, "inlineInspector")
        const queue = findChild(ui, "queuePanel")
        const handle = findChild(ui, "workspaceDivider")
        wait(100)
        ui.selectJob("job-0")
        verify(inspector.visible)
        const span = workspace.width - handle.width
        dragDetailsTo(span)
        verify(queue.width < 1, "Queue can collapse completely")
        verify(inspector.width > 640, "No old inspector maximum remains")
        grabImage(ui.contentItem.parent).save("divider-" + data.tag + "-full-details.png")
        dragDetailsTo(0)
        verify(inspector.width < 1, "Details can collapse completely")
        verify(handle.x >= 0 && handle.x + handle.width <= workspace.width + 1)
        grabImage(ui.contentItem.parent).save("divider-" + data.tag + "-full-queue.png")
        dragDetailsTo(80)
        verify(inspector.width < 300, "No old inspector minimum remains")
        const center = handle.mapToItem(ui.contentItem, handle.width / 2, handle.height / 2)
        mouseDoubleClickSequence(ui.contentItem, center.x, center.y)
        tryCompare(inspector, "width", 320)
        ui.resizeInspector(span)
        tryVerify(function() { return queue.width < 1 })
        ui.width = data.windowWidth === 1180 ? 800 : 1180
        tryVerify(function() { return queue.width < 1 })
        ui.resizeInspector(0)
        tryCompare(inspector, "width", 0)
        ui.width = data.windowWidth
        tryCompare(inspector, "width", 0)
        tryCompare(workspace, "width", span + handle.width)
        handle.forceActiveFocus()
        keyClick(Qt.Key_Home)
        tryCompare(inspector, "width", 320)
    }
    function test_onlySelectButtonHighlights() {
        const row = firstRow()
        const button = findChild(row, "selectButton")
        const info = findChild(row, "fileInfo")
        wait(250)
        const originalInfo = grabImage(info)
        mouseClick(button)
        compare(ui.selectedCount, 1)
        compare(button.checked, true)
        compare(button.highlighted, true)
        wait(250)
        verify(grabImage(info).equals(originalInfo), "Selecting must leave all file information visually unchanged")
        grabImage(ui.contentItem.parent).save("installer-selected.png")
        mouseClick(button)
        compare(ui.selectedCount, 0)
        compare(button.checked, false)
        compare(button.highlighted, false)
    }
    function test_selectAllIncludesVirtualizedRows() {
        controller.queue.clear()
        addJobs(1000)
        const selectAll = findChild(ui.contentItem, "selectAllButton")
        mouseClick(selectAll)
        compare(ui.selectedCount, 1000)
        compare(selectAll.enabled, false)
        const queue = findChild(ui.contentItem, "queueView")
        queue.positionViewAtEnd()
        tryVerify(function() { return queue.itemAtIndex(999) !== null })
        compare(findChild(queue.itemAtIndex(999), "selectButton").highlighted, true)
        controller.remove(["job-999"])
        compare(ui.selectedCount, 999)
    }
    function test_progressFillsAvailableWidth_data() {
        return [
            {tag: "wide-light", windowWidth: 1180, theme: "light"},
            {tag: "compact-light", windowWidth: 800, theme: "light"},
            {tag: "wide-dark", windowWidth: 1180, theme: "dark"},
            {tag: "compact-dark", windowWidth: 800, theme: "dark"}
        ]
    }
    function test_progressFillsAvailableWidth(data) {
        ui.width = data.windowWidth
        ui.height = data.windowWidth < 1100 ? 600 : 780
        ui.themeChoice = data.theme
        ui.updateTheme()
        const progress = findChild(ui.contentItem, "overallProgressBar")
        const fill = findChild(progress, "progressFill")
        tryCompare(progress, "width", ui.width - 56)
        for (const value of [0, 25, 50, 100]) {
            controller.overallProgress = value
            tryVerify(function() { return Math.abs(fill.width - progress.width * value / 100) < 0.01 })
        }
        controller.overallProgress = 50
        wait(250)
        grabImage(ui.contentItem.parent).save("installer-" + data.tag + ".png")
    }
}
