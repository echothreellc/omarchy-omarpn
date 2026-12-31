import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: guide
    objectName: "help"
    required property real scaleFactor
    required property bool rtl
    required property color ink
    required property color panel
    required property color accent
    required property real radius
    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    width: Math.min(400 * scaleFactor, Overlay.overlay.width - 16)
    height: Math.min(500 * scaleFactor, Overlay.overlay.height - 16)
    padding: Math.round(12 * scaleFactor)
    font.pixelSize: Math.round(14 * scaleFactor)
    background: Rectangle { color: guide.panel; radius: guide.radius; border.color: guide.accent }

    function shortcutLabel(label: string): string {
        return Qt.platform.os === "osx" ? label.replace(/Ctrl\+Shift\+/g, "⌘⇧").replace(/Ctrl\+/g, "⌘") : label
    }

    // Each section contains [key legends, description, optional example].
    readonly property var sections: [
        [qsTr("RPN introduction"), [
            ["3 + 4", qsTr("In RPN, enter the numbers first. ENTER puts 3 on the stack. Type 4 and press + to add them."), "3 ENTER 4 +  ⇒  7"],
            ["9 − 2", qsTr("Order matters. The second number (x) is subtracted from the first (y)."), "9 ENTER 2 −  ⇒  7"],
            ["12 ÷ 4", qsTr("Division also uses y then x. Divide 12 by 4 to get 3."), "12 ENTER 4 ÷  ⇒  3"],
            ["(3 + 4) × 5", qsTr("The sum stays on the stack. Multiply that 7 by 5 without typing 7 again."), "3 ENTER 4 + 5 ×  ⇒  35"],
            ["(3 + 4) × (2 + 1)", qsTr("The stack holds 7 while you add 2 and 1. Press × to multiply the two sums, 7 and 3."), "3 ENTER 4 + 2 ENTER 1 + ×  ⇒  21"]
        ]],
        [qsTr("Stack and entry"), [
            ["ENTER · SPC", qsTr("Finish the line or duplicate x. SPC separates numbers."), "6 ENTER ENTER  ⇒  6  6"],
            ["x↔y", qsTr("Swap the top two numbers. x is on top, y is below it."), "3 ENTER 4 x↔y  ⇒  4  3"],
            ["OVER · ← 7", qsTr("Copy y to the top."), "3 ENTER 4 ← 7  ⇒  3  4  3"],
            ["DROP · ← 8", qsTr("Discard the entry or remove x."), "3 ENTER 4 ← 8  ⇒  3"],
            ["ROLL · → x↔y", qsTr("Enter a depth to move that level to the top."), "1 SPC 2 SPC 3 SPC 3 → x↔y  ⇒  2  3  1"],
            ["⌫ · CLEAR · ← ⌫", qsTr("Erase one digit. Left shift clears the whole stack."), "42 ⌫  ⇒  4"],
            ["EEX · ← SPC", qsTr("Enter an exponent. Use ± to change its sign."), "3 ← SPC 4 ENTER  ⇒  30000"],
            ["% · ← 9", qsTr("Calculate x percent of y and keep y."), "80 ENTER 15 ← 9 +  ⇒  92"]
        ]],
        [qsTr("Scientific functions"), [
            ["DEG / RAD / GRAD · F4", qsTr("Choose degrees, radians or gradians."), "DEG  ⇒  RAD"],
            ["SIN · COS · TAN", qsTr("Left shift selects the inverse function."), "DEG   1 ← SIN  ⇒  90"],
            ["HYP · → ENTER", qsTr("Use hyperbolic functions. Add left shift for their inverses."), "0 → ENTER COS  ⇒  1"],
            ["√x · x² · ˣ√y", qsTr("Left squares x. Right takes the xth root of y."), "8 ENTER 3 → √x  ⇒  2"],
            ["yˣ · 10ˣ · LOG", qsTr("Raise y to x. Left raises 10 to x. Right takes the base-10 log."), "2 ENTER 3 yˣ  ⇒  8"],
            ["1/x · eˣ · LN", qsTr("Take the reciprocal. Left gives e to the power x. Right gives the natural log."), "1 → 1/x  ⇒  0"],
            ["± · π · e", qsTr("Change sign. Left enters π and right enters Euler’s number."), "← ±  ⇒  3.14159…"],
            ["→Q · →Qπ · EVAL", qsTr("Show a fraction, a multiple of π, or the decimal value."), "1 SPC 3 ÷ → 7  ⇒  1/3"],
            ["MOD · 2nd C", qsTr("Find the remainder of y divided by x."), "17 ENTER 5 2nd C  ⇒  2"],
            ["x! · 2nd D", qsTr("Calculate the factorial of x."), "5 2nd D  ⇒  120"],
            ["LOGₓ · 2nd E", qsTr("Find the logarithm of y to base x."), "8 ENTER 2 2nd E  ⇒  3"],
            ["RND · 2nd F", qsTr("Push a random number strictly between 0 and 1."), "2nd F  ⇒  0 < x < 1"]
        ]],
        [qsTr("Bases and conversions"), [
            ["BASE · BIN OCT DEC HEX", qsTr("Choose how words are displayed. Ordinary numbers stay decimal."), "#255d ENTER BASE HEX  ⇒  #FFh"],
            ["# · b o d h", qsTr("Start a word. Type a lowercase suffix or choose BASE after # for one number."), "DEC   #1010b ENTER  ⇒  #10d"],
            ["HEX · ← 1–6", qsTr("Enter hexadecimal A through F after # in HEX."), "HEX   # ← 6 ← 6 ENTER  ⇒  #FFh"],
            ["R→B · ← #", qsTr("Round x to an unsigned word at the current width."), "HEX   255 ← #  ⇒  #FFh"],
            ["B→R · → #", qsTr("Convert the visible bits to an ordinary decimal number."), "#FFh → #  ⇒  255"],
            ["STWS · RCWS", qsTr("Store a word size of 1–64 bits or recall it."), "8 BASE STWS  BASE RCWS  ⇒  8"],
            ["TSEC · ← .   TMSC · → .", qsTr("Push Unix time in seconds or milliseconds."), "HEX   ← . ← #  ⇒  #…h"]
        ]],
        [qsTr("Logic and bit operations"), [
            ["AND · OR · XOR", qsTr("Ordinary numbers use true or false. Zero is false. With #, compare each bit."), "2 ENTER 4 AND  ⇒  1"],
            ["AND · NAND", qsTr("Keep bits set in both words. Left shift inverts the result."), "DEC   #6 ENTER #3 AND  ⇒  #2d"],
            ["OR · NOR", qsTr("Keep bits set in either word. Left shift inverts the result."), "DEC   #6 ENTER #3 OR  ⇒  #7d"],
            ["XOR", qsTr("Keep bits that differ."), "DEC   #6 ENTER #3 XOR  ⇒  #5d"],
            ["NOT · ← XOR", qsTr("Invert every bit in a word or reverse a truth value."), "0 ← XOR  ⇒  1"],
            ["#B · → SHL", qsTr("Count the set bits in x. In binary, 1011 has three ones."), "DEC   #1011b → SHL  ⇒  #3d"],
            ["SHL · SHR", qsTr("Shift y left or right by x bits, filling with zeros."), "DEC   #3 ENTER 2 SHL  ⇒  #12d"],
            ["ROL · ROR", qsTr("Left shift then SHL or SHR rotates bits around the word."), "8 BASE STWS  HEX   #81 ENTER 1 ← SHL  ⇒  #3h"],
            ["ASR · → SHR", qsTr("Shift right, copying the highest bit into the gaps."), "8 BASE STWS  HEX   #80 ENTER 1 → SHR  ⇒  #C0h"],
            ["MASKL · MASKR", qsTr("Set x bits at the left or right end of an empty word."), "8 BASE STWS  HEX   4 ← BASE  ⇒  #F0h"],
            ["BSET · → AND", qsTr("Set bit x of y. The rightmost bit is 0."), "DEC   #0 ENTER 3 → AND  ⇒  #8d"],
            ["BCLR · → OR", qsTr("Clear bit x of y."), "DEC   #7 ENTER 1 → OR  ⇒  #5d"],
            ["BTST · → XOR", qsTr("Check whether bit x of y is set."), "DEC   #8 ENTER 3 → XOR  ⇒  #1d"]
        ]],
        [qsTr("Memory and history"), [
            ["A–F · ← A–F", qsTr("Store x with left shift. Tap the letter alone to recall it."), "42 ← A  A  ⇒  42"],
            ["CPY · PST", qsTr("Copy x or paste one or more numbers."), "5 ENTER 2nd A 2nd B  ⇒  5  5"],
            ["UNDO · ← x↔y", qsTr("Undo one keystroke. Swipe right for a whole entry or left to redo."), "56 ← x↔y  ⇒  5"]
        ]],
        [qsTr("Shortcuts"), [
            ["3 Enter 4 +",qsTr("Example → 7")],
            ["Enter",qsTr("Push or duplicate")],
            ["Space", "SPC"],
            ["F1", qsTr("OmaRPN introduction")],
            ["F3  B O D H", "BIN / OCT / DEC / HEX"],
            ["F4  D / R / G", "DEG / RAD / GRAD"],
            ["← SPC", "EEX"],
            ["HEX  #  ← 1–6", "A–F"],
            ["← / → / F2", "←   /   →   /   2nd"],
            ["F5",qsTr("Units")],
            ["F6",qsTr("Complex")],
            ["F6  E",qsTr("Enter complex number")],
            ["F6  I",qsTr("Imaginary unit")],
            ["F7",qsTr("Matrix")],
            ["F8",qsTr("Statistics")],
            ["F11",qsTr("Stack Inspector")],
            ["F12", qsTr("Settings")],
            ["RECT / POLAR", "R / P"],
            ["0–9 . , E N",qsTr("Number, exponent, sign")],
            ["+ − * / ^ %",qsTr("Arithmetic")],
            ["X / P / R",qsTr("Swap / π / square root")],
            ["S C T", "sin   cos   tan"],
            ["Backspace / Del",qsTr("Erase / drop")],
            [shortcutLabel("Ctrl+S") + " · ← 0", "STO"],
            [shortcutLabel("Ctrl+R") + " · → 0", "RCL"],
            ["← F12 · ← ☰", "VAR · A–F"],
            [shortcutLabel("Alt+M"),qsTr("Variables")],
            [shortcutLabel("Ctrl+F"),qsTr("Calculation history")],
            [shortcutLabel("Ctrl+0"),Qt.platform.os === "osx" ? qsTr("Reset window size and position") : qsTr("Reset window size")],
            [shortcutLabel("Ctrl+Del"),qsTr("Clear stack")],
            [shortcutLabel("Ctrl+Z / Ctrl+Shift+Z"),qsTr("Undo / redo")],
            [shortcutLabel("Ctrl+C / Ctrl+V"),qsTr("Copy / paste")],
            [shortcutLabel("? / Esc, Ctrl+G / Ctrl+Q"),qsTr("Help / close / quit")]
        ]]
    ]
    property int section: -1
    readonly property string query: search.text.trim().toLowerCase()
    readonly property bool atIndex: section < 0 && !query
    readonly property var entries: {
        if (!query) return section < 0 ? sections : sections[section][1]
        const matches = []
        for (const group of sections)
            for (const entry of group[1])
                if (entry.join(" ").toLowerCase().includes(query)) matches.push(entry)
        return matches
    }
    onClosed: {
        section = -1
        search.clear()
    }

    contentItem: ColumnLayout {
        Shortcut {
            sequences: ["Esc", "Ctrl+G"]
            enabled: guide.visible
            onActivated: {
                if (guide.section >= 0) guide.section = -1
                else if (search.text) search.clear()
                else guide.close()
            }
        }
        Shortcut { sequences: ["F1", "?"]; enabled: guide.visible; onActivated: guide.close() }
        spacing: 4 * guide.scaleFactor
        LayoutMirroring.enabled: guide.rtl
        LayoutMirroring.childrenInherit: true
        RowLayout {
            Label {
                Layout.fillWidth: true
                font.weight: Font.Medium
                text: guide.section < 0 ? qsTr("OmaRPN introduction") : guide.sections[guide.section][0]
                wrapMode: Text.Wrap
            }
            ToolButton {
                objectName: "referenceClose"
                text: qsTr("Close")
                onClicked: guide.close()
            }
        }
        TextField {
            id: search
            objectName: "referenceSearch"
            Layout.fillWidth: true
            visible: guide.section < 0
            placeholderTextColor: Qt.alpha(guide.ink, 0.7)
            placeholderText: qsTr("Search keys or functions")
            onAccepted: results.forceActiveFocus()
            Keys.onDownPressed: results.forceActiveFocus()
        }
        ToolButton {
            objectName: "referenceBack"
            visible: guide.section >= 0
            text: "‹  " + qsTr("Back")
            onClicked: {
                guide.section = -1
                results.forceActiveFocus()
            }
        }
        ListView {
            id: results
            objectName: "referenceList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: guide.entries
            onModelChanged: positionViewAtBeginning()
            ScrollBar.vertical: ScrollBar {}
            Keys.onReturnPressed: if (guide.atIndex) guide.section = currentIndex
            Keys.onEnterPressed: if (guide.atIndex) guide.section = currentIndex
            delegate: ItemDelegate {
                id: row
                required property var modelData
                required property int index
                objectName: "referenceRow-" + index
                width: ListView.view.width
                height: guide.atIndex ? Math.max(contentItem.implicitHeight + 8, Math.min(implicitHeight, results.height / guide.sections.length)) : implicitHeight
                font.weight: Font.Normal
                padding: (guide.atIndex ? 4 : 8) * guide.scaleFactor
                rightPadding: 12 * guide.scaleFactor
                highlighted: ListView.isCurrentItem && results.activeFocus
                onClicked: if (guide.atIndex) {
                    results.forceActiveFocus()
                    guide.section = index
                }
                contentItem: ColumnLayout {
                    spacing: 3 * guide.scaleFactor
                    RowLayout {
                        Label {
                            Layout.fillWidth: true
                            text: row.modelData[0]
                            color: guide.atIndex ? guide.ink : guide.accent
                            font.weight: Font.Normal
                            wrapMode: Text.Wrap
                        }
                        Label { visible: guide.atIndex; text: "›"; color: guide.accent }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: !guide.atIndex
                        text: typeof row.modelData[1] === "string" ? row.modelData[1] : ""
                        wrapMode: Text.Wrap
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: row.modelData[2] ?? ""
                        color: Qt.alpha(guide.ink, 0.82)
                        font.pixelSize: Math.round(13 * guide.scaleFactor)
                        wrapMode: Text.Wrap
                    }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: Qt.alpha(guide.accent, 0.18)
                }
            }
            Label {
                visible: results.count === 0
                anchors.centerIn: parent
                text: qsTr("No matching keys")
            }
        }
    }
}
