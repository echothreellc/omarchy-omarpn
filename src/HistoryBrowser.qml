import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: browser
    required property real unit
    required property color ink
    required property color accent
    required property var sourceView
    signal inspectRequested(string number)
    signal recallRequested(string number)
    property string copied: ""
    property var entries: []
    property bool confirming: false
    readonly property var selected: list.currentIndex >= 0 ? list.model[list.currentIndex] : null
    spacing: 4 * unit
    enabled: visible

    function begin() {
        copied = ""
        confirming = false
        search.clear()
        entries = sourceView.history()
        search.forceActiveFocus()
    }
    function focusSearch() {
        search.forceActiveFocus()
    }
    function copyResult() {
        if (!selected || confirming) return
        sourceView.copyText(sourceView.inspectResult(selected.number).literal)
        copied = selected.number
        focusSearch()
    }
    function normalize(text: string): string {
        return text.toLowerCase().replace(/√/g, "sqrt").replace(/×/g, "*").replace(/÷/g, "/")
            .replace(/−/g, "-").replace(/π/g, "pi").replace(/°/g, "deg").replace(/\s+/g, " ")
    }
    function matches(row: var, query: string): bool {
        if (/^#[0-9]+$/.test(query)) return query === "#" + row.number
        return normalize(row.expression + " " + row.value + " " + row.full).includes(query)
    }
    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: search
            objectName: "historySearch"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            visible: !browser.confirming
            placeholderText: qsTr("Search calculations")
            placeholderTextColor: Qt.alpha(browser.ink, 0.7)
            onAccepted: if (browser.selected) browser.recallRequested(browser.selected.number)
            Keys.onPressed: event => {
                if (event.matches(StandardKey.Copy) && !selectedText) {
                    browser.copyResult()
                    event.accepted = true
                } else if (event.key === Qt.Key_Space && browser.selected && !text) {
                    browser.inspectRequested(browser.selected.number)
                    event.accepted = true
                }
            }
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
        }
        Label {
            visible: browser.confirming
            text: qsTr("Clear history?")
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
        ToolButton {
            objectName: "historyCancel"
            visible: browser.confirming
            text: qsTr("Cancel")
            onClicked: {
                browser.confirming = false
                search.forceActiveFocus()
            }
        }
        ToolButton {
            objectName: "historyClear"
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
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        enabled: !browser.confirming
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
            text: browser.entries.length ? qsTr("No matches") : qsTr("No calculations yet")
            color: Qt.alpha(browser.ink, 0.7)
        }
        delegate: AbstractButton {
            id: entry
            required property int index
            required property var modelData
            objectName: "historyRow-" + modelData.number
            width: list.width
            height: Math.round(56 * browser.unit)
            padding: 6 * browser.unit
            focusPolicy: Qt.NoFocus
            onPressAndHold: {
                list.currentIndex = index
                browser.inspectRequested(modelData.number)
            }
            onClicked: {
                list.currentIndex = index
                browser.recallRequested(modelData.number)
            }
            background: Rectangle {
                radius: 4 * browser.unit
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
                    font.bold: true
                    font.pixelSize: 16 * browser.unit
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        enabled: !!browser.selected && !browser.confirming
        spacing: 3 * browser.unit
        component Action: AbstractButton {
            id: action
            property bool highlighted: false
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredWidth: 1
            Layout.preferredHeight: 38 * browser.unit
            padding: 4 * browser.unit
            background: Rectangle {
                radius: 4 * browser.unit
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
            focusPolicy: Qt.NoFocus
        }
        Action {
            objectName: "historyInspect"
            text: qsTr("Inspect")
            onClicked: browser.inspectRequested(browser.selected.number)
        }
        Action {
            objectName: "historyCopy"
            text: (browser.selected && browser.copied === browser.selected.number ? "✓ " : "") + qsTr("Copy")
            onClicked: browser.copyResult()
        }
        Action {
            objectName: "historyRecall"
            text: qsTr("Recall")
            highlighted: true
            onClicked: browser.recallRequested(browser.selected.number)
        }
    }
}
