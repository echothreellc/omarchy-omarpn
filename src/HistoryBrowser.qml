import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: browser
    required property real unit
    required property color ink
    required property color accent
    required property var sourceView
    required property Item closeButton
    signal inspectRequested(string number)
    signal recallRequested(string number)
    property bool variables: false
    property bool storing: false
    property bool replacing: false
    property string storeError: ""
    readonly property bool canStore: sourceView.display.editing || sourceView.display.depth > 0
    property string copied: ""
    property var entries: []
    property bool confirming: false
    property bool returnToList: false
    readonly property var selected: list.currentIndex >= 0 ? list.model[list.currentIndex] : null
    spacing: 4 * unit
    enabled: visible

    function begin() {
        storing = false
        copied = ""
        confirming = false
        search.clear()
        entries = variables ? sourceView.variables() : sourceView.history()
        search.forceActiveFocus()
    }
    function cancelStore() {
        storing = false
        search.forceActiveFocus()
    }
    function startStore() {
        storing = true
        nameField.text = selected ? selected.number : search.text.trim()
        replacing = false
        storeError = ""
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    function submitStore() {
        const name = nameField.text.trim()
        if (!name || !canStore) return
        if (!replacing && entries.some(row => row.number === name)) {
            replacing = true
            return
        }
        storeError = sourceView.storeVariable(name)
        if (storeError) return
        begin()
        list.currentIndex = entries.findIndex(row => row.number === name)
        list.forceActiveFocus()
    }
    function deleteSelection() {
        const index = list.currentIndex
        if (!selected) return
        if (variables ? !sourceView.deleteVariable(selected.number) : !sourceView.deleteResult(selected.number)) return
        entries = variables ? sourceView.variables() : sourceView.history()
        list.currentIndex = Math.min(index, list.count - 1)
        if (!list.count) search.forceActiveFocus()
    }
    function inspectSelection() {
        returnToList = list.activeFocus
        inspectRequested(selected.number)
    }
    function restoreFocus() {
        if (returnToList) list.forceActiveFocus(Qt.TabFocusReason)
        else search.forceActiveFocus()
    }
    function copyResult() {
        if (!selected || confirming) return
        sourceView.copyText((variables ? sourceView.inspectVariable(selected.number) : sourceView.inspectResult(selected.number)).literal)
        copied = selected.number
    }
    function normalize(text: string): string {
        return text.toLowerCase().replace(/√/g, "sqrt").replace(/×/g, "*").replace(/÷/g, "/")
            .replace(/−/g, "-").replace(/π/g, "pi").replace(/°/g, "deg").replace(/\s+/g, " ")
    }
    function matches(row: var, query: string): bool {
        if (variables) return row.number.toLowerCase().includes(query)
        if (/^#[0-9]+$/.test(query)) return query === "#" + row.number
        return normalize(row.expression + " " + row.value + " " + row.full).includes(query)
    }
    ColumnLayout {
        visible: browser.storing
        Layout.fillWidth: true
        Layout.fillHeight: true
        Label {
            Layout.fillWidth: true
            text: "X  " + browser.sourceView.display.rows.slice(-1).join("")
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
        }
        TextField {
            id: nameField
            objectName: "variableName"
            Layout.fillWidth: true
            placeholderText: qsTr("Variable name")
            onTextChanged: {
                browser.replacing = false
                browser.storeError = ""
            }
            onAccepted: browser.submitStore()
        }
        Label {
            Layout.fillWidth: true
            text: browser.replacing ? qsTr("Replace %1?").arg(nameField.text.trim()) : browser.storeError
            wrapMode: Text.WrapAnywhere
            color: browser.accent
        }
        Item { Layout.fillHeight: true }
        Button {
            objectName: "variableSubmit"
            Layout.fillWidth: true
            enabled: !!nameField.text.trim() && browser.canStore
            text: browser.replacing ? qsTr("Replace") : qsTr("Store")
            onClicked: browser.submitStore()
        }
    }
    RowLayout {
        visible: !browser.storing
        Layout.fillWidth: true
        TextField {
            id: search
            objectName: "historySearch"
            KeyNavigation.tab: list.count ? list : browser.variables && browser.canStore ? storeButton : browser.closeButton
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            visible: !browser.confirming
            placeholderText: browser.variables ? qsTr("Search variables") : qsTr("Search calculations")
            placeholderTextColor: Qt.alpha(browser.ink, 0.7)
            onAccepted: if (browser.selected) browser.recallRequested(browser.selected.number)
            Keys.onPressed: event => {
                if (event.matches(StandardKey.Copy) && !selectedText) {
                    browser.copyResult()
                    event.accepted = true
                } else if (event.key === Qt.Key_Space && browser.selected && !text) {
                    browser.inspectSelection()
                    event.accepted = true
                }
            }
            Keys.onDownPressed: browser.variables ? list.incrementCurrentIndex() : list.decrementCurrentIndex()
            Keys.onUpPressed: browser.variables ? list.decrementCurrentIndex() : list.incrementCurrentIndex()
        }
        Label {
            visible: browser.confirming
            text: qsTr("Clear history?")
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
        ToolButton {
            id: cancelButton
            objectName: "historyCancel"
            visible: browser.confirming
            text: qsTr("Cancel")
            onClicked: {
                browser.confirming = false
                search.forceActiveFocus()
            }
        }
        ToolButton {
            id: clearButton
            objectName: "historyClear"
            KeyNavigation.tab: browser.closeButton
            KeyNavigation.backtab: browser.confirming ? cancelButton : list.count ? recallButton : search
            text: browser.variables ? qsTr("Delete") : qsTr("Clear")
            enabled: browser.variables ? !!browser.selected : browser.entries.length > 0
            onClicked: {
                if (browser.variables) browser.deleteSelection()
                else if (!browser.confirming) browser.confirming = true
                else {
                    browser.sourceView.clearHistory()
                    browser.begin()
                }
            }
        }
    }
    ListView {
        id: list
        visible: !browser.storing
        objectName: "historyList"
        // Index zero is the latest match, just like X in the stack.
        verticalLayoutDirection: browser.variables ? ListView.TopToBottom : ListView.BottomToTop
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        enabled: !browser.confirming
        activeFocusOnTab: count > 0
        keyNavigationEnabled: true
        KeyNavigation.backtab: search
        KeyNavigation.tab: inspectButton
        readonly property int rowHeight: Math.round(56 * browser.unit)
        readonly property int pageSize: Math.max(1, Math.floor(height / rowHeight))
        Keys.onPressed: event => {
            if (!browser.selected) return
            if (event.matches(StandardKey.Copy)) browser.copyResult()
            else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                browser.recallRequested(browser.selected.number)
            else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
                if (!event.isAutoRepeat) browser.deleteSelection()
            } else if (event.key === Qt.Key_Home) currentIndex = browser.variables ? 0 : count - 1
            else if (event.key === Qt.Key_End) currentIndex = browser.variables ? count - 1 : 0
            else if (event.key === Qt.Key_PageUp) currentIndex = browser.variables ? Math.max(0, currentIndex - pageSize) : Math.min(count - 1, currentIndex + pageSize)
            else if (event.key === Qt.Key_PageDown) currentIndex = browser.variables ? Math.min(count - 1, currentIndex + pageSize) : Math.max(0, currentIndex - pageSize)
            else return
            event.accepted = true
        }
        readonly property string query: browser.normalize(search.text.trim())
        model: query ? browser.entries.filter(row => browser.matches(row, query)) : browser.entries
        onModelChanged: {
            currentIndex = count ? 0 : -1
            positionViewAtBeginning()
        }
        highlightMoveDuration: 0
        ScrollBar.vertical: ScrollBar {}
        Label {
            anchors.centerIn: parent
            visible: list.count === 0
            text: browser.entries.length ? qsTr("No matches") : browser.variables ? qsTr("No variables") : qsTr("No calculations yet")
            color: Qt.alpha(browser.ink, 0.7)
        }
        delegate: AbstractButton {
            id: entry
            required property int index
            required property var modelData
            objectName: "historyRow-" + modelData.number
            width: list.width
            height: list.rowHeight
            padding: 6 * browser.unit
            focusPolicy: Qt.NoFocus
            Keys.onSpacePressed: browser.inspectSelection()
            onPressAndHold: {
                list.currentIndex = index
                browser.inspectSelection()
            }
            onClicked: {
                list.currentIndex = index
                list.forceActiveFocus()
            }
            background: Rectangle {
                radius: 4 * browser.unit
                border.color: list.activeFocus && entry.ListView.isCurrentItem ? browser.accent : "transparent"
                color: Qt.alpha(browser.accent, entry.ListView.isCurrentItem ? 0.15 : entry.hovered ? 0.07 : 0)
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: Qt.alpha(browser.ink, 0.1)
                }
            }
            contentItem: ColumnLayout {
                spacing: 0
                RowLayout {
                    Label {
                        visible: !browser.variables
                        text: "#" + entry.modelData.number
                        color: browser.accent
                        font.pixelSize: 12 * browser.unit
                    }
                    Label {
                        Layout.fillWidth: true
                        text: entry.modelData.expression
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        font.pixelSize: 13 * browser.unit
                    }
                }
                Label {
                    Layout.fillWidth: true
                    text: entry.modelData.value
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    horizontalAlignment: Text.AlignRight
                    font.pixelSize: 16 * browser.unit
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: !browser.storing
        enabled: !browser.confirming
        spacing: 3 * browser.unit
        component Action: AbstractButton {
            id: action
            property bool highlighted: false
            opacity: enabled ? 1 : 0.38
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredWidth: 1
            Layout.preferredHeight: 38 * browser.unit
            padding: 4 * browser.unit
            background: Rectangle {
                radius: 4 * browser.unit
                border.color: action.visualFocus ? browser.accent : "transparent"
                color: Qt.alpha(action.highlighted ? browser.accent : browser.ink,
                               action.down ? 0.3 : action.hovered || action.highlighted ? 0.18 : 0.08)
            }
            contentItem: Label {
                text: action.text
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                color: action.highlighted ? browser.accent : browser.ink
                font.bold: action.highlighted
                font.pixelSize: 14 * browser.unit
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 9
            }
            focusPolicy: Qt.TabFocus
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
        }
        Action {
            id: inspectButton
            enabled: !!browser.selected
            objectName: "historyInspect"
            text: qsTr("Inspect")
            onClicked: browser.inspectSelection()
        }
        Action {
            id: storeButton
            objectName: "variableStore"
            visible: browser.variables
            enabled: browser.canStore
            text: qsTr("Store")
            onClicked: browser.startStore()
        }
        Action {
            visible: !browser.variables
            enabled: !!browser.selected
            objectName: "historyCopy"
            text: (browser.selected && browser.copied === browser.selected.number ? "✓ " : "") + qsTr("Copy")
            onClicked: browser.copyResult()
        }
        Action {
            id: recallButton
            enabled: !!browser.selected
            KeyNavigation.tab: clearButton
            objectName: "historyRecall"
            text: qsTr("Recall")
            highlighted: enabled
            onClicked: browser.recallRequested(browser.selected.number)
        }
    }
}
