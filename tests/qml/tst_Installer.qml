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
