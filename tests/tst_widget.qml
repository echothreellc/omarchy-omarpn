import QtQuick
import QtTest
import ".." as Plugin

TestCase {
    name: "OmaRPNWidget"

    QtObject {
        id: host
        property int barSize: 26
        property color barForeground: "white"
        property bool sessionLocked: false
        property string command: ""
        function hideTooltip(target) {}
        function run(command) { host.command += command }
    }

    Plugin.Widget {
        id: widget
        bar: host
    }

    function test_launch() {
        compare(widget.moduleName, "echothreellc.omarpn")
        compare(widget.implicitWidth, host.barSize)
        compare(widget.implicitHeight, host.barSize)
        widget.triggerPress(Qt.RightButton)
        compare(host.command, "")
        host.sessionLocked = true
        widget.triggerPress(Qt.LeftButton)
        compare(host.command, "")
        host.sessionLocked = false
        widget.triggerPress(Qt.LeftButton)
        compare(host.command, "omarpn")
    }
}
