import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Column {
    id: prompt
    required property var sourceView
    required property real unit
    required property color ink
    required property color tint
    required property int capacity
    signal finished(bool changed)
    property string operation: ""
    property var entries: []
    property string warning: ""
    property bool replacing: false
    readonly property bool storing: operation === "STO"
    readonly property string name: input.text.trim()
    readonly property var matches: entries.filter(row => row.number.toLowerCase().startsWith(name.toLowerCase()))
    readonly property var selected: choices.currentIndex < 0 ? null : matches[choices.currentIndex]
    readonly property int rowHeight: Math.round(21 * unit)
    visible: operation !== ""
    enabled: visible
    height: visible ? implicitHeight : 0

    function begin(action: string, target = "") {
        entries = sourceView.variables()
        operation = action
        input.text = target
        resetChoice()
        input.forceActiveFocus()
        if (target) submit()
    }
    function resetChoice() {
        warning = ""
        replacing = false
        choices.currentIndex = -1
        choices.positionViewAtBeginning()
    }
    function close(changed: bool) {
        operation = ""
        finished(changed)
    }
    function complete() {
        const row = selected || matches[0]
        if (row) input.text = row.number
        choices.currentIndex = -1
    }
    function submit() {
        if (selected) complete()
        if (!storing && !entries.some(row => row.number === name) && matches.length === 1) complete()
        if (!name) {
            warning = qsTr("Variable name")
            return
        }
        if (storing) {
            if (!replacing && entries.some(row => row.number === name)) {
                replacing = true
                warning = qsTr("Replace %1?").arg(name)
                return
            }
            warning = sourceView.storeVariable(name)
            if (warning) {
                replacing = false
                return
            }
        } else if (!sourceView.recallVariable(name)) {
            warning = sourceView.display.error
            return
        }
        close(true)
    }

    Label {
        visible: !!text
        width: parent.width
        height: prompt.rowHeight
        text: prompt.warning || (!prompt.storing && !prompt.matches.length
              ? (prompt.entries.length ? qsTr("No matches") : qsTr("No variables")) : "")
        elide: Text.ElideMiddle
        color: prompt.tint
        font.pixelSize: 12 * prompt.unit
        verticalAlignment: Text.AlignVCenter
    }
    ListView {
        id: choices
        objectName: "variableMatches"
        visible: !prompt.warning && count > 0
        width: parent.width
        height: Math.min(count, prompt.capacity) * prompt.rowHeight
        clip: true
        model: prompt.matches
        highlightMoveDuration: 0
        onModelChanged: currentIndex = -1
        delegate: AbstractButton {
            id: choice
            required property var modelData
            required property int index
            width: choices.width
            height: prompt.rowHeight
            focusPolicy: Qt.NoFocus
            onClicked: {
                choices.currentIndex = index
                prompt.submit()
            }
            background: Rectangle {
                color: Qt.alpha(prompt.tint, choice.ListView.isCurrentItem ? 0.22 : choice.hovered ? 0.12 : 0)
                radius: 3 * prompt.unit
            }
            contentItem: RowLayout {
                Label {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    text: choice.modelData.number
                    color: prompt.tint
                    elide: Text.ElideMiddle
                    font.pixelSize: 12 * prompt.unit
                }
                Label {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    horizontalAlignment: Text.AlignRight
                    text: choice.modelData.value
                    textFormat: Text.PlainText
                    color: prompt.ink
                    elide: Text.ElideMiddle
                    font.pixelSize: 12 * prompt.unit
                }
            }
        }
    }
    Rectangle {
        width: parent.width
        height: Math.round(27 * prompt.unit)
        color: Qt.alpha(prompt.tint, 0.12)
        radius: 4 * prompt.unit
        RowLayout {
            anchors.fill: parent
            spacing: 4 * prompt.unit
            Label {
                Layout.leftMargin: 6 * prompt.unit
                text: prompt.operation
                color: prompt.tint
                font.bold: true
                font.pixelSize: 12 * prompt.unit
            }
            TextInput {
                id: input
                objectName: "variableInput"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                color: prompt.ink
                clip: true
                selectByMouse: true
                font.pixelSize: 14 * prompt.unit
                Accessible.name: qsTr("Variable name")
                onTextChanged: prompt.resetChoice()
                onAccepted: prompt.submit()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape || (event.key === Qt.Key_G && event.modifiers & Qt.ControlModifier))
                        prompt.close(false)
                    else if (event.key === Qt.Key_Enter || event.key === Qt.Key_Return) {
                        if (!event.isAutoRepeat) prompt.submit()
                    } else if (event.key === Qt.Key_Tab) prompt.complete()
                    else if (event.key === Qt.Key_Down && choices.visible) choices.incrementCurrentIndex()
                    else if (event.key === Qt.Key_Up && choices.visible)
                        choices.currentIndex = choices.currentIndex < 0 ? choices.count - 1 : Math.max(0, choices.currentIndex - 1)
                    else return
                    event.accepted = true
                }
            }
            component PromptButton: AbstractButton {
                id: button
                Layout.preferredWidth: 32 * prompt.unit
                Layout.fillHeight: true
                focusPolicy: Qt.NoFocus
                contentItem: Label {
                    text: button.text
                    color: prompt.tint
                    font.pixelSize: 16 * prompt.unit
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
            PromptButton {
                text: "×"
                Accessible.name: qsTr("Cancel")
                onClicked: prompt.close(false)
            }
            PromptButton {
                text: "↵"
                Accessible.name: prompt.operation
                onClicked: prompt.submit()
            }
        }
    }
}
