import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: grid
    required property var values
    required property var model
    required property real unit
    required property color accent
    required property color ink
    required property bool comma
    property int row: 0
    property int column: 0
    readonly property var cell: values.cells?.[row * values.columns + column] ?? null
    enabled: visible
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true

    function restoreFocus() { table.forceActiveFocus() }
    function reveal() {
        if (visible && table.rows > row && table.columns > column)
            table.positionViewAtCell(Qt.point(column, row), TableView.Contain)
    }
    function select(r: int, c: int) {
        row = Math.max(0, Math.min(values.rows - 1, r))
        column = Math.max(0, Math.min(values.columns - 1, c))
        table.forceActiveFocus()
        details.contentY = 0
        Qt.callLater(reveal)
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 65 * grid.unit
        component Heading: Label {
            required property var display
            property bool selected: false
            text: display
            color: selected ? grid.accent : grid.ink
            font.bold: selected
            font.pixelSize: 12 * grid.unit
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        HorizontalHeaderView {
            anchors.left: table.left
            anchors.right: table.right
            height: 22 * grid.unit
            syncView: table
            clip: true
            delegate: Heading { selected: Number(display) === grid.column + 1 }
        }
        VerticalHeaderView {
            anchors.top: table.top
            anchors.bottom: table.bottom
            width: 34 * grid.unit
            syncView: table
            clip: true
            delegate: Heading { selected: Number(display) === grid.row + 1 }
        }
        TableView {
            id: table
            anchors.fill: parent
            anchors.topMargin: 22 * grid.unit
            anchors.leftMargin: 34 * grid.unit
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: grid.model
            columnSpacing: 2
            rowSpacing: 2
            columnWidthProvider: function(c) {
                const count = Math.max(1, Math.min(3, columns))
                return Math.floor((width - 2 * (count - 1)) / count)
            }
            rowHeightProvider: function(r) { return Math.round(36 * grid.unit) }
            onWidthChanged: Qt.callLater(grid.reveal)
            onHeightChanged: Qt.callLater(grid.reveal)
            ScrollBar.horizontal: ScrollBar {}
            ScrollBar.vertical: ScrollBar {}
            Keys.onLeftPressed: grid.select(grid.row, grid.column - 1)
            Keys.onRightPressed: grid.select(grid.row, grid.column + 1)
            Keys.onUpPressed: grid.select(grid.row - 1, grid.column)
            Keys.onDownPressed: grid.select(grid.row + 1, grid.column)
            delegate: Rectangle {
                id: tile
                required property int row
                required property int column
                required property string display
                readonly property bool selected: row === grid.row && column === grid.column
                objectName: "inspect-cell-" + row + "-" + column
                radius: 3 * grid.unit
                color: selected ? Qt.alpha(grid.accent, 0.2) : Qt.alpha(grid.ink, 0.06)
                border.color: selected ? grid.accent : "transparent"
                Label {
                    anchors.fill: parent
                    anchors.margins: 4 * grid.unit
                    text: tile.display
                    elide: Text.ElideMiddle
                    horizontalAlignment: Text.AlignRight
                    verticalAlignment: Text.AlignVCenter
                    font.pixelSize: 14 * grid.unit
                }
                TapHandler { onTapped: grid.select(tile.row, tile.column) }
            }
        }
    }
    Label {
        objectName: "inspect-coordinate"
        color: grid.accent
        text: grid.cell ? qsTr("Cell %1").arg(grid.cell.coordinate) : ""
    }
    Flickable {
        id: details
        Layout.fillWidth: true
        Layout.preferredHeight: 90 * grid.unit
        contentHeight: valueLabel.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Label {
            id: valueLabel
            objectName: "inspect-stored"
            width: details.width - 10
            wrapMode: Text.WrapAnywhere
            font.pixelSize: 14 * grid.unit
            text: {
                if (!grid.cell) return ""
                const decimal = grid.comma && !grid.cell.decimal.startsWith("(") ? grid.cell.decimal.replace(".", ",") : grid.cell.decimal
                return grid.cell.fraction ? grid.cell.fraction + "\n" + decimal : decimal
            }
        }
    }
}
