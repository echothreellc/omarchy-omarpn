import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

ApplicationWindow {
    id: win
    readonly property int designWidth: 320
    readonly property int designHeight: 530
    width: designWidth
    height: designHeight

    // Keep compact keys legible. Extra height in narrow tiles goes to the stack.
    readonly property real uiScale: Math.max(1, Math.min(width / designWidth, height / designHeight))
    function scaled(pixels: real): int {
        return Math.round(pixels * uiScale)
    }
    font.pixelSize: scaled(14)

    // Let Hyprland see a fixed-size utility at map time, then allow resizing.
    property bool initialSize: Qt.platform.pluginName.startsWith("wayland")
    minimumWidth: initialSize ? designWidth : 292
    minimumHeight: initialSize ? designHeight : 470
    maximumWidth: initialSize ? designWidth : 16777215
    maximumHeight: initialSize ? designHeight : 16777215
    onFrameSwapped: if (initialSize) initialSize = false
    visible: true
    title: "RPN Calc"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    property string shift: ""
    property bool second: false
    property bool hyperbolic: false
    property bool storing: false
    readonly property color lavender: theme.light ? "#6344a5" : "#c2adff"
    readonly property color cyan: theme.light ? "#006c75" : "#67e4e9"
    readonly property var leftKeys: ({
        sin:"asin", cos:"acos", tan:"atan", sqrt:"square", "^":"ten", inv:"exp",
        enter:"angle", sign:"pi", swap:"roll", back:"clear"
    })
    readonly property var rightKeys: ({
        sqrt:"root", "^":"log", inv:"ln", enter:"hyp", sign:"euler", e:"undo"
    })
    readonly property var labels: ({
        "copy":qsTr("Copy"), "paste":qsTr("Paste"), "undo":"UNDO", "redo":"REDO", "clear":"CLEAR",
        "back":"⌫", "angle":backend.degrees?"RAD":"DEG", "hyp":"HYP", "roll":"ROLL",
        "swap":"x↔y", "over":"OVER", "drop":"DROP", "sign":"±", "enter":"ENTER",
        "sqrt":"√x", "square":"x²", "inv":"1/x", "pi":"π", "^":"yˣ", "fact":"x!",
        "exp":"eˣ", "ten":"10ˣ", "root":"ˣ√y", "euler":"e", "left":"←", "right":"→",
        "second":"2nd", "store":"STO", "e":"EEX", "*":"×", "/":"÷", "-":"−", "space":"SPC", "?":"⚙"
    })
    function label(k: string): string {
        return labels[k] || k.toUpperCase()
    }
    function mapped(k: string, side: string): string {
        const map = side === "left" ? leftKeys : rightKeys
        let action = side ? (map[k] || k) : k
        if (hyperbolic && /^(a?sin|a?cos|a?tan)$/.test(action)) action += "h"
        return action
    }
    function resetModes() {
        shift = ""
        second = false
        hyperbolic = false
        storing = false
    }
    function run(k: string) {
        if (k === "?") { help.open(); return }
        if (k === "cancel") { resetModes(); return }
        if (k === "second") {
            const next = !second
            resetModes()
            second = next
            return
        }
        if (k === "left" || k === "right") {
            second = storing = false
            shift = shift === k ? "" : k
            return
        }
        let action = mapped(k, shift)
        if (action === "hyp") {
            shift = ""
            hyperbolic = !hyperbolic
            return
        }
        if (action === "store") { resetModes(); storing = true; return }
        if (storing && /^[A-F]$/.test(action)) action = "sto" + action
        resetModes()
        backend.press(action)
        stack.positionViewAtBeginning()
    }
    Shortcut { sequence: "?"; onActivated: help.visible ? help.close() : help.open() }
    Shortcut { sequence: "Q"; onActivated: Qt.quit() }
    readonly property var bindings: ({
        "Return":"enter","Enter":"enter","Space":"space","Left":"left","Right":"right","Esc":"cancel","F2":"second","Backspace":"back","Delete":"drop",
        "Ctrl+Z":"undo","Ctrl+Shift+Z":"redo","Ctrl+C":"copy","Ctrl+V":"paste",
        "X":"swap","N":"sign","E":"e","P":"pi","R":"sqrt","S":"sin","C":"cos","T":"tan",
        "Ctrl+Delete":"clear",",":"."
    })
    Instantiator {
        model: Object.keys(win.bindings).concat("0123456789.+-*/^%".split(""))
        delegate: Shortcut {
            required property string modelData
            sequence: modelData
            enabled: !help.visible
            onActivated: win.run(win.bindings[modelData] || modelData)
        }
    }

    component PadRow: RowLayout {
        id: row
        // Calculator keys keep their physical order in every language.
        LayoutMirroring.enabled: false
        LayoutMirroring.childrenInherit: true
        required property string keys
        property bool legends: false
        property bool large: false
        property bool registers: false
        spacing: win.scaled(3)
        Layout.preferredHeight: win.scaled(legends ? 46 : registers ? 30 : 38)
        Layout.minimumHeight: Layout.preferredHeight
        Layout.maximumHeight: Layout.preferredHeight
        Repeater {
            model: row.keys.split(" ")
            delegate: AbstractButton {
                id: key
                required property string modelData
                required property int index
                objectName: modelData
                readonly property bool arrow: modelData === "left" || modelData === "right"
                readonly property color tint: modelData === "left" ? win.lavender : win.cyan
                readonly property bool selected: arrow && win.shift === modelData
                readonly property bool primary: modelData === "enter" || (modelData === "second" && win.second)
                readonly property string command: win.mapped(modelData, win.shift)
                readonly property bool shifted: command !== modelData
                readonly property bool op: ["+","-","*","/"].includes(modelData)
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: win.scaled(modelData === "enter" ? 210 : 100)
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                focusPolicy: Qt.NoFocus
                topPadding: row.legends ? win.scaled(15) : 0
                text: win.label(command)
                Row {
                    visible: row.legends
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: win.scaled(4)
                    Repeater {
                        model: ["left", "right"]
                        delegate: Label {
                            required property string modelData
                            readonly property bool leftSide: modelData === "left"
                            visible: !!(leftSide ? win.leftKeys : win.rightKeys)[key.modelData]
                            text: win.label(win.mapped(key.modelData, modelData))
                            color: leftSide ? win.lavender : win.cyan
                            font.pixelSize: win.scaled(10)
                            font.bold: true
                        }
                    }
                }
                onClicked: win.run(modelData)
                background: Rectangle {
                    radius: theme.radius
                    y: key.topPadding
                    height: key.height - key.topPadding
                    color: key.selected ? key.tint
                           : key.primary ? theme.accent : Qt.tint(theme.background,
                        Qt.alpha(key.op || key.hovered ? theme.accent : theme.foreground,
                                 key.down ? 0.36 : key.hovered ? 0.24 : key.op ? 0.16 : row.large ? 0.11 : 0.055))
                    border.color: key.down ? theme.foreground : "transparent"
                }
                Loader {
                    active: key.arrow
                    anchors.centerIn: parent
                    sourceComponent: Shape {
                        width: 12
                        height: 12
                        scale: win.uiScale
                        rotation: key.modelData === "left" ? 180 : 0
                        ShapePath {
                            strokeColor: "transparent"
                            fillColor: key.selected ? theme.background : key.tint
                            PathSvg { path: "M0 3 H6 V0 L12 6 L6 12 V9 H0 Z" }
                        }
                    }
                }
                contentItem: ColumnLayout {
                    spacing: 0
                    Label {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: !key.arrow
                        text: key.text
                        color: key.primary ? theme.accentForeground
                               : key.shifted ? (win.shift === "left" ? win.lavender : win.cyan)
                               : key.op || row.registers ? theme.accent : theme.foreground
                        font.pixelSize: win.scaled(row.large && key.text.length < 3 ? 18 : 12)
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        fontSizeMode: Text.Fit
                    }
                    Label {
                        visible: row.registers
                        Layout.fillWidth: true
                        text: row.registers ? backend.memory[key.index] : ""
                        bottomPadding: win.scaled(2)
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        font.pixelSize: win.scaled(11)
                        opacity: 0.75
                    }
                }
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        // Limit horizontal stretch on ultrawide displays.
        width: Math.min(win.scaled(640), parent.width - 2 * win.scaled(8))
        height: parent.height - 2 * win.scaled(8)
        spacing: win.scaled(3)
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true
        RowLayout {
            Label { text: (backend.degrees ? "DEG" : "RAD") + (win.hyperbolic ? "  HYP" : "") + "   /   " + backend.rows.length; font.bold: true; color: theme.accent }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                text: backend.error || (win.storing ? qsTr("Choose memory A–F") : backend.editing ? qsTr("Entry") : "")
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: win.scaled(80)
            radius: theme.radius
            color: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.035))
            ListView {
                id: stack
                DragHandler {
                    target: null
                    yAxis.enabled: false
                    onActiveChanged: {
                        if (!active && Math.abs(activeTranslation.x) > 60)
                            win.run(activeTranslation.x < 0 ? "undo" : "redo")
                    }
                }
                anchors.fill: parent
                anchors.margins: win.scaled(5)
                clip: true
                verticalLayoutDirection: ListView.BottomToTop
                objectName: "stack"
                readonly property int extra: win.scaled(6)
                readonly property int levels: Math.max(1, Math.floor((height - extra) / (20 * win.uiScale)))
                model: Math.max(levels, backend.rows.length)
                delegate: RowLayout {
                    required property int index
                    width: stack.width
                    height: (stack.height - stack.extra) / stack.levels + (index === 0 ? stack.extra : 0)
                    Label {
                        text: index+1
                        opacity: 0.6
                        Layout.preferredWidth: win.scaled(30)
                    }
                    Label {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        horizontalAlignment: Text.AlignRight
                        verticalAlignment: Text.AlignVCenter
                        font.family: "monospace"
                        font.pixelSize: win.scaled(index ? 15 : 21)
                        fontSizeMode: Text.Fit
                        color: index ? theme.foreground : theme.accent
                        text: backend.rows[backend.rows.length-1-index] ?? (index ? "" : "0")
                    }
                }
            }
        }
        PadRow { keys: win.second ? "store over drop fact copy paste" : "A B C D E F"; registers: !win.second }
        PadRow { keys: win.second ? "undo redo clear % angle ?" : "sin cos tan sqrt ^ inv"; legends: !win.second }
        PadRow { keys: "enter sign e swap back"; legends: !win.second }
        PadRow { keys: "second 7 8 9 /"; large: true }
        PadRow { keys: "left 4 5 6 *"; large: true }
        PadRow { keys: "right 1 2 3 -"; large: true }
        PadRow { keys: "? 0 . space +"; large: true }
    }
    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: Math.min(win.scaled(400), win.width - win.scaled(20))
        padding: win.scaled(12)
        font.pixelSize: win.scaled(14)
        background: Rectangle { color: theme.background; radius: theme.radius; border.color: theme.accent }
        contentItem: ColumnLayout {
            spacing: win.scaled(5)
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label { text: qsTr("Shortcuts"); font.bold: true; color: theme.accent }
            Repeater {
                model: [
                    ["3 Enter 4 +",qsTr("Example → 7")],
                    ["Enter",qsTr("Push or duplicate")],
                    ["Space", "SPC"],
                    ["← / → / F2", "←   /   →   /   2nd"],
                    ["0–9 . , E N",qsTr("Number, exponent, sign")],
                    ["+ − * / ^ %",qsTr("Arithmetic")],
                    ["X / P / R",qsTr("Swap / π / square root")],
                    ["S C T", "sin   cos   tan"],
                    ["Backspace / Del",qsTr("Erase / drop")],
                    ["Ctrl+Del",qsTr("Clear stack")],
                    ["Ctrl+Z / Ctrl+Shift+Z",qsTr("Undo / redo")],
                    ["Ctrl+C / Ctrl+V",qsTr("Copy / paste")],
                    ["? / Esc / Q",qsTr("Help / close / quit")]
                ]
                delegate: RowLayout {
                    required property var modelData
                    Label { text: modelData[0]; color: theme.accent }
                    Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; text: modelData[1]; wrapMode: Text.Wrap }
                }
            }
        }
    }
}
