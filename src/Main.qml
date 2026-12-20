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
    color: win.panel

    Material.theme: win.light ? Material.Light : Material.Dark
    Material.accent: win.accent
    Material.background: win.panel
    Material.foreground: win.ink

    // Qt exposes layoutDirection at runtime but omits it from QQmlApplication metadata.
    // qmllint disable missing-property
    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // qmllint enable missing-property

    property string shift: ""
    property bool second: false
    property bool hyperbolic: false
    readonly property var prefs: backend.options
    readonly property bool classic: prefs.colors !== 0
    readonly property bool light: !classic && theme.light
    readonly property color panel: classic ? (prefs.colors === 1 ? "#111b24" : "#151311") : theme.background
    readonly property color ink: classic ? "#edeef0" : theme.foreground
    readonly property color accent: classic ? cyan : theme.accent
    readonly property color accentInk: classic ? panel : theme.accentForeground
    readonly property color displaySurface: Qt.tint(panel, Qt.alpha(ink, light ? 0.055 : 0.04))
    readonly property real keyRadius: scaled(5)
    Loader {
        id: tap
        objectName: "tapLoader"
        readonly property var sound: item
        // Offscreen tests and previews have no desktop audio session.
        active: win.prefs.sounds && Qt.platform.pluginName !== "offscreen"
        source: "KeySound.qml"
    }
    readonly property color lavender: prefs.colors === 2 ? "#ff975b" : win.light ? "#6344a5" : "#c2adff"
    readonly property color cyan: prefs.colors === 2 ? "#89c7ff" : win.light ? "#006c75" : "#67e4e9"
    readonly property var leftKeys: ({
        sin:"asin", cos:"acos", tan:"atan", sqrt:"square", "^":"ten", inv:"exp",
        enter:"angle", sign:"pi", swap:"roll", back:"clear"
    })
    readonly property var rightKeys: ({
        sqrt:"root", "^":"log", inv:"ln", enter:"hyp", sign:"euler", e:"undo"
    })
    readonly property var labels: ({
        "copy":"CPY", "paste":"PST", "logx":"LOGₓ", "random":"RND", ".":prefs.swap ? "," : ".", "undo":"UNDO", "redo":"REDO", "clear":"CLEAR",
        "back":"⌫", "angle":backend.degrees?"RAD":"DEG", "hyp":"HYP", "roll":"ROLL",
        "swap":"x↔y", "over":"OVER", "drop":"DROP", "sign":"±", "enter":"ENTER",
        "sqrt":"√x", "square":"x²", "inv":"1/x", "pi":"π", "^":"yˣ", "fact":"x!",
        "exp":"eˣ", "ten":"10ˣ", "root":"ˣ√y", "euler":"e", "left":"←", "right":"→",
        "second":"2nd", "e":"EEX", "*":"×", "/":"÷", "-":"−", "space":"SPC", "menu":"☰"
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
    }
    function run(k: string) {
        if (tap.sound) tap.sound.play()
        if (k === "menu") { resetModes(); settings.open(); return }
        if (k === "cancel") { resetModes(); return }
        if (k === "second") {
            const next = !second
            resetModes()
            second = next
            return
        }
        if (k === "left" || k === "right") {
            second = false
            shift = shift === k ? "" : k
            return
        }
        let action = mapped(k, shift)
        if (action === "hyp") {
            shift = ""
            hyperbolic = !hyperbolic
            return
        }
        if (shift === "left" && /^[A-F]$/.test(action)) action = "sto" + action
        resetModes()
        backend.press(action)
        stack.positionViewAtBeginning()
    }
    Shortcut { sequence: "F1"; enabled: !help.visible; onActivated: settings.visible ? settings.close() : win.run("menu") }
    Shortcut { sequence: "?"; enabled: !settings.visible; onActivated: help.visible ? help.close() : help.open() }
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
            enabled: !help.visible && !settings.visible
            onActivated: win.run(win.bindings[modelData] || modelData)
        }
    }

    component PadRow: RowLayout {
        id: row
        // Calculator keys keep their physical order in every language.
        LayoutMirroring.enabled: false
        LayoutMirroring.childrenInherit: true
        required property string keys
        readonly property var commands: keys.split(" ")
        property bool legends: false
        property bool large: false
        property bool registers: false
        property bool topRow: false
        spacing: win.scaled(3)
        Layout.preferredHeight: win.scaled(legends ? 46 : topRow ? (registers && win.prefs.memory ? 30 : 24) : 38)
        Layout.minimumHeight: Layout.preferredHeight
        Layout.maximumHeight: Layout.preferredHeight
        Repeater {
            model: row.commands.length
            delegate: AbstractButton {
                id: key
                required property int index
                readonly property string modelData: row.commands[index]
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
                    readonly property color pigment: key.arrow ? key.tint
                        : key.op || key.hovered ? win.accent : win.ink
                    readonly property real strength: key.down && win.prefs.highlights ? 0.36
                        : key.hovered ? 0.24 : key.op ? 0.19 : key.arrow ? 0.13
                        : row.registers ? 0 : row.large && key.index > 0 ? 0.14 : 0.07
                    radius: key.op ? height / 2 : win.keyRadius
                    y: key.topPadding
                    height: key.height - key.topPadding
                    color: key.selected ? key.tint : key.primary ? win.accent
                        : Qt.tint(win.panel, Qt.alpha(pigment, strength))
                    Rectangle {
                        visible: row.registers
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: win.scaled(2)
                        color: win.accent
                        opacity: win.shift === "left" ? 1 : 0.28
                    }
                    border.color: key.down && win.prefs.highlights ? win.ink : "transparent"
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
                            fillColor: key.selected ? win.panel : key.tint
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
                        color: key.primary ? win.accentInk
                               : key.shifted ? (win.shift === "left" ? win.lavender : win.cyan)
                               : key.op || row.registers ? win.accent : win.ink
                        font.pixelSize: win.scaled(row.large && key.text.length < 3 ? 20 : 12)
                        font.weight: row.large && !key.op ? Font.Medium : Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        fontSizeMode: Text.Fit
                    }
                    Label {
                        visible: row.registers && win.prefs.memory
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
            Column {
                spacing: win.scaled(2)
                Repeater {
                    model: 3
                    Rectangle {
                        required property int index
                        width: win.scaled(8 + index * 3)
                        height: win.scaled(2)
                        color: win.accent
                    }
                }
            }
            Label {
                text: backend.rows.length - (backend.editing ? 1 : 0)
                font.bold: true
            }
            Label {
                text: (backend.degrees ? "DEG" : "RAD") + (win.second ? "  2nd" : "") + (win.hyperbolic ? "  HYP" : "")
                leftPadding: win.scaled(6)
                font.pixelSize: win.scaled(11)
                font.bold: true
                color: win.accent
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                objectName: "stackStatus"
                readonly property bool dragging: swipe.active && swipe.horizontal && Math.abs(swipe.translation.x) > 5
                opacity: dragging && !swipe.ready ? 0.6 : 1
                text: dragging ? swipe.hint : backend.error || (win.shift === "left" ? qsTr("Store A–F") : backend.editing ? qsTr("Entry") : "")
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: win.scaled(80)
            radius: win.keyRadius
            color: win.displaySurface
            // Observe the whole display without taking vertical flicks from the list.
            Item {
                anchors.fill: parent
                z: 1
                PointHandler {
                    id: swipe
                    target: null
                    readonly property bool horizontal: Math.abs(translation.x) > 1.5 * Math.abs(translation.y)
                    readonly property bool ready: horizontal && Math.abs(translation.x) >= 32
                    readonly property bool undoing: translation.x > 0
                    readonly property bool available: undoing ? backend.canUndo : backend.canRedo
                    readonly property string hint: undoing
                        ? (available ? qsTr("Undo →") : qsTr("Nothing to undo"))
                        : (available ? qsTr("← Redo") : qsTr("Nothing to redo"))
                    onGrabChanged: (transition, eventPoint) => {
                        if (transition === PointerDevice.GrabTransition.UngrabPassive && ready && available)
                            win.run(undoing ? "undoEntry" : "redoEntry")
                    }
                }
            }
            ListView {
                id: stack
                readonly property string typeface: ["iA Writer Mono S", "Liberation Mono"].find(
                    family => Qt.fontFamilies().includes(family)) || "monospace"
                anchors.fill: parent
                anchors.margins: win.scaled(5)
                clip: true
                verticalLayoutDirection: ListView.BottomToTop
                objectName: "stack"
                readonly property int levels: Math.max(1, Math.floor(height / (18.5 * win.uiScale)))
                model: Math.max(levels, backend.rows.length)

                component StackText: Label {
                    Layout.fillHeight: true
                    Layout.minimumWidth: 0
                    verticalAlignment: Text.AlignVCenter
                    font.family: stack.typeface
                    font.pixelSize: win.scaled(17)
                    font.letterSpacing: 0.5 * win.uiScale
                    fontSizeMode: Text.HorizontalFit
                    color: win.ink
                }

                delegate: Rectangle {
                    id: level
                    required property int index
                    readonly property bool entering: backend.editing && index === 0
                    width: stack.width
                    height: stack.height / stack.levels
                    radius: win.scaled(3)
                    color: index === 0 ? Qt.alpha(win.accent, 0.14)
                         : index % 2 === 0 ? Qt.alpha(win.ink, 0.055) : "transparent"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: win.scaled(4)
                        anchors.rightMargin: win.scaled(4)
                        StackText {
                            text: level.entering ? "›" : level.index + (backend.editing ? 0 : 1)
                            Layout.preferredWidth: win.scaled(24)
                            horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: win.scaled(level.entering ? 16 : 12)
                            color: level.index || win.light ? win.ink : win.accent
                            opacity: level.index ? 0.65 : 1
                        }
                        Rectangle {
                            Layout.fillHeight: true
                            Layout.preferredWidth: win.scaled(level.index ? 1 : 3)
                            color: level.index ? Qt.alpha(win.ink, 0.14) : win.accent
                        }
                        StackText {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignRight
                            font.bold: level.index === 0
                            color: level.index || win.light ? win.ink : win.accent
                            text: (backend.rows[backend.rows.length-1-level.index] ?? (level.index ? "" : "0"))
                                  + (level.entering ? "_" : "")
                        }
                    }
                }
            }
        }
        PadRow { keys: win.second ? "copy paste mod fact logx random" : "A B C D E F"; topRow: true; registers: !win.second }
        PadRow { keys: "sin cos tan sqrt ^ inv"; legends: true }
        PadRow { keys: "enter sign e swap back"; legends: true }
        PadRow { keys: "second 7 8 9 /"; large: true }
        PadRow { keys: "left 4 5 6 *"; large: true }
        PadRow { keys: "right 1 2 3 -"; large: true }
        PadRow { keys: "menu 0 . space +"; large: true }
    }
    Popup {
        id: settings
        objectName: "settings"
        anchors.centerIn: Overlay.overlay
        width: Math.min(win.scaled(370), win.width - win.scaled(16))
        height: Math.min(win.scaled(490), win.height - win.scaled(16))
        modal: true
        focus: true
        padding: win.scaled(12)
        font.pixelSize: win.scaled(14)
        property string page: ""
        onClosed: page = ""
        readonly property var formats: [qsTr("Standard"), qsTr("Fixed"), qsTr("Scientific"), qsTr("Engineering")]
        readonly property var schemes: ["Omarchy", "48G", "48SX"]
        readonly property var actions: [
            ["group", qsTr("Show commas")], ["swap", qsTr("Swap . and ,")],
            ["notation", qsTr("Notation"), formats[win.prefs.notation]],
            win.prefs.notation === 0
                ? ["significant", qsTr("Significant digits"), win.prefs.significant, 1, 20]
                : ["places", qsTr("Decimal places"), win.prefs.places, 0, 15],
            ["colors", qsTr("Colors"), schemes[win.prefs.colors]],
            ["sounds", qsTr("Sounds")], ["highlights", qsTr("Tap highlights")],
            ["memory", qsTr("Show memory values")],
            ["tips", qsTr("Tips and tricks"), "›"], ["help", qsTr("Shortcuts"), "›"],
            ["support", qsTr("Support"), "›"], ["about", qsTr("About RPN Calc"), "›"]
        ]
        function choose(name: string) {
            if (name === "help") { close(); help.open(); return }
            if (["tips","support","about"].includes(name)) { page = name; return }
            const count = ({notation: 4, colors: 3})[name]
            const value = win.prefs[name]
            backend.configure(name, count ? (value + 1) % count : !value)
        }
        background: Rectangle { color: win.panel; radius: theme.radius; border.color: win.accent }
        contentItem: ColumnLayout {
            spacing: win.scaled(3)
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            RowLayout {
                Label { text: qsTr("Menu"); font.bold: true; Layout.fillWidth: true }
                ToolButton {
                    text: settings.page ? qsTr("Back") : qsTr("Done")
                    onClicked: settings.page ? settings.page = "" : settings.close()
                }
            }
            Repeater {
                model: settings.actions.length
                delegate: AbstractButton {
                    id: option
                    required property int index
                    readonly property var modelData: settings.actions[index]
                    objectName: "option-" + modelData[0]
                    readonly property bool numeric: modelData.length === 5
                    visible: !settings.page
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: win.scaled(30)
                    horizontalPadding: win.scaled(7)
                    onClicked: {
                        if (!numeric) settings.choose(modelData[0])
                    }
                    component StepKey: AbstractButton {
                        id: stepKey
                        required property int step
                        objectName: option.modelData[0] + (step > 0 ? "-plus" : "-minus")
                        visible: option.numeric
                        enabled: visible && (step > 0 ? option.modelData[2] < option.modelData[4]
                                                     : option.modelData[2] > option.modelData[3])
                        Layout.fillHeight: true
                        Layout.preferredWidth: win.scaled(32)
                        onClicked: backend.configure(option.modelData[0], option.modelData[2] + step)
                        contentItem: Label {
                            text: stepKey.step > 0 ? "+" : "−"
                            color: win.accent
                            font.bold: true
                            opacity: stepKey.enabled ? 1 : 0.35
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                    background: Rectangle {
                        color: Qt.tint(win.panel, Qt.alpha(win.ink, option.hovered ? 0.15 : 0.05))
                        radius: Math.min(4, theme.radius)
                    }
                    contentItem: RowLayout {
                        Label { text: option.modelData[1]; Layout.fillWidth: true; fontSizeMode: Text.Fit }
                        StepKey { step: -1 }
                        Label {
                            color: win.accent
                            text: option.modelData[2] ?? (win.prefs[option.modelData[0]] ? "✓" : "–")
                            Layout.minimumWidth: option.numeric ? win.scaled(20) : implicitWidth
                            horizontalAlignment: Text.AlignHCenter
                        }
                        StepKey { step: 1 }
                    }
                }
            }
            ScrollView {
                visible: settings.page !== ""
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                id: details
                Label {
                    width: details.availableWidth
                    wrapMode: Text.Wrap
                    lineHeight: 1.25
                    text: settings.page === "tips" ? qsTr("Swipe right on the stack to undo and left to redo.") + "\n\n"
                        + qsTr("Press ← then A–F to store x. Tap the letter to recall it.") + "\n\n"
                        + qsTr("Separate numbers with SPC. ENTER finishes the line or duplicates x when idle.") + "\n\n"
                        + qsTr("Type a depth, then ← and x↔y to roll that level to the top.") + "\n\n"
                        + qsTr("Use ± after EEX for a negative exponent. LOGₓ takes y then base x.")
                        : settings.page === "support" ? qsTr("Press ? for shortcuts. To report a problem, include the key sequence, angle mode, expected result and actual result in the project issue tracker.")
                        : qsTr("RPN Calc %1").arg(Qt.application.version) + "\n\n" + qsTr("A scientific RPN calculator for Omarchy. Built with Qt and MPFR. MIT license.")
                }
            }
            RowLayout {
                visible: !settings.page
                Repeater {
                    model: ["over", "drop", "%", "undo", "redo"]
                    delegate: AbstractButton {
                        id: quickKey
                        required property string modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: win.scaled(30)
                        text: win.label(modelData)
                        onClicked: { settings.close(); win.run(modelData) }
                        contentItem: Label {
                            text: quickKey.text
                            color: win.accent
                            font.pixelSize: win.scaled(11)
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }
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
        background: Rectangle { color: win.panel; radius: theme.radius; border.color: win.accent }
        contentItem: ColumnLayout {
            spacing: win.scaled(5)
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label { text: qsTr("Shortcuts"); font.bold: true; color: win.accent }
            Repeater {
                model: [
                    ["3 Enter 4 +",qsTr("Example → 7")],
                    ["Enter",qsTr("Push or duplicate")],
                    ["Space", "SPC"],
                    ["F1", qsTr("Menu")],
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
                    Label { text: modelData[0]; color: win.accent }
                    Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; text: modelData[1]; wrapMode: Text.Wrap }
                }
            }
        }
    }
}
