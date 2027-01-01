import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: writer
    required property var draft
    required property real unit
    required property color accent
    required property color ink
    required property color panel
    required property bool comma
    signal submitted()
    property bool statistics: false
    property bool csv: false
    property bool vector: false
    property bool showKeypad: false
    property int currentRow: 0
    property int currentColumn: 0
    property string error: ""
    readonly property string dimensions: vector ? String(table.columns) : table.rows + " × " + table.columns
    spacing: 4 * unit
    enabled: visible
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true

    function cellText(r: int, c: int): string {
        const text = draft.cell(r, c)
        return comma && !text.startsWith("(") ? text.replace(".", ",") : text
    }
    function cancelCell(): bool {
        if (field.text === cellText(currentRow, currentColumn)) return false
        selectCell(currentRow, currentColumn)
        return true
    }
    function selectCell(r: int, c: int) {
        currentRow = r
        currentColumn = c
        field.text = cellText(r, c)
        field.forceActiveFocus()
        field.selectAll()
        error = ""
        Qt.callLater(reveal)
    }
    function reveal() {
        if (!visible) return
        table.forceLayout()
        table.positionViewAtCell(Qt.point(currentColumn, currentRow), TableView.Contain)
    }
    function store(): bool {
        if (draft.store(currentRow, currentColumn, field.text)) return true
        error = qsTr("Invalid cell (%1, %2)").arg(currentRow + 1).arg(currentColumn + 1)
        field.forceActiveFocus()
        return false
    }
    function move(r: int, c: int) {
        if (store()) selectCell(Math.max(0, Math.min(r, table.rows - 1)),
                                Math.max(0, Math.min(c, table.columns - 1)))
    }
    function advance(step: int) {
        const i = Math.max(0, Math.min(currentRow * table.columns + currentColumn + step,
                                      table.rows * table.columns - 1))
        move(Math.floor(i / table.columns), i % table.columns)
    }
    function resizeGrid(byRow: bool, add: bool) {
        if (add && !store()) return
        if (!draft.change(currentRow, currentColumn, byRow, add)) {
            error = qsTr("Invalid array dimensions")
            return
        }
        table.forceLayout()
        selectCell(Math.min(currentRow + (byRow && add ? 1 : 0), table.rows - 1),
                   Math.min(currentColumn + (!byRow && add ? 1 : 0), table.columns - 1))
    }
    function paste() {
        error = draft.paste(currentRow, currentColumn, vector, csv)
        if (!error) selectCell(currentRow, currentColumn)
    }
    function copyGrid() {
        if (store()) draft.copyGrid(csv)
    }
    function submit() {
        if (store()) submitted()
    }

    component Action: AbstractButton {
        id: action
        property bool primary: false
        focusPolicy: Qt.NoFocus
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        Layout.preferredHeight: 1
        opacity: enabled ? 1 : 0.4
        padding: 3 * writer.unit
        background: Rectangle {
            radius: 5 * writer.unit
            color: Qt.tint(writer.panel, Qt.alpha(action.primary ? writer.accent : writer.ink,
                           action.down ? 0.32 : action.hovered ? 0.2 : action.primary ? 0.16 : 0.075))
        }
        contentItem: Label {
            text: action.text
            color: action.primary ? writer.accent : writer.ink
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.weight: Font.DemiBold
            minimumPixelSize: 8 * writer.unit
            font.pixelSize: 15 * writer.unit
            fontSizeMode: Text.Fit
        }
    }
    RowLayout {
        Layout.fillHeight: false
        Layout.preferredHeight: 32 * writer.unit
        Layout.fillWidth: true
        spacing: 4 * writer.unit
        Repeater {
            model: [qsTr("+ Row"), qsTr("− Row"), qsTr("+ Col"), qsTr("− Col")]
            delegate: Action {
                required property string modelData
                required property int index
                visible: !writer.vector || index >= 2
                enabled: index % 2 === 0 || (index === 1 ? table.rows : table.columns) > 1
                objectName: "matrix-" + ["addRow", "dropRow", "addCol", "dropCol"][index]
                text: modelData
                onClicked: writer.resizeGrid(index < 2, index % 2 === 0)
            }
        }
    }
    Item {
        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.minimumHeight: 65 * writer.unit
        component Heading: Label {
            required property var display
            text: display
            color: writer.accent
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: 12 * writer.unit
        }
        HorizontalHeaderView {
            id: topHeader
            anchors.left: table.left
            anchors.right: table.right
            height: 21 * writer.unit
            syncView: table
            clip: true
            delegate: Heading {}
        }
        VerticalHeaderView {
            id: leftHeader
            anchors.top: table.top
            anchors.bottom: table.bottom
            width: writer.vector ? 0 : 33 * writer.unit
            syncView: table
            clip: true
            delegate: Heading {}
        }
        TableView {
            id: table
            objectName: "matrixTable"
            anchors.fill: parent
            anchors.topMargin: topHeader.height
            anchors.leftMargin: leftHeader.width
            model: writer.draft
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            columnSpacing: 2
            rowSpacing: 2
            columnWidthProvider: function(c) {
                return Math.floor((width - 2 * (Math.min(3, columns) - 1)) / Math.max(1, Math.min(3, columns)))
            }
            rowHeightProvider: function(r) { return Math.round(34 * writer.unit) }
            onWidthChanged: Qt.callLater(writer.reveal)
            onHeightChanged: Qt.callLater(writer.reveal)
            ScrollBar.horizontal: ScrollBar {}
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: tile
                required property int row
                required property int column
                required property string display
                readonly property bool selected: row === writer.currentRow && column === writer.currentColumn
                objectName: "matrix-cell-" + row + "-" + column
                radius: 3 * writer.unit
                color: Qt.tint(writer.panel, Qt.alpha(selected ? writer.accent : writer.ink, selected ? 0.16 : 0.055))
                border.color: selected ? writer.accent : "transparent"
                Label {
                    anchors.fill: parent
                    anchors.margins: 4 * writer.unit
                    text: writer.comma && !tile.display.startsWith("(") ? tile.display.replace(".", ",") : tile.display
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignRight
                    verticalAlignment: Text.AlignVCenter
                    font.pixelSize: 14 * writer.unit
                }
                TapHandler { onTapped: writer.move(tile.row, tile.column) }
            }
        }
    }
    RowLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        Layout.preferredHeight: 40 * writer.unit
        Label {
            text: writer.vector ? "[" + (writer.currentColumn + 1) + "]"
                                : "[" + (writer.currentRow + 1) + ", " + (writer.currentColumn + 1) + "]"
            color: writer.accent
        }
        TextField {
            id: field
            objectName: "matrixInput"
            selectByMouse: true
            Layout.minimumWidth: 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            onTextChanged: writer.error = ""
            Keys.onPressed: event => {
                const r = writer.currentRow, c = writer.currentColumn
                if (event.matches(StandardKey.Paste)) writer.paste()
                else if (event.key === Qt.Key_C && (event.modifiers & Qt.ControlModifier)
                         && (event.modifiers & Qt.ShiftModifier)) writer.copyGrid()
                else if (event.key === Qt.Key_Left) writer.move(r, c - 1)
                else if (event.key === Qt.Key_Right) writer.move(r, c + 1)
                else if (event.key === Qt.Key_Up) writer.move(r - 1, c)
                else if (event.key === Qt.Key_Down) writer.move(r + 1, c)
                else if (event.key === Qt.Key_Backtab) writer.advance(-1)
                else if (event.key === Qt.Key_Tab) writer.advance(1)
                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    if (event.modifiers & Qt.ControlModifier) writer.submit()
                    else writer.advance(1)
                } else return
                event.accepted = true
            }
        }
        Action {
            objectName: "matrix-paste"
            Layout.fillWidth: false
            Layout.preferredWidth: 60 * writer.unit
            text: qsTr("Paste")
            onClicked: writer.paste()
        }
    }
    Label {
        objectName: "matrixError"
        visible: text.length > 0
        Layout.fillWidth: true
        text: writer.error
        color: writer.accent
        fontSizeMode: Text.HorizontalFit
    }
    GridLayout {
        Layout.fillHeight: false
        visible: writer.showKeypad
        columns: 4
        Layout.fillWidth: true
        Layout.preferredHeight: 140 * writer.unit
        columnSpacing: 4 * writer.unit
        rowSpacing: 4 * writer.unit
        Repeater {
            model: ["7","8","9","⌫","4","5","6","E","1","2","3","−","0",writer.comma ? "," : ".","/","⇥"]
            delegate: Action {
                required property string modelData
                objectName: "matrix-key-" + modelData
                text: modelData
                onClicked: {
                    if (text === "⇥") { writer.advance(1); return }
                    if (field.selectedText.length)
                        field.remove(field.selectionStart, field.selectionEnd)
                    else if (text === "⌫" && field.cursorPosition > 0)
                        field.remove(field.cursorPosition - 1, field.cursorPosition)
                    if (text !== "⌫") field.insert(field.cursorPosition, text === "−" ? "-" : text)
                }
            }
        }
    }
    RowLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        Layout.preferredHeight: 36 * writer.unit
        spacing: 4 * writer.unit
        Action {
            objectName: "matrix-keypad"
            Layout.preferredWidth: 1.35
            text: qsTr("Keypad") + (writer.showKeypad ? "  ▾" : "  ▴")
            onClicked: writer.showKeypad = !writer.showKeypad
        }
        Action {
            objectName: "matrix-format"
            text: writer.csv ? "CSV" : "TSV"
            onClicked: writer.csv = !writer.csv
        }
        Action {
            objectName: "matrix-copy"
            text: qsTr("Copy")
            onClicked: writer.copyGrid()
        }
        Action {
            objectName: "matrix-ok"
            Layout.preferredWidth: writer.statistics ? 1.3 : 1
            text: writer.statistics ? qsTr("Apply") : qsTr("OK")
            primary: true
            onClicked: writer.submit()
        }
    }
}
