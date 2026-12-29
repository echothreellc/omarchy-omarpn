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
    property string copied: ""
    property var entries: []
    property bool confirming: false
    property bool returnToList: false
    readonly property var selected: list.currentIndex >= 0 ? list.model[list.currentIndex] : null
    spacing: 4 * unit
    enabled: visible

    function begin() {
        copied = ""
        confirming = false
        search.clear()
        entries = variables ? sourceView.variables() : sourceView.history()
        search.forceActiveFocus()
    }
    function deleteSelection() {
        const index = list.currentIndex
        if (!selected || !sourceView.deleteResult(selected.number)) return
        entries = sourceView.history()
        list.currentIndex = Math.min(index, list.count - 1)
        if (!list.count) search.forceActiveFocus()
    }
    function inspectSelection() {
        if (variables) return
        returnToList = list.activeFocus
        inspectRequested(selected.number)
    }
    function restoreFocus() {
        if (returnToList) list.forceActiveFocus(Qt.TabFocusReason)
        else search.forceActiveFocus()
    }
    function copyResult() {
        if (variables || !selected || confirming) return
        sourceView.copyText(sourceView.inspectResult(selected.number).literal)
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
    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: search
            objectName: "historySearch"
            KeyNavigation.tab: list.count ? list : clearButton
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            visible: !browser.confirming
            placeholderText: browser.variables ? qsTr("Search variables") : qsTr("Search calculations")
            placeholderTextColor: Qt.alpha(browser.ink, 0.7)
            onAccepted: if (!browser.variables && browser.selected) browser.recallRequested(browser.selected.number)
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
            visible: !browser.variables
            text: qsTr("Clear")
            enabled: browser.entries.length > 0
            onClicked: {
                if (!browser.confirming) browser.confirming = true
                else {
                    browser.sourceView.clearHistory()
                    browser.begin()
                }
            }
        }
    }
    ListView {
        id: list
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
            if (!browser.selected || browser.variables) return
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
        visible: !browser.variables
        enabled: !!browser.selected && !browser.confirming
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
            objectName: "historyInspect"
            text: qsTr("Inspect")
            onClicked: browser.inspectSelection()
        }
        Action {
            objectName: "historyCopy"
            text: (browser.selected && browser.copied === browser.selected.number ? "✓ " : "") + qsTr("Copy")
            onClicked: browser.copyResult()
        }
        Action {
            id: recallButton
            KeyNavigation.tab: clearButton
            objectName: "historyRecall"
            text: qsTr("Recall")
            highlighted: enabled
            onClicked: browser.recallRequested(browser.selected.number)
        }
    }
}
