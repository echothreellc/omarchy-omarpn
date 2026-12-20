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

    // Center the ink independently of the full-size click target.
    Shape {
        width: 24
        height: 24
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        scale: Math.min(root.width, root.height) / 48
        opacity: (root.heldButtons & Qt.LeftButton) ? 0.6 : 1
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.bar ? root.bar.barForeground : "white"
            strokeWidth: 3.2
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            fillColor: "transparent"
            PathSvg { path: "M3 2H21 M3 8H21 M21 14Q21 18 17 18H3 M7 14L3 18L7 22" }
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
