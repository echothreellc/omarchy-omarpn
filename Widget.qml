import QtQuick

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

    Text {
        anchors.centerIn: parent
        text: ""
        font.family: root.bar ? root.bar.fontFamily : ""
        font.pixelSize: Math.round(root.size * 0.52)
        color: root.bar ? root.bar.barForeground : "white"
        opacity: root.heldButtons & Qt.LeftButton ? 0.65 : 1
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
