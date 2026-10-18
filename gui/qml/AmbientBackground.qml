import QtQuick

Item {
    id: root
    property bool darkMode: false
    property bool motionEnabled: true
    property bool processing: false
    property real activity: processing ? 1 : 0
    property real phase: 0
    property real pointerX: 0
    property real pointerY: 0
    clip: true
    Behavior on activity { enabled: root.motionEnabled; NumberAnimation { duration: 900; easing.type: Easing.InOutSine } }

    // Paint each soft gradient only when its size or palette changes. The scene
    // graph moves the cached textures; there is no JavaScript paint loop.
    component Glow: Canvas {
        property color tint
        onTintChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const context = getContext("2d")
            context.clearRect(0, 0, width, height)
            const gradient = context.createRadialGradient(width / 2, height / 2, 0,
                                                          width / 2, height / 2, width / 2)
            gradient.addColorStop(0, tint)
            gradient.addColorStop(0.45, Qt.rgba(tint.r, tint.g, tint.b, tint.a * 0.55))
            gradient.addColorStop(1, Qt.rgba(tint.r, tint.g, tint.b, 0))
            context.fillStyle = gradient
            context.fillRect(0, 0, width, height)
        }
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: root.darkMode ? "#171b25" : "#eff3fa" }
            GradientStop { position: 1; color: root.darkMode ? "#202736" : "#e8edf6" }
        }
    }
    Glow {
        scale: 1 + Math.sin(root.phase) * 0.035 + root.activity * 0.025
        width: Math.max(650, root.width * 0.78); height: width
        x: root.width * 0.75 - width / 2 + Math.sin(root.phase) * root.width * 0.12 + root.pointerX * 24
        y: -height * 0.48 + Math.cos(root.phase) * 80 + root.pointerY * 18
        tint: root.darkMode ? Qt.rgba(0.32, 0.45, 0.94, 0.30) : Qt.rgba(0.28, 0.48, 0.98, 0.23)
    }
    Glow {
        scale: 1 + Math.cos(root.phase + 1.9) * 0.045
        width: Math.max(560, root.width * 0.65); height: width
        x: -width * 0.38 + Math.sin(root.phase + 1.9) * root.width * 0.12 - root.pointerX * 18
        y: root.height * 0.68 - height / 2 + Math.cos(root.phase + 1.9) * 85 - root.pointerY * 15
        tint: root.darkMode ? Qt.rgba(0.13, 0.63, 0.64, 0.19) : Qt.rgba(0.20, 0.69, 0.72, 0.17)
    }
    Glow {
        scale: 1 + Math.sin(root.phase + 3) * 0.05
        width: Math.max(500, root.width * 0.58); height: width
        x: root.width * 0.48 - width / 2 + Math.cos(root.phase + 3) * root.width * 0.16 + root.pointerX * 12
        y: root.height * 0.58 - height / 2 + Math.sin(root.phase + 3) * root.height * 0.18
        tint: root.darkMode ? Qt.rgba(0.56, 0.36, 0.82, 0.16) : Qt.rgba(0.57, 0.42, 0.88, 0.11)
    }
    Canvas {
        id: ribbons
        width: parent.width + 80; height: parent.height + 80
        x: -40 + Math.sin(root.phase) * 24; y: -40 + Math.cos(root.phase) * 18
        opacity: root.darkMode ? 0.6 : 0.45
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const context = getContext("2d")
            context.clearRect(0, 0, width, height)
            context.lineWidth = 1.2
            context.strokeStyle = Qt.rgba(0.35, 0.55, 0.92, 0.18)
            context.beginPath()
            context.moveTo(-40, height * 0.8)
            context.bezierCurveTo(width * 0.2, height * 1.1, width * 0.6, -height * 0.2, width + 40, height * 0.25)
            context.stroke()
            context.strokeStyle = Qt.rgba(0.25, 0.65, 0.69, 0.14)
            context.beginPath()
            context.moveTo(-40, height * 0.9)
            context.bezierCurveTo(width * 0.35, height * 0.15, width * 0.75, height * 1.1, width + 40, height * 0.5)
            context.stroke()
        }
    }
    NumberAnimation on phase {
        from: 0; to: Math.PI * 2; duration: 36000
        loops: Animation.Infinite
        running: true
        paused: !root.motionEnabled
    }
    HoverHandler {
        onPointChanged: {
            if (!root.motionEnabled) return
            root.pointerX = (point.position.x / Math.max(1, root.width) - 0.5) * 2
            root.pointerY = (point.position.y / Math.max(1, root.height) - 0.5) * 2
        }
        onHoveredChanged: if (!hovered) { root.pointerX = 0; root.pointerY = 0 }
    }
    Behavior on pointerX { NumberAnimation { duration: 450; easing.type: Easing.OutCubic } }
    Behavior on pointerY { NumberAnimation { duration: 450; easing.type: Easing.OutCubic } }
}
