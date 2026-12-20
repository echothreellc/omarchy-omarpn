import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

ApplicationWindow {
    id: win
    readonly property int designWidth: 320
    readonly property int designHeight: 440
    readonly property int startupWidth: Math.round(designWidth * 1.3)
    readonly property int startupHeight: Math.round(designHeight * 1.3)
    width: startupWidth
    height: startupHeight

    // Keep compact keys legible. Extra height in narrow tiles goes to the stack.
    readonly property real uiScale: Math.max(1, Math.min(width / designWidth, height / designHeight))
    function scaled(pixels: real): int {
        return Math.round(pixels * uiScale)
    }
    font.pixelSize: scaled(14)

    // Let Hyprland see a fixed-size utility at map time, then allow resizing.
    property bool initialSize: Qt.platform.pluginName.startsWith("wayland")
    minimumWidth: initialSize ? startupWidth : 292
    minimumHeight: initialSize ? startupHeight : designHeight
    maximumWidth: initialSize ? startupWidth : 16777215
    maximumHeight: initialSize ? startupHeight : 16777215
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

    readonly property var screenData: calculator.display
    readonly property string radix: screenData.base
    readonly property string shift: screenData.shift
    readonly property bool second: screenData.second
    readonly property bool hyperbolic: screenData.hyperbolic
    readonly property var prefs: screenData.options
    readonly property bool light: theme.light
    readonly property color panel: theme.background
    readonly property color ink: theme.foreground
    readonly property color accent: theme.accent
    readonly property color accentInk: theme.accentForeground
    readonly property color displaySurface: Qt.tint(panel, Qt.alpha(ink, light ? 0.055 : 0.04))
    readonly property real keyRadius: scaled(5)
    readonly property color lavender: win.light ? "#6344a5" : "#c2adff"
    readonly property color cyan: win.light ? "#006c75" : "#67e4e9"
    readonly property var labels: ({
        "copy":"CPY", "paste":"PST", "logx":"LOGₓ", "random":"RND", ".":win.screenData.decimalComma ? "," : ".", "undo":"UNDO", "redo":"REDO", "clear":"CLEAR",
        "back":"⌫", "angle":win.screenData.degrees?"RAD":"DEG", "hyp":"HYP", "roll":"ROLL",
        "swap":"x↔y", "over":"OVER", "drop":"DROP", "sign":"±", "enter":"ENTER",
        "sqrt":"√x", "square":"x²", "inv":"1/x", "pi":"π", "^":"yˣ", "fact":"x!",
        "exp":"eˣ", "ten":"10ˣ", "root":"ˣ√y", "euler":"e", "left":"←", "right":"→",
        "second":"2nd", "e":"EEX", "*":"×", "/":"÷", "-":"−", "space":"SPC", "menu":"☰"
    })
    function label(k: string): string {
        if (k.startsWith("hex")) return k.slice(3)
        return labels[k] || k.toUpperCase()
    }
    function run(key: string) {
        if (calculator.press(key)) stack.positionViewAtBeginning()
        if (key === "menu") settings.open()
    }
    Shortcut { sequence: "F1"; enabled: !help.visible && !baseMenu.visible; onActivated: settings.visible ? settings.close() : win.run("menu") }
    Shortcut { sequence: "?"; enabled: !settings.visible && !baseMenu.visible; onActivated: help.visible ? help.close() : help.open() }
    Shortcut { sequence: "Q"; onActivated: Qt.quit() }
    readonly property var bindings: ({
        "Return":"enter","Enter":"enter","Space":"space","Left":"left","Right":"right","Esc":"cancel","F2":"second","Backspace":"back","Delete":"drop",
        "Ctrl+Z":"undo","Ctrl+Shift+Z":"redo","Ctrl+C":"copy","Ctrl+V":"paste",
        "X":"swap","N":"sign","E":"e","P":"pi","R":"sqrt","S":"sin","C":"cos","T":"tan",
        "Ctrl+Delete":"clear",",":"."
    })
    Shortcut {
        sequence: "F3"
        enabled: !help.visible && !settings.visible
        onActivated: baseMenu.visible ? baseMenu.close() : baseMenu.open()
    }
    property string shortcutKey: ""
    Timer {
        id: releaseShortcut
        interval: 45
        onTriggered: win.shortcutKey = ""
    }
    Instantiator {
        model: Object.keys(win.bindings).concat("0123456789.+-*/^%".split(""), ["A", "B", "D", "F"])
        delegate: Shortcut {
            required property string modelData
            sequence: modelData
            readonly property bool hexLetter: win.radix === "HEX" && /^[A-F]$/.test(modelData)
            enabled: !help.visible && !settings.visible && !baseMenu.visible
                     && (hexLetter || !["A", "B", "D", "F"].includes(modelData))
            onActivated: {
                const key = hexLetter ? "hex" + modelData : win.bindings[modelData] || modelData
                win.shortcutKey = key
                releaseShortcut.restart()
                win.run(key)
            }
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
        spacing: registers ? 0 : win.scaled(3)
        Layout.preferredHeight: win.scaled(legends ? 46 : topRow ? 24 : 38)
        Layout.minimumHeight: Layout.preferredHeight
        Layout.maximumHeight: Layout.preferredHeight
        Repeater {
            model: row.commands.length
            delegate: AbstractButton {
                id: key
                required property int index
                readonly property string modelData: row.commands[index]
                objectName: row.topRow && win.second ? command : modelData
                readonly property bool arrow: modelData === "left" || modelData === "right"
                readonly property color tint: modelData === "left" ? win.lavender : win.cyan
                readonly property bool selected: arrow && win.shift === modelData
                readonly property bool primary: modelData === "enter" || (modelData === "second" && win.second)
                readonly property string command: win.screenData.commands[modelData] ?? modelData
                readonly property bool hexDigit: digit && !!win.screenData.left[modelData]
                readonly property bool shifted: win.shift !== ""
                                                && !!win.screenData[win.shift][modelData]
                readonly property real faceOpacity: !enabled && row.legends ? 0.35 : shifted ? 0.68 : 1
                readonly property bool eraser: modelData === "back"
                readonly property bool decimal: modelData === "."
                readonly property bool digit: /^[0-9]$/.test(modelData)
                readonly property bool op: ["+","-","*","/"].includes(modelData)
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: win.scaled(modelData === "enter" ? 210 : 100)
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                enabled: !win.screenData.disabled.includes(modelData)
                opacity: enabled || row.legends ? 1 : 0.35
                focusPolicy: Qt.NoFocus
                topPadding: row.legends ? win.scaled(16) : 0
                text: row.topRow && win.second ? win.label(command)
                      : win.hyperbolic && ["sin", "cos", "tan"].includes(modelData)
                        ? win.label(modelData + "h") : win.label(modelData)
                Accessible.name: shifted ? win.label(command) : text
                Label {
                    visible: key.hexDigit
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.leftMargin: win.scaled(5)
                    anchors.topMargin: win.scaled(2)
                    text: key.hexDigit ? win.label(win.screenData.left[key.modelData]) : ""
                    color: win.lavender
                    font.pixelSize: win.scaled(key.shifted ? 14 : 11)
                    font.bold: true
                }
                Row {
                    visible: row.legends
                    anchors.horizontalCenter: parent.horizontalCenter
                    scale: Math.min(1, (key.width - win.scaled(2)) / Math.max(1, implicitWidth))
                    spacing: win.scaled(4)
                    Repeater {
                        model: ["left", "right"]
                        delegate: Label {
                            required property string modelData
                            readonly property bool leftSide: modelData === "left"
                            objectName: "legend-" + key.modelData + "-" + modelData
                            visible: text.length > 0
                            opacity: win.shift !== "" && win.shift !== modelData ? 0.62 : 1
                            text: win.label(win.screenData[modelData][key.modelData] ?? "")
                            color: leftSide ? win.lavender : win.cyan
                            font.pixelSize: win.scaled(11)
                            font.weight: win.shift === modelData ? Font.Bold : Font.DemiBold
                        }
                    }
                }
                onClicked: win.run(modelData)
                background: Rectangle {
                    id: face
                    opacity: key.shifted ? 0.78 : 1
                    readonly property color pigment: key.arrow ? key.tint
                        : key.op || key.hovered || row.registers ? win.accent : win.ink
                    readonly property real strength: key.hovered ? 0.24 : key.op ? 0.19
                        : key.arrow ? 0.13 : row.registers ? 0.08
                        : row.large && key.index > 0 ? 0.14 : 0.07
                    radius: win.keyRadius
                    topLeftRadius: row.registers && key.index > 0 ? 0 : radius
                    bottomLeftRadius: topLeftRadius
                    topRightRadius: row.registers && key.index < row.commands.length - 1 ? 0 : radius
                    bottomRightRadius: topRightRadius
                    y: key.topPadding
                    height: key.height - key.topPadding
                    color: key.selected ? key.tint : key.primary ? win.accent
                        : Qt.tint(win.panel, Qt.alpha(pigment, strength))
                    Rectangle {
                        visible: row.registers && key.index > 0
                        anchors.verticalCenter: parent.verticalCenter
                        width: win.scaled(1)
                        height: parent.height * 0.55
                        color: Qt.alpha(win.accent, 0.32)
                    }
                    Rectangle {
                        id: feedback
                        objectName: "feedback-" + key.modelData
                        readonly property bool active: key.down || win.shortcutKey === key.modelData
                        anchors.fill: parent
                        topLeftRadius: face.topLeftRadius
                        topRightRadius: face.topRightRadius
                        bottomLeftRadius: face.bottomLeftRadius
                        bottomRightRadius: face.bottomRightRadius
                        color: Qt.alpha(key.selected || key.primary ? win.panel : win.ink, 0.18)
                        border.color: Qt.alpha(win.ink, 0.5)
                        opacity: 0
                        onActiveChanged: {
                            if (active) {
                                fade.stop()
                                opacity = 1
                            } else {
                                fade.restart()
                            }
                        }
                        NumberAnimation on opacity {
                            id: fade
                            running: false
                            to: 0
                            duration: 110
                        }
                    }
                }
                Loader {
                    active: key.arrow || key.eraser
                    opacity: key.faceOpacity
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: key.topPadding / 2
                    sourceComponent: Shape {
                        width: 20
                        height: 16
                        scale: win.uiScale
                        rotation: key.modelData === "left" ? 180 : 0
                        ShapePath {
                            strokeColor: key.eraser ? win.ink : "transparent"
                            strokeWidth: 1.5
                            joinStyle: ShapePath.RoundJoin
                            capStyle: ShapePath.RoundCap
                            fillColor: key.eraser ? "transparent" : key.selected ? win.panel : key.tint
                            PathSvg {
                                path: key.eraser
                                    ? "M1 8 L6 2 H19 V14 H6 Z M10 5.5 L15 10.5 M15 5.5 L10 10.5"
                                    : "M1 5 H10 V1 L19 8 L10 15 V11 H1 Z"
                            }
                        }
                    }
                }
                contentItem: Label {
                    visible: !key.arrow && !key.eraser
                    opacity: key.faceOpacity
                    text: key.modelData === "enter" ? key.text + "  ↵" : key.text
                    color: key.primary ? win.accentInk
                           : row.registers && win.shift === "left" ? win.lavender
                           : key.op || row.registers ? win.accent : win.ink
                    font.pixelSize: win.scaled(key.decimal ? 27 : key.digit ? 22
                                               : key.op || key.modelData === "menu" ? 20 : 12)
                    font.weight: key.digit ? Font.Medium : Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    fontSizeMode: Text.Fit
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
                id: depthLabel
                text: win.screenData.depth
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                Layout.preferredWidth: Math.ceil(depthMetrics.advanceWidth)
                TextMetrics {
                    id: depthMetrics
                    font: depthLabel.font
                    text: "100"
                }
            }
            AbstractButton {
                id: baseButton
                objectName: "base"
                text: win.radix
                focusPolicy: Qt.NoFocus
                Layout.preferredWidth: win.scaled(46)
                Layout.preferredHeight: win.scaled(17)
                onClicked: baseMenu.open()
                contentItem: Label {
                    text: baseButton.text + " ▾"
                    color: win.accent
                    font.bold: true
                    font.pixelSize: win.scaled(11)
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: win.scaled(4)
                    color: Qt.alpha(win.accent, baseButton.down || baseButton.hovered ? 0.26 : 0.14)
                }
                Popup {
                    id: baseMenu
                    objectName: "baseMenu"
                    function selectBase(name: string) {
                        close()
                        win.run(name.toLowerCase())
                    }
                    Shortcut { sequence: "O"; enabled: baseMenu.visible; onActivated: baseMenu.selectBase("OCT") }
                    Shortcut { sequence: "D"; enabled: baseMenu.visible; onActivated: baseMenu.selectBase("DEC") }
                    Shortcut { sequence: "H"; enabled: baseMenu.visible; onActivated: baseMenu.selectBase("HEX") }
                    modal: true
                    focus: true
                    y: baseButton.height + win.scaled(3)
                    padding: win.scaled(4)
                    background: Rectangle { color: win.panel; radius: win.keyRadius; border.color: win.accent }
                    contentItem: Row {
                        spacing: win.scaled(3)
                        Repeater {
                            model: ["OCT", "DEC", "HEX"]
                            delegate: AbstractButton {
                                id: baseChoice
                                required property string modelData
                                objectName: modelData.toLowerCase()
                                text: modelData
                                width: win.scaled(58)
                                height: win.scaled(36)
                                checked: win.radix === modelData
                                onClicked: baseMenu.selectBase(modelData)
                                contentItem: Label {
                                    text: baseChoice.text
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    font.bold: true
                                    color: baseChoice.checked ? win.accentInk : win.ink
                                }
                                background: Rectangle {
                                    radius: win.keyRadius
                                    color: baseChoice.checked ? win.accent : Qt.alpha(win.accent,
                                        baseChoice.hovered || baseChoice.activeFocus ? 0.24 : 0.09)
                                }
                            }
                        }
                    }
                }
            }
            Label {
                objectName: "angleIndicator"
                text: (win.screenData.degrees ? "DEG" : "RAD") + (win.second ? "  2nd" : "") + (win.hyperbolic ? "  HYP" : "")
                leftPadding: win.scaled(6)
                font.pixelSize: win.scaled(11)
                font.bold: true
                color: win.accent
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                objectName: "stackStatus"
                Layout.minimumWidth: 0
                fontSizeMode: Text.HorizontalFit
                textFormat: Text.PlainText
                readonly property bool dragging: swipe.active && swipe.horizontal && Math.abs(swipe.translation.x) > 5
                opacity: dragging && !swipe.ready ? 0.6 : 1
                text: dragging ? swipe.hint : win.screenData.error || (win.shift === "left" ? (win.radix === "HEX" ? "1–6 → A–F" : qsTr("Store A–F")) : win.screenData.editing ? qsTr("Entry") : "")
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
                    readonly property bool available: undoing ? win.screenData.canUndo : win.screenData.canRedo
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
                model: Math.max(levels, win.screenData.rows.length)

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
                    readonly property bool entering: win.screenData.editing && index === 0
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
                            objectName: "stack-label-" + level.index
                            readonly property int number: level.index + (win.screenData.editing ? 0 : 1)
                            text: level.entering ? "›" : number === 1 ? "X 1" : number === 2 ? "Y 2" : String(number)
                            Layout.preferredWidth: win.scaled(28)
                            rightPadding: win.scaled(3)
                            horizontalAlignment: Text.AlignRight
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
                            text: (win.screenData.rows[win.screenData.rows.length-1-level.index] ?? (level.index ? "" : "0"))
                                  + (level.entering ? "_" : "")
                        }
                    }
                }
            }
        }
        PadRow { keys: "A B C D E F"; topRow: true; registers: !win.second }
        PadRow { keys: "sin cos tan sqrt ^ inv"; legends: true; Layout.topMargin: win.scaled(2) }
        PadRow { keys: "enter sign e swap back"; legends: true }
        PadRow { keys: "second 7 8 9 /"; large: true; Layout.topMargin: win.scaled(2) }
        PadRow { keys: "left 4 5 6 *"; large: true }
        PadRow { keys: "right 1 2 3 -"; large: true }
        PadRow { keys: "menu 0 . space +"; large: true }
    }
    Popup {
        id: settings
        objectName: "settings"
        anchors.centerIn: Overlay.overlay
        width: Math.min(win.scaled(370), win.width - win.scaled(16))
        height: Math.min(win.scaled(page ? 490 : 380), win.height - win.scaled(16))
        modal: true
        focus: true
        padding: win.scaled(12)
        font.pixelSize: win.scaled(14)
        property string page: ""
        onClosed: page = ""
        readonly property var separators: [qsTr("Automatic"), qsTr("Comma"), qsTr("Point")]
        readonly property var formats: [qsTr("Automatic"), qsTr("Fixed"), qsTr("Scientific"), qsTr("Engineering")]
        readonly property var actions: [
            ["group", qsTr("Group thousands")], ["separator", qsTr("Decimal separator"), separators[win.prefs.separator]],
            ["notation", qsTr("Number format"), formats[win.prefs.notation]],
            win.prefs.notation === 0
                ? ["significant", qsTr("Significant digits"), win.prefs.significant, 1, 20]
                : ["places", qsTr("Decimal places"), win.prefs.places, 0, 15],
            ["tips", qsTr("Using the stack"), "›"], ["help", qsTr("Shortcuts"), "›"],
            ["about", qsTr("App information"), "›"]
        ]
        function choose(name: string) {
            if (name === "help") { close(); help.open(); return }
            if (["tips","about"].includes(name)) { page = name; return }
            win.run(name)
        }
        background: Rectangle { color: win.panel; radius: theme.radius; border.color: win.accent }
        contentItem: ColumnLayout {
            spacing: win.scaled(3)
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            RowLayout {
                Label {
                    text: settings.page ? settings.actions.find(action => action[0] === settings.page)[1] : qsTr("Settings")
                    font.bold: true
                    Layout.fillWidth: true
                    fontSizeMode: Text.HorizontalFit
                }
                ToolButton {
                    text: settings.page ? qsTr("All settings") : qsTr("Close")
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
                        onClicked: win.run(objectName)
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
                        text: modelData === "undo" ? qsTr("↶ Undo") : modelData === "redo" ? qsTr("↷ Redo") : win.label(modelData)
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
                    ["F1", qsTr("Settings")],
                    ["F3  O / D / H", "OCT / DEC / HEX"],
                    ["HEX  ← 1–6", "A–F"],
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
