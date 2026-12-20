import QtQuick
import QtQuick.Shapes

Item {
    id: root

    property var bar: null
    property string moduleName: "echothreellc.omarpn"
    property var settings: ({})
    property int heldButtons: Qt.NoButton
    readonly property int size: bar && bar.barSize > 0 ? bar.barSize : 32

    implicitWidth: size
    implicitHeight: size
    Accessible.role: Accessible.Button
    Accessible.name: "OmaRPN"
    Accessible.onPressAction: triggerPress(Qt.LeftButton)

    // The bar handles presses above the widget so it can distinguish drags.
    function triggerPress(button) {
        if (button !== Qt.LeftButton || !bar || bar.sessionLocked)
            return
        bar.hideTooltip(root)
        bar.run("omarpn")
    }

    // Use the launcher artwork's 64-unit coordinates in a single bar color.
    Shape {
        id: icon
        anchors.centerIn: parent
        width: 64
        height: 64
        scale: Math.min(root.width, root.height) * 0.72 / 64
        opacity: (root.heldButtons & Qt.LeftButton) ? 0.5 : 0.78
        preferredRendererType: Shape.CurveRenderer
        readonly property color foreground: root.bar ? root.bar.barForeground : "white"

        ShapePath {
            strokeColor: icon.foreground.hslLightness < 0.5 ? "black" : "white"
            strokeWidth: 3.3
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            fillColor: "transparent"
            PathSvg { path: "M16 14H48 M16 25H48 M47 34V40Q47 44 43 44H16 M24 37L16 44L24 51" }
        }
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
        onHoveredChanged: {
            if (!root.bar)
                return
            if (hovered)
                root.bar.showTooltip(root, "OmaRPN")
            else
                root.bar.hideTooltip(root)
        }
    }
}
