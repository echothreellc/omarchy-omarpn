import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

ApplicationWindow {
    id: win
    readonly property int designWidth: 320
    readonly property int designHeight: 440
    readonly property bool mobile: Qt.platform.os === "ios"
    property rect displayFold: Qt.rect(0, 0, 0, 0)
    property point headerCornerInsets: Qt.point(0, 0)
    property rect headerWindowControls: Qt.rect(0, 0, 0, 0)
    readonly property bool verticalFold: displayFold.height > displayFold.width
    readonly property point foldOrigin: contentItem.mapFromItem(null, displayFold.x, displayFold.y)
    readonly property real foldStart: verticalFold ? foldOrigin.x : foldOrigin.y
    readonly property real foldEnd: foldStart + (verticalFold ? displayFold.width : displayFold.height)
    // A window fully contained on one side of the hinge uses the compact layout.
    readonly property bool splitAtFold: (displayFold.width > 0 || displayFold.height > 0)
        && foldStart > 0 && foldEnd < (verticalFold ? contentItem.width : contentItem.height)
    readonly property bool singleScreenPhone: mobile && !splitAtFold
        && Math.min(Screen.width, Screen.height) < 600
    readonly property bool phonePortrait: singleScreenPhone && contentItem.height > contentItem.width
    readonly property bool mobileLandscape: mobile && !splitAtFold && contentItem.width > contentItem.height
    readonly property int phoneStackLevels: 10
    property var floatingWindow: null
    property size restoredSize: Qt.size(0, 0)
    readonly property int defaultWidth: Math.round(designWidth * 1.3)
    readonly property int startupWidth: restoredSize.width || defaultWidth
    // Reserve two extra stack rows at launch without scaling the keypad.
    readonly property real stackRowHeight: 18.5
    readonly property int defaultHeight: Math.round((designHeight + 2 * stackRowHeight) * 1.3)
    readonly property int startupHeight: restoredSize.height || defaultHeight
    width: mobile ? Screen.width : startupWidth
    height: mobile ? Screen.height : startupHeight

    // Keep compact keys legible. Extra height in narrow tiles goes to the stack.
    readonly property real uiScale: splitAtFold
        ? Math.max(0.7, Math.min(
            (verticalFold ? Math.min(foldStart, contentItem.width - foldEnd) : contentItem.width) / designWidth,
            (verticalFold ? contentItem.height : contentItem.height - foldEnd) / 320))
        : mobileLandscape ? Math.min(contentItem.width / (2 * designWidth), contentItem.height / 320)
        : mobile ? Math.max(0.7, Math.min(contentItem.width / designWidth, contentItem.height / designHeight))
        : Math.max(1, Math.min(width / designWidth, height / designHeight))
    function scaled(pixels: real): int {
        return Math.round(pixels * uiScale)
    }
    font.pixelSize: scaled(14)

    // Let Hyprland see a fixed-size utility at map time, then allow resizing.
    property bool initialSize: Qt.platform.pluginName.startsWith("wayland")
    minimumWidth: mobile ? 0 : initialSize ? startupWidth : 292
    minimumHeight: mobile ? 0 : initialSize ? startupHeight : designHeight
    maximumWidth: initialSize ? startupWidth : 16777215
    maximumHeight: initialSize ? startupHeight : 16777215
    onFrameSwapped: if (initialSize) initialSize = false
    visible: true
    property bool temporarySession: false
    title: temporarySession ? qsTr("OmaRPN (temporary)") : "OmaRPN"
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
    readonly property bool baseMenu: screenData.baseMenu
    readonly property bool angleMenu: screenData.angleMenu
    readonly property bool complexMenu: screenData.complexMenu
    readonly property string complexMode: screenData.complexMode
    readonly property bool showComplexMode: complexMode === "POLAR" || Object.keys(screenData.complexRows).length > 0
    readonly property bool choosingMode: baseMenu || angleMenu || complexMenu
    readonly property string angleUnit: screenData.angleUnit
    readonly property bool second: screenData.second
    readonly property bool hyperbolic: screenData.hyperbolic
    readonly property var prefs: screenData.options
    readonly property bool light: theme.light
    readonly property color panel: theme.background
    readonly property color ink: theme.foreground
    readonly property color accent: theme.accentText
    readonly property color accentFill: theme.accent
    readonly property color accentInk: theme.accentForeground
    readonly property color displaySurface: Qt.tint(panel, Qt.alpha(ink, light ? 0.055 : 0.04))
    readonly property real keyRadius: scaled(5)
    readonly property string arrowPath: "M1 5 H10 V1 L19 8 L10 15 V11 H1 Z"
    readonly property color lavender: win.light ? "#6344a5" : "#c2adff"
    readonly property color cyan: win.light ? "#006c75" : "#67e4e9"
    readonly property var labels: ({
        "r2b":"R→B", "b2r":"B→R", "popcount":"#B", "copy":"CPY", "paste":"PST", "logx":"LOGₓ", "random":"RND", ".":win.screenData.decimalComma ? "," : ".", "undo":"UNDO", "redo":"REDO", "clear":"CLEAR",
        "back":"⌫", "angle":win.screenData.degrees?"RAD":"DEG", "hyp":"HYP", "roll":"ROLL",
        "swap":"x↔y", "over":"OVER", "drop":"DROP", "neg":"±", "enter":"ENTER",
        "toq":"→Q", "toqpi":"→Qπ", "eval":"EVAL",
        "sqrt":"√x", "square":"x²", "inv":"1/x", "pi":"π", "tsec":"TSEC", "tmsc":"TMSC", "^":"yˣ", "fact":"x!",
        "exp":"eˣ", "ten":"10ˣ", "root":"ˣ√y", "euler":"e", "left":"←", "right":"→",
        "second":"2nd", "e":"EEX", "*":"×", "/":"÷", "-":"−", "space":"SPC", "menu":"☰"
    })
    function legendOpacity(side: string): real {
        return shift === "" ? 0.9 : shift === side ? 1 : 0.55
    }
    function label(k: string): string {
        if (k.length === 4 && k.startsWith("hex")) return k.slice(3)
        return labels[k] || k.toUpperCase()
    }
    property bool variableMode: false
    property int variablePage: 0
    property var variableRows: []
    readonly property int variablePages: variableRows.length <= 6 ? 1 : Math.ceil(variableRows.length / 5)
    readonly property bool variableKeys: variableMode && !second && !choosingMode
    readonly property bool idle: !settings.visible && !help.visible && !prompt.visible
    function refreshVariables() {
        if (!variableMode) return
        variableRows = calculator.variables()
        variablePage = Math.min(variablePage, variablePages - 1)
    }
    function variableAt(index: int): var {
        if (index === 5 && variablePages > 1) return null
        return variableRows[variablePage * 5 + index] || null
    }
    function openPrompt(action: string, target = "") {
        calculator.press("menu")
        prompt.begin(action, target)
    }
    function run(key: string) {
        if (prompt.visible) {
            if (key === "enter") prompt.submit()
            else if (key === "back") prompt.close(false)
            return
        }
        if (key === "menu" && shift === "left") {
            calculator.press("menu")
            variableMode = !variableMode
            variablePage = 0
            refreshVariables()
            return
        }
        if (key === "0" && shift !== "") {
            openPrompt(shift === "left" ? "STO" : "RCL")
            return
        }
        if (variableKeys && key === "cancel" && !shift) {
            variableMode = false
            return
        }
        if (variableKeys && /^[A-F]$/.test(key)) {
            const index = "ABCDEF".indexOf(key)
            const row = variableAt(index)
            if (index === 5 && variablePages > 1) {
                calculator.press("menu")
                variablePage = (variablePage + 1) % variablePages
            } else if (row && shift === "left") openPrompt("STO", row.number)
            else if (row && calculator.recallVariable(row.number)) stack.positionViewAtBeginning()
            return
        }
        const count = screenData.rows.length
        const singleLine = stack.topLines === 1
        const action = screenData.commands[key] || key
        if (calculator.press(key)) {
            stack.positionViewAtBeginning()
            stack.feedback(action, count, singleLine)
        }
        if (variableMode && ["undo", "redo", "undoEntry", "redoEntry"].includes(action)) refreshVariables()
        if (key === "menu") settings.open()
    }
    Shortcut { sequence: "Ctrl+S"; enabled: win.idle; onActivated: win.openPrompt("STO") }
    Shortcut { sequence: "Ctrl+R"; enabled: win.idle; onActivated: win.openPrompt("RCL") }
    Shortcut {
        sequence: "F8"
        enabled: win.idle
        onActivated: {
            settings.page = "statistics"
            settings.open()
        }
    }
    Shortcut {
        sequence: "F5"
        enabled: win.idle
        onActivated: {
            settings.page = "units"
            settings.open()
        }
    }
    Shortcut {
        sequence: "F6"
        enabled: win.idle
        onActivated: {
            settings.page = "complex"
            settings.open()
        }
    }
    Shortcut {
        sequence: "F11"
        enabled: win.idle
        onActivated: inspector.inspect(1)
    }
    Shortcut {
        sequence: "F7"
        enabled: win.idle
        onActivated: {
            settings.page = "matrix"
            calculator.press("menu")
            settings.open()
        }
    }
    Shortcut {
        sequence: "Ctrl+F"
        enabled: !prompt.visible && !help.visible && (!settings.visible || settings.browsing)
        onActivated: settings.openHistory()
    }
    Shortcut {
        sequence: "Alt+M"
        enabled: !prompt.visible && !help.visible && (!settings.visible || settings.browsing || !settings.page)
        onActivated: settings.openHistory(true)
    }
    Shortcut { sequence: "F12"; enabled: win.idle; onActivated: win.run("menu") }
    Shortcut { id: openHelp; sequence: "F1"; enabled: win.idle && !win.choosingMode; onActivated: help.open() }
    Shortcut { sequence: "?"; enabled: openHelp.enabled; onActivated: help.open() }
    Shortcut {
        sequence: "Ctrl+0"
        enabled: win.idle && !win.mobile
        autoRepeat: false
        onActivated: {
            if (win.floatingWindow) {
                win.floatingWindow.resetSize(win.defaultWidth, win.defaultHeight)
            } else if (win.visibility === Window.Windowed) {
                win.width = win.defaultWidth
                win.height = win.defaultHeight
            }
        }
    }
    Shortcut { sequence: "Ctrl+Q"; enabled: !win.mobile && !settings.editingDraft && !help.visible; onActivated: Qt.quit() }
    readonly property var bindings: ({
        "Return":"enter","Enter":"enter","Space":"space","Left":"left","Right":"right","Esc":"cancel","Ctrl+G":"cancel","F2":"second","F3":"base","F4":"angles","Backspace":"back","Delete":"drop",
        "Ctrl+1":"base","Ctrl+2":"and","Ctrl+3":"or","Ctrl+4":"xor","Ctrl+5":"shl","Ctrl+6":"shr",
        "Ctrl+Z":"undo","Ctrl+Shift+Z":"redo","Ctrl+C":"copy","Ctrl+V":"paste",
        "X":"swap","N":"neg","E":"e","P":"pi","R":"sqrt","S":"sin","C":"cos","T":"tan",
        "Ctrl+Delete":"clear",",":"."
    })
    Shortcut { sequence: "B"; enabled: !settings.visible && win.baseMenu; onActivated: win.run("bin") }
    Shortcut { sequence: "O"; enabled: !settings.visible && win.baseMenu; onActivated: win.run("oct") }
    Shortcut { sequence: "D"; enabled: !settings.visible && (win.baseMenu || win.angleMenu); onActivated: win.run(win.baseMenu ? "dec" : "deg") }
    Shortcut { sequence: "G"; enabled: !settings.visible && win.angleMenu; onActivated: win.run("grad") }
    Shortcut { sequence: "H"; enabled: !settings.visible && win.baseMenu; onActivated: win.run("hex") }
    readonly property bool typingWord: screenData.wordEntry && !choosingMode && shift === ""
                                       && win.idle
    property string shortcutKey: ""
    Timer {
        id: releaseShortcut
        interval: 45
        onTriggered: win.shortcutKey = ""
    }
    function variableLetter(letter: string): bool {
        // Preserve word digits and exponent entry while typing a number.
        return idle && variableKeys && !typingWord && /^[A-F]$/.test(letter)
               && !(letter === "E" && screenData.editing && !shift)
    }
    Instantiator {
        model: ["A", "B", "C", "D", "E", "F"]
        delegate: Shortcut {
            required property string modelData
            sequence: modelData
            enabled: win.variableLetter(modelData)
            onActivated: win.run(modelData)
        }
    }
    Instantiator {
        model: Object.keys(win.bindings).concat("0123456789.#+-*/^%".split(""))
        delegate: Shortcut {
            required property string modelData
            sequence: modelData
            enabled: win.idle
                     && !win.variableLetter(modelData)
                     && !(win.typingWord && /^[0-9A-F]$/.test(modelData))
            onActivated: {
                const key = win.complexMenu && modelData === "R" ? "A"
                          : win.complexMenu && modelData === "P" ? "B"
                          : win.angleMenu && modelData === "R" ? "rad"
                          : win.baseMenu && modelData === "S" ? "E"
                          : win.baseMenu && modelData === "R" ? "F"
                          : win.bindings[modelData] || modelData
                win.shortcutKey = key
                releaseShortcut.restart()
                win.run(key)
            }
        }
    }

    component Legend: Label {
        required property string side
        required property string keyId
        objectName: "legend-" + keyId + "-" + side
        visible: text.length > 0
        opacity: win.legendOpacity(side)
        text: keyId === "0" ? (side === "left" ? "STO" : "RCL")
              : keyId === "menu" && side === "left" ? "VAR"
              : win.label(win.screenData[side][keyId] ?? "")
        color: side === "left" ? win.lavender : win.cyan
        font.weight: Font.DemiBold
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
        Layout.preferredHeight: win.scaled(legends ? 42 : large ? 33 : 24)
        Layout.minimumHeight: Layout.preferredHeight
        Layout.maximumHeight: Layout.fillHeight ? -1 : Layout.preferredHeight
        Layout.fillHeight: win.splitAtFold || win.mobileLandscape || win.phonePortrait
        Repeater {
            model: row.commands.length
            delegate: AbstractButton {
                id: key
                required property int index
                readonly property string modelData: row.commands[index]
                readonly property bool memory: row.topRow && win.variableKeys
                readonly property var variable: memory ? win.variableAt(index) : null
                readonly property bool nextPage: memory && index === 5 && win.variablePages > 1
                readonly property bool bottomLegend: ["menu", "0", "space", "."].includes(modelData)
                readonly property bool softKey: row.topRow && (win.second || win.choosingMode)
                objectName: softKey && command ? command : modelData
                readonly property bool arrow: modelData === "left" || modelData === "right"
                readonly property color tint: modelData === "left" ? win.lavender : win.cyan
                readonly property bool selected: arrow && win.shift === modelData
                readonly property bool primary: modelData === "enter" || (modelData === "second" && win.second)
                                                || (row.topRow && win.choosingMode && text === (win.baseMenu ? win.radix : win.angleMenu ? win.angleUnit : win.complexMode))
                readonly property string command: win.screenData.commands[modelData] ?? modelData
                readonly property string activeLegend: win.shift === "left" ? lavenderLabel.text
                                                      : win.shift === "right" ? cyanLabel.text : ""
                readonly property bool shifted: activeLegend.length > 0
                readonly property real faceOpacity: !enabled && row.legends ? 0.35 : shifted ? 0.5 : 1
                readonly property bool eraser: modelData === "back"
                readonly property bool decimal: modelData === "."
                readonly property bool digit: /^[0-9]$/.test(modelData)
                readonly property bool digitWithLegend: digit && !!win.screenData.left[modelData] && !win.screenData.hexLegends[modelData]
                readonly property bool op: ["+","-","*","/"].includes(modelData)
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: win.scaled(modelData === "enter" ? 210 : modelData === "base" ? 120 : 100)
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                enabled: !win.screenData.disabled.includes(modelData) && (!memory || !!variable || nextPage)
                         && (!prompt.visible || modelData === "enter" || eraser)
                opacity: enabled || row.legends || (row.registers && !prompt.visible) ? 1 : 0.35
                focusPolicy: Qt.NoFocus
                topPadding: row.legends ? win.scaled(16) : 0
                text: memory ? (nextPage ? "NXT" : variable ? variable.number : "")
                      : softKey ? win.label(command)
                      : win.hyperbolic && ["sin", "cos", "tan"].includes(modelData)
                        ? win.label(modelData + "h") : win.label(modelData)
                Accessible.name: memory && variable ? variable.number + " " + variable.value
                                 : shifted ? activeLegend : text
                ToolTip.visible: !!variable && (hovered || held)
                ToolTip.delay: held ? 0 : 400
                ToolTip.text: variable ? variable.number + "  ·  " + variable.value : ""
                property bool held: false
                onPressed: held = false
                onPressAndHold: if (variable) held = true
                onReleased: held = false
                onCanceled: held = false
                Label {
                    objectName: "hexLegend-" + key.modelData
                    visible: text.length > 0
                    opacity: win.screenData.hexEntry ? win.legendOpacity("left") : 0.5
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.leftMargin: win.scaled(5)
                    anchors.topMargin: win.scaled(2)
                    text: win.label(win.screenData.hexLegends[key.modelData] ?? "")
                    color: win.lavender
                    font.pixelSize: win.scaled(11)
                    font.weight: Font.DemiBold
                }
                Item {
                    id: legends
                    anchors.alignWhenCentered: false
                    visible: row.legends || key.digitWithLegend || key.bottomLegend
                    y: win.scaled(1)
                    anchors.horizontalCenter: parent.horizontalCenter
                    // Keep full letter height even when long legends need to fit side by side.
                    readonly property real available: Math.max(1, key.width - win.scaled(4))
                    width: lavenderLabel.implicitWidth + cyanLabel.implicitWidth
                           + (lavenderLabel.text && cyanLabel.text ? win.scaled(4) : 0)
                    transform: Scale {
                        origin.x: legends.width / 2
                        xScale: Math.min(1, legends.available / Math.max(1, legends.width))
                    }

                    Legend {
                        id: lavenderLabel
                        keyId: key.modelData
                        side: "left"
                        anchors.left: parent.left
                        font.pixelSize: win.scaled(key.digitWithLegend || key.bottomLegend ? 9 : 11)
                    }
                    Legend {
                        id: cyanLabel
                        keyId: key.modelData
                        side: "right"
                        anchors.right: parent.right
                        font.pixelSize: win.scaled(key.digitWithLegend || key.bottomLegend ? 9 : 11)
                    }
                }
                onClicked: win.run(modelData)
                background: Rectangle {
                    id: face
                    opacity: key.shifted ? 0.78 : 1
                    readonly property color pigment: key.arrow ? key.tint
                        : key.op || key.hovered || row.registers ? win.accentFill : win.ink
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
                    color: key.selected ? key.tint : key.primary ? win.accentFill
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
                                    : win.arrowPath
                            }
                        }
                    }
                }
                contentItem: Label {
                    visible: !key.arrow && !key.eraser
                    topPadding: key.digitWithLegend || (key.bottomLegend && !key.decimal) ? win.scaled(10) : 0
                    opacity: key.faceOpacity
                    elide: key.memory ? Text.ElideMiddle : Text.ElideNone
                    minimumPixelSize: key.memory ? win.scaled(10) : 1
                    text: key.modelData === "enter" ? key.text + "  ↵" : key.text
                    color: key.primary ? win.accentInk
                           : row.registers && win.shift === "left" ? win.lavender
                           : key.op || row.registers ? win.accent : win.ink
                    font.pixelSize: win.scaled(key.decimal ? 27 : key.digit ? 22
                                               : key.modelData === "menu" ? 16 : key.op ? 20 : 12)
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    fontSizeMode: Text.Fit
                }
            }
        }
    }

    component MenuKey: AbstractButton {
        id: menuKey
        property bool operation: false
        property int labelSize: operation ? 13 : 16
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        Layout.preferredHeight: 1
        padding: win.scaled(4)
        background: Rectangle {
            readonly property bool highlighted: menuKey.hovered || menuKey.down || menuKey.operation
            color: Qt.tint(win.panel, Qt.alpha(highlighted ? win.accentFill : win.ink,
                            menuKey.down ? 0.35 : menuKey.hovered ? 0.24 : menuKey.operation ? 0.19 : 0.07))
            border.color: menuKey.visualFocus ? win.accent : "transparent"
            radius: win.keyRadius
        }
        contentItem: Label {
            text: menuKey.text
            color: menuKey.operation ? win.accent : win.ink
            font.pixelSize: win.scaled(menuKey.labelSize)
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            fontSizeMode: Text.Fit
        }
    }

    component ModeButton: AbstractButton {
        id: modeButton
        required property bool expanded
        focusPolicy: Qt.NoFocus
        enabled: !prompt.visible
        Layout.preferredWidth: win.scaled(54)
        Layout.preferredHeight: win.scaled(17)
        contentItem: Label {
            text: modeButton.text + (modeButton.expanded ? " ▴" : " ▾")
            fontSizeMode: Text.Fit
            minimumPixelSize: win.scaled(9)
            color: win.accent
            font.bold: true
            font.pixelSize: win.scaled(11)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: win.scaled(4)
            color: Qt.alpha(win.accentFill, modeButton.down || modeButton.hovered ? 0.26 : 0.14)
        }
    }

    Item {
        id: calculatorFrame
        readonly property real inset: win.scaled(8)
        anchors.centerIn: parent
        // Limit horizontal stretch on ultrawide displays.
        width: win.splitAtFold || win.mobileLandscape ? parent.width - 2 * inset
            : Math.min(win.scaled(640), parent.width - 2 * inset)
        height: parent.height - 2 * inset
    }
    ColumnLayout {
        id: stackPanel
        objectName: "stackPanel"
        readonly property real phoneStackHeight: modeBar.implicitHeight + 2 * spacing
            + 2 * win.scaled(5) + win.phoneStackLevels * stack.minimumRowHeight
        x: calculatorFrame.x
        y: calculatorFrame.y
        width: win.splitAtFold && win.verticalFold ? win.foldStart - 2 * calculatorFrame.inset
            : win.mobileLandscape ? (calculatorFrame.width - calculatorFrame.inset) / 2
            : calculatorFrame.width
        height: win.splitAtFold
            ? (win.verticalFold ? calculatorFrame.height : win.foldStart - 2 * calculatorFrame.inset)
            : win.mobileLandscape ? calculatorFrame.height : keypad.y - y - spacing
        spacing: win.scaled(2)
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true
        RowLayout {
            id: modeBar
            readonly property rect windowControls: win.headerWindowControls
            readonly property bool besideWindowControls: windowControls.width > 0
                && windowControls.x < stackPanel.x + stackPanel.width
            readonly property bool controlsOnRight: windowControls.x > win.contentItem.width / 2
            readonly property real controlsRight: windowControls.x + windowControls.width
            readonly property real controlsBottom: windowControls.y + windowControls.height
            readonly property real controlGap: Math.max(6, controlsOnRight
                ? windowControls.x - (win.contentItem.width - win.headerCornerInsets.y)
                : win.headerCornerInsets.x - controlsRight)
            readonly property real leftInset: besideWindowControls && !controlsOnRight
                ? controlsRight + controlGap : win.headerCornerInsets.x
            readonly property real rightInset: besideWindowControls && controlsOnRight
                ? win.contentItem.width - windowControls.x + controlGap : win.headerCornerInsets.y
            readonly property real leftMargin: Math.max(0, leftInset - stackPanel.x)
            readonly property real rightMargin: Math.max(0, rightInset - (win.contentItem.width - stackPanel.x - stackPanel.width))
            Layout.leftMargin: win.rightToLeft ? rightMargin : leftMargin
            Layout.rightMargin: win.rightToLeft ? leftMargin : rightMargin
            Layout.topMargin: besideWindowControls
                ? windowControls.y + windowControls.height / 2 - stackPanel.y - implicitHeight / 2 : 0
            spacing: win.scaled(2)
            Item {
                id: stackIcon
                // Keep every bar the same number of physical pixels at fractional display scales.
                readonly property real dpr: Screen.devicePixelRatio
                readonly property real stroke: Math.round(1.5 * win.uiScale * dpr) / dpr
                readonly property real pitch: stroke + Math.round(2 * win.uiScale * dpr) / dpr
                implicitWidth: win.scaled(14)
                implicitHeight: 2 * pitch + stroke
                Repeater {
                    model: 3
                    Rectangle {
                        required property int index
                        y: index * stackIcon.pitch
                        width: win.scaled(8 + index * 3)
                        height: stackIcon.stroke
                        color: win.accent
                    }
                }
            }
            Label {
                id: depthLabel
                objectName: "stackDepth"
                text: win.screenData.depth
                font.family: stack.typeface
                font.pixelSize: win.scaled(12)
                font.letterSpacing: 0.5 * win.uiScale
                horizontalAlignment: Text.AlignHCenter
                Layout.preferredWidth: Math.ceil(depthMetrics.advanceWidth)
                TextMetrics {
                    id: depthMetrics
                    font: depthLabel.font
                    text: "100"
                }
            }
            ModeButton {
                objectName: "baseIndicator"
                text: win.radix
                expanded: win.baseMenu
                onClicked: win.run("base")
            }
            ModeButton {
                objectName: "angleIndicator"
                text: win.angleUnit
                expanded: win.angleMenu
                onClicked: win.run("angles")
            }
            ModeButton {
                objectName: "complexIndicator"
                visible: win.showComplexMode
                text: win.complexMode
                expanded: win.complexMenu
                onClicked: win.run("coordinates")
            }
            Label {
                objectName: "shiftIndicator"
                visible: win.second || win.shift !== ""
                Layout.preferredWidth: win.scaled(23)
                horizontalAlignment: Text.AlignHCenter
                text: win.second ? "2nd" : ""
                font.pixelSize: win.scaled(11)
                font.bold: true
                color: win.accent
                Accessible.name: win.second ? text : win.label(win.shift)
                Shape {
                    objectName: "shiftArrow"
                    visible: win.shift !== ""
                    anchors.centerIn: parent
                    width: 20
                    height: 16
                    scale: win.uiScale * 0.8
                    rotation: win.shift === "left" ? 180 : 0
                    ShapePath {
                        strokeColor: "transparent"
                        fillColor: win.shift === "left" ? win.lavender : win.cyan
                        PathSvg { path: win.arrowPath }
                    }
                }
            }
            Label {
                objectName: "hypIndicator"
                visible: win.hyperbolic
                text: "HYP"
                font.pixelSize: win.scaled(11)
                font.bold: true
                color: win.accent
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                objectName: "variableIndicator"
                font.pixelSize: win.scaled(12)
                text: win.variableKeys ? "VAR" + (win.variablePages > 1 ? " " + (win.variablePage + 1) + "/" + win.variablePages : "")
                      : win.screenData.editing && !stackStatus.visible ? qsTr("Entry") : ""
                color: win.variableKeys ? win.lavender : win.ink
                font.bold: win.variableKeys
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: win.scaled(10)
                Layout.minimumWidth: 0
            }
            AbstractButton {
                objectName: "historyButton"
                enabled: calculator.hasHistory && !prompt.visible
                opacity: enabled ? 1 : 0.38
                Accessible.name: qsTr("Calculation history")
                Layout.preferredWidth: win.scaled(23)
                Layout.preferredHeight: win.scaled(17)
                onClicked: settings.openHistory()
                ToolTip.visible: hovered
                ToolTip.text: Accessible.name + (Qt.platform.os === "osx" ? " (⌘F)" : " (Ctrl+F)")
                Shape {
                    anchors.centerIn: parent
                    width: 18
                    height: 18
                    // Split the difference between the stack bars and the full-size clock.
                    scale: (win.uiScale + stackIcon.implicitHeight / 16) / 2
                    ShapePath {
                        strokeWidth: 1.8
                        strokeColor: win.accent
                        fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        PathSvg { path: "M2 3 V7 H6 M2.3 7 A7 7 0 1 1 2.5 12 M9 5 V9 L12 11" }
                    }
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: win.scaled(80)
            Layout.topMargin: modeBar.besideWindowControls ? Math.max(0, modeBar.controlsBottom + modeBar.controlGap
                - stackPanel.y - modeBar.Layout.topMargin - modeBar.implicitHeight - stackPanel.spacing) : 0
            radius: win.keyRadius
            color: win.displaySurface
            // Observe the whole display without taking vertical flicks from the list.
            Item {
                anchors.fill: parent
                z: 1
                PointHandler {
                    id: swipe
                    enabled: !prompt.visible
                    target: null
                    readonly property bool horizontal: Math.abs(translation.x) > 1.5 * Math.abs(translation.y)
                    readonly property bool ready: horizontal && Math.abs(translation.x) >= 32
                    readonly property bool undoing: translation.x > 0
                    readonly property bool available: undoing ? win.screenData.canUndo : win.screenData.canRedo
                    readonly property string hint: undoing
                        ? (available ? qsTr("Undo →") : qsTr("Nothing to undo"))
                        : (available ? qsTr("← Redo") : qsTr("Nothing to redo"))
                    onGrabChanged: (transition, eventPoint) => {
                        if (transition === PointerDevice.GrabTransition.UngrabPassive && ready && available && !settings.visible)
                            win.run(undoing ? "undoEntry" : "redoEntry")
                    }
                }
            }
            Label {
                id: stackStatus
                objectName: "stackStatus"
                anchors.top: parent.top
                anchors.topMargin: win.scaled(5)
                anchors.horizontalCenter: parent.horizontalCenter
                width: stack.width
                height: stack.rowHeight
                visible: text.length > 0
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                color: win.ink
                font.pixelSize: win.scaled(14)
                minimumPixelSize: win.scaled(10)
                fontSizeMode: Text.HorizontalFit
                elide: Text.ElideRight
                textFormat: Text.PlainText
                readonly property bool dragging: swipe.active && swipe.horizontal && Math.abs(swipe.translation.x) > 5
                opacity: dragging && !swipe.ready ? 0.6 : 1
                text: prompt.visible ? "" : dragging ? swipe.hint : win.screenData.error ||
                      (win.variableKeys && !win.variableRows.length ? qsTr("No variables") :
                       win.shift === "left" ? (win.variableKeys ? "STO" : win.screenData.hexEntry ? "1–6 → A–F" : qsTr("Store A–F")) : "")
            }
            VariablePrompt {
                id: prompt
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: win.scaled(4)
                z: 2
                sourceView: calculator
                unit: win.uiScale
                ink: win.ink
                tint: storing ? win.lavender : win.cyan
                capacity: Math.min(3, Math.max(1, Math.floor((parent.height - win.scaled(58)) / rowHeight)))
                onFinished: changed => {
                    keypad.forceActiveFocus()
                    win.refreshVariables()
                    if (changed) stack.positionViewAtBeginning()
                }
            }
            ListView {
                id: stack
                readonly property real rowScale: win.uiScale
                    * (win.splitAtFold && win.verticalFold ? 2 : win.singleScreenPhone ? 1.10 : 1)
                readonly property real minimumRowHeight: win.stackRowHeight * rowScale
                function rowPixels(pixels: real): int {
                    return Math.round(pixels * rowScale)
                }
                readonly property int labelSize: rowPixels(12)
                readonly property real tracking: 0.5 * rowScale
                readonly property string typeface: ["iA Writer Mono S", "Liberation Mono"].find(
                    family => Qt.fontFamilies().includes(family)) || "monospace"
                anchors.fill: parent
                anchors.margins: win.scaled(5)
                clip: true
                verticalLayoutDirection: ListView.BottomToTop
                objectName: "stack"
                anchors.bottomMargin: win.scaled(5) + prompt.height
                readonly property real availableHeight: parent.height - 2 * win.scaled(5) - prompt.height
                readonly property int capacity: Math.max(prompt.visible ? 1 : 2,
                    Math.min(win.singleScreenPhone ? win.phoneStackLevels : Infinity,
                             Math.floor(availableHeight / minimumRowHeight)))
                readonly property real rowHeight: availableHeight / capacity
                readonly property int lines: capacity - (stackStatus.visible ? 1 : 0)
                readonly property var topMatrix: win.screenData.matrixRows[win.screenData.rows.length - 1]
                readonly property int topLines: topMatrix ? Math.min(lines, topMatrix.cells.length) : 1
                readonly property int levels: lines - topLines + 1
                onTopLinesChanged: Qt.callLater(alignX)
                anchors.topMargin: win.scaled(5) + (stackStatus.visible ? rowHeight : 0)
                model: Math.max(levels, win.screenData.rows.length)
                // A restored model can precede the first layout. Align the
                // bottom row after the delegates have their final heights.
                function alignX() {
                    forceLayout()
                    positionViewAtBeginning()
                }
                onHeightChanged: Qt.callLater(alignX)

                // Animate surviving values from a fraction of a row away.
                // Labels, hit targets and the new result stay in place.
                property real displacement: 0
                property real resultGlow: 0
                property int firstMovingLevel: 1
                NumberAnimation {
                    id: settle
                    target: stack
                    property: "displacement"
                    to: 0
                    duration: 120
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    id: fadeResult
                    target: stack
                    property: "resultGlow"
                    from: 0.18
                    to: 0
                    duration: 150
                    easing.type: Easing.OutQuad
                }
                // Duplicating can rebuild the delegates during the press. Finish
                // scrolling and feedback in the persistent list's context.
                function duplicate(depth: int) {
                    const previous = win.screenData.rows.length
                    const singleLine = topLines === 1
                    if (calculator.duplicateLevel(depth)) {
                        positionViewAtBeginning()
                        feedback("pick", previous, singleLine)
                    }
                }
                function feedback(action: string, previous: int, singleLine: bool) {
                    settle.stop()
                    fadeResult.stop()
                    displacement = 0
                    resultGlow = 0
                    if (win.screenData.error || !calculator.motionEnabled()) return

                    const count = win.screenData.rows.length
                    const delta = count - previous
                    const dropped = action === "drop" || action === "back" || action === "cancel"
                    const calculated = ["+", "-", "*", "/", "^", "root", "mod", "%", "sqrt",
                        "square", "inv", "fact", "log", "logx", "ln", "exp", "ten",
                        "sin", "cos", "tan", "asin", "acos", "atan"].includes(action)
                    if (calculated && count && !win.screenData.editing) fadeResult.start()
                    if (!singleLine || topLines !== 1 || Math.abs(delta) !== 1) return
                    if (delta < 0 && !dropped && !calculated) return
                    firstMovingLevel = delta < 0 && dropped ? 0 : 1
                    if (count <= firstMovingLevel) return
                    displacement = delta * rowHeight * 0.38
                    settle.start()
                }

                component StackText: Label {
                    Layout.fillHeight: true
                    Layout.minimumWidth: 0
                    textFormat: Text.PlainText
                    clip: true
                    verticalAlignment: Text.AlignVCenter
                    font.family: stack.typeface
                    font.pixelSize: stack.rowPixels(17)
                    font.letterSpacing: stack.tracking
                    fontSizeMode: Text.HorizontalFit
                    color: win.ink
                }

                delegate: Rectangle {
                    id: level
                    required property int index
                    readonly property bool entering: win.screenData.editing && index === 0
                    TapHandler {
                        enabled: win.idle && !level.entering && stackValue.rowIndex >= 0
                        // DragThreshold keeps vertical flicks and horizontal swipes passive.
                        gesturePolicy: TapHandler.DragThreshold
                        readonly property int depth: win.screenData.depth - stackValue.rowIndex
                        onLongPressed: inspector.openLevel(depth)
                        onTapped: {
                            if (win.screenData.editing) {
                                inspector.inspect(depth)
                                return
                            }
                            stack.duplicate(depth)
                        }
                    }
                    width: stack.width
                    readonly property int lineCount: index === 0 ? stack.topLines : 1
                    height: stack.rowHeight * lineCount
                    radius: win.scaled(3)
                    color: index === 0 ? Qt.alpha(win.accentFill, 0.14 + stack.resultGlow)
                         : index % 2 === 0 ? Qt.alpha(win.ink, 0.055) : "transparent"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: win.scaled(4)
                        anchors.rightMargin: win.scaled(4)
                        StackText {
                            objectName: "stack-label-" + level.index
                            Layout.alignment: Qt.AlignTop
                            Layout.fillHeight: false
                            Layout.preferredHeight: stack.rowHeight
                            readonly property int number: level.index + (win.screenData.editing ? 0 : 1)
                            text: level.entering ? "›" : number === 1 ? "X 1" : number === 2 ? "Y 2" : String(number)
                            Layout.minimumWidth: stack.rowPixels(28)
                            Layout.preferredWidth: stack.rowPixels(28)
                            rightPadding: stack.rowPixels(3)
                            horizontalAlignment: Text.AlignRight
                            font.pixelSize: level.entering ? stack.rowPixels(16) : stack.labelSize
                            color: level.index || win.light ? win.ink : win.accent
                            opacity: level.index ? 0.65 : 1
                        }
                        Rectangle {
                            Layout.fillHeight: true
                            Layout.preferredWidth: stack.rowPixels(level.index ? 1 : 3)
                            color: level.index ? Qt.alpha(win.ink, 0.14) : win.accent
                        }
                        StackText {
                            objectName: "stack-value-" + level.index
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignRight
                            font.bold: level.index === 0
                            color: level.index || win.light ? win.ink : win.accent
                            id: stackValue
                            transform: Translate {
                                y: level.index >= stack.firstMovingLevel ? stack.displacement : 0
                            }
                            Layout.preferredWidth: 1
                            readonly property int rowIndex: win.screenData.rows.length - 1 - level.index
                            readonly property var variants: win.screenData.complexRows[rowIndex]
                            readonly property var matrix: win.screenData.matrixRows[rowIndex]
                            font.pixelSize: stack.rowPixels(matrix ? 15 : 17)
                            fontSizeMode: matrix ? Text.FixedSize : Text.HorizontalFit
                            lineHeightMode: matrix ? Text.FixedHeight : Text.ProportionalHeight
                            lineHeight: matrix ? stack.rowHeight : 1
                            FontMetrics {
                                id: matrixMetrics
                                font: stackValue.font
                            }
                            FontMetrics {
                                id: readable
                                font.family: stack.typeface
                                font.bold: stackValue.font.bold
                                font.letterSpacing: stack.tracking
                                font.pixelSize: stack.rowPixels(13)
                            }
                            // Keep columns aligned and omit whole cells whenever
                            // possible. Only a single oversized value needs eliding.
                            function matrixPreview(): string {
                                const cells = matrix.cells.slice(0, level.lineCount)
                                const lines = cells.map((row, r) => r ? " [" : "[[")
                                const limit = Math.max(0, width - 1)
                                let c = 0
                                for (; c < cells[0].length; ++c) {
                                    const digits = Math.max(...cells.map(row => row[c].length))
                                    const sample = lines[0] + (c ? " " : "") + "0".repeat(digits) + "]]"
                                    if (matrixMetrics.advanceWidth(sample) > limit) break
                                    for (let r = 0; r < lines.length; ++r)
                                        lines[r] += (c ? " " : "") + cells[r][c].padStart(digits, " ")
                                }
                                return lines.map((line, r) => {
                                    if (!c) return matrixMetrics.elidedText(line + cells[r][0] + " …", Qt.ElideRight, limit)
                                    if (c < matrix.columns) return line + " …"
                                    if (r + 1 === matrix.rows) return line + "]]"
                                    return line + (r + 1 === lines.length ? "]…" : "] ")
                                }).join("\n")
                            }
                            text: {
                                if (matrix) return matrixPreview()
                                if (!variants) {
                                    const value = win.screenData.rows[rowIndex] ?? ""
                                    const summary = win.screenData.arraySummaries[rowIndex]
                                    if (summary && readable.advanceWidth(value) > width) return summary
                                    return value + (level.entering ? "_" : "")
                                }
                                for (const value of variants)
                                    if (readable.advanceWidth(value) <= width) return value
                                return variants[variants.length - 1]
                            }
                        }
                    }
                }
            }
        }
    }
    ColumnLayout {
        id: keypad
        objectName: "keypadPanel"
        focus: true
        // Shortcuts fold letter case. Use the typed character to distinguish
        // binary/decimal suffixes from hexadecimal B and D.
        Keys.onPressed: event => {
            if (prompt.visible || !win.typingWord || (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)))
                return
            const ch = event.text
            if (!/^[0-9a-fA-Foh]$/.test(ch)) return
            win.run("word" + ch)
            event.accepted = true
        }
        readonly property real paneTop: win.splitAtFold && !win.verticalFold
            ? win.foldEnd + calculatorFrame.inset : calculatorFrame.y
        readonly property real paneHeight: calculatorFrame.y + calculatorFrame.height - paneTop
        x: win.splitAtFold && win.verticalFold ? win.foldEnd + calculatorFrame.inset
            : win.mobileLandscape ? stackPanel.x + stackPanel.width + calculatorFrame.inset : calculatorFrame.x
        y: win.splitAtFold || win.mobileLandscape ? paneTop : paneTop + paneHeight - height
        width: calculatorFrame.x + calculatorFrame.width - x
        height: win.splitAtFold || win.mobileLandscape ? paneHeight : win.phonePortrait
            ? Math.max(implicitHeight, Math.min(implicitHeight + win.scaled(48), paneHeight - stackPanel.phoneStackHeight))
            : implicitHeight
        spacing: win.scaled(2)
        PadRow {
            keys: "A B C D E F"
            topRow: true
            registers: !win.second
        }
        PadRow { keys: "base and or xor shl shr"; legends: true }
        PadRow { keys: "sin cos tan sqrt ^ inv"; legends: true }
        PadRow { keys: "enter neg # swap back"; legends: true }
        PadRow { keys: "second 7 8 9 /"; large: true }
        PadRow { keys: "left 4 5 6 *"; large: true }
        PadRow { keys: "right 1 2 3 -"; large: true }
        PadRow { keys: "menu 0 . space +"; large: true }
    }
    Popup {
        id: settings
        objectName: "settings"
        parent: win.mobile ? win.contentItem : Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(win.scaled(370), parent.width - win.scaled(16))
        height: Math.min(win.scaled(page === "writer" ? 660 : page === "complex" ? 380 : editingPair ? 410 : page ? 490 : 420),
                         parent.height - win.scaled(16),
                         inspecting && !inspector.values.cells ? inspectionFields.implicitHeight + win.scaled(inspector.levelActions ? 202 : inspector.values.literal ? 156 : 110) : parent.height)
        modal: true
        focus: true
        padding: win.scaled(12)
        font.pixelSize: win.scaled(14)
        property string page: ""
        readonly property bool inspectingResult: inspecting && inspector.resultId !== ""
        function backToHistory() {
            page = "history"
            history.restoreFocus()
        }
        readonly property bool browsing: page === "history"
        function openHistory(variables = false) {
            history.variables = variables
            page = "history"
            open()
            history.begin()
        }
        readonly property bool inspecting: page === "inspect"
        readonly property bool editingPair: page === "pair"
        readonly property bool editingDraft: editingPair || page === "writer"
        readonly property bool editingStatistics: page === "writer" && writer.statistics
        function returnToStatistics() {
            page = "statistics"
            statistics.forceActiveFocus()
        }
        Shortcut {
            sequences: ["Esc", "Ctrl+G"]
            enabled: settings.visible
            onActivated: {
                if (settings.browsing && history.storing) history.cancelStore()
                else if (settings.inspectingResult) settings.backToHistory()
                else if (settings.page === "writer") {
                    if (writer.cancelCell()) return
                    if (settings.editingStatistics) settings.returnToStatistics()
                    else settings.page = "matrix"
                } else settings.close()
            }
        }
        function beginArray(mode: string, touch: bool) {
            const kind = calculator.beginArray(mode)
            if (!kind) return
            writer.csv = false
            writer.statistics = mode === "statistics"
            writer.showKeypad = touch
            writer.vector = kind === "vector"
            page = "writer"
            writer.selectCell(0, 0)
        }
        onClosed: {
            win.refreshVariables()
            editor.current.focus = false
            statistics.regression = false
            page = ""
        }
        readonly property var separators: [qsTr("Automatic"), qsTr("Comma"), qsTr("Point")]
        readonly property var formats: [qsTr("Automatic"), qsTr("Fixed"), qsTr("Scientific"), qsTr("Engineering")]
        readonly property var actions: [
            ["help", qsTr("OmaRPN introduction"), "F1"],
            ["units", qsTr("Units"), "F5"],
            ["complex", qsTr("Complex"), "F6"],
            ["matrix", qsTr("Matrix"), "F7"],
            ["statistics", qsTr("Statistics"), "F8"],
            ["variables", qsTr("Variables"), "Alt+M"],
            ["inspect", qsTr("Stack Inspector"), "F11"],
            ["group", qsTr("Group thousands")], ["separator", qsTr("Decimal separator"), separators[win.prefs.separator]],
            ["notation", qsTr("Number format"), formats[win.prefs.notation]],
            win.prefs.notation === 0
                ? ["significant", qsTr("Significant digits"), win.prefs.significant, 1, 20]
                : ["places", qsTr("Decimal places"), win.prefs.places, 0, 15],
            ["about", qsTr("App information"), "›"]
        ]
        function runAndClose(key: string) {
            close()
            win.run(key)
        }
        function choose(name: string) {
            if (name === "variables") { openHistory(true); return }
            if (name === "inspect") { inspector.inspect(1); return }
            if (name === "help") { close(); help.open(); return }
            if (["about","statistics","units","complex","matrix"].includes(name)) { page = name; return }
            win.run(name)
        }
        background: Rectangle { color: win.panel; radius: theme.radius; border.color: win.accent }
        contentItem: ColumnLayout {
            Shortcut { sequence: "F12"; enabled: settings.visible && !settings.editingDraft; onActivated: settings.close() }
            spacing: win.scaled(3)
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            RowLayout {
                Label {
                    text: settings.page === "history" || settings.inspectingResult ? (history.variables ? qsTr("Variables") : qsTr("Calculation history"))
                        : settings.page === "inspect" ? qsTr("Stack Inspector")
                        : settings.page === "writer" ? (writer.statistics ? "ΣDAT" : qsTr("Matrix Writer")) + " · " + writer.dimensions
                        : settings.editingPair ? qsTr("Complex") + " · " + win.complexMode
                        : settings.page ? settings.actions.find(action => action[0] === settings.page)[1] : qsTr("Settings")
                    font.bold: true
                    Layout.fillWidth: true
                    fontSizeMode: Text.HorizontalFit
                }
                ToolButton {
                    text: settings.browsing && history.storing ? qsTr("Cancel") : settings.inspectingResult ? qsTr("Back") : settings.editingDraft ? qsTr("Cancel") : settings.page && !settings.inspecting && !settings.browsing ? qsTr("All settings") : qsTr("Close")
                    id: settingsBack
                    objectName: "settings-back"
                    onClicked: {
                        if (settings.browsing && history.storing) history.cancelStore()
                        else if (settings.inspectingResult) settings.backToHistory()
                        else if (settings.editingStatistics) settings.returnToStatistics()
                        else if (settings.page && !settings.editingDraft && !settings.inspecting && !settings.browsing) settings.page = ""
                        else settings.close()
                    }
                }
            }
            Repeater {
                model: settings.actions.length
                delegate: AbstractButton {
                    id: option
                    required property int index
                    readonly property var modelData: settings.actions[index]
                    objectName: "option-" + modelData[0]
                    Shortcut {
                        sequence: /^F[0-9]+$/.test(option.modelData[2]) ? option.modelData[2] : ""
                        enabled: option.visible && settings.opened
                        onActivated: settings.choose(option.modelData[0])
                    }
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
            ColumnLayout {
                id: units
                visible: settings.page === "units"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: win.scaled(6)
                readonly property var categories: [
                    [qsTr("Length"), "nm um mm cm m km in ft yd mi nmi"],
                    [qsTr("Area"), "mm^2 cm^2 m^2 km^2 in^2 ft^2 yd^2 mi^2 ha acre"],
                    [qsTr("Volume"), "cm^3 m^3 in^3 ft^3 mL L tsp tbsp floz cup pt qt gal galUK"],
                    [qsTr("Mass"), "ug mg g kg t oz lb st"],
                    [qsTr("Time"), "ns us ms s min hr d wk"],
                    [qsTr("Speed"), "m/s km/hr ft/s mph knot"],
                    [qsTr("Temperature"), "degC degF K degR"],
                    [qsTr("Angle"), "deg rad grad arcmin arcsec"],
                    [qsTr("Force and pressure"), "N kN lbf Pa kPa MPa bar atm psi torr"],
                    [qsTr("Energy and power"), "J kJ cal kcal Wh kWh W kW MW hp"],
                    [qsTr("Frequency"), "Hz kHz MHz GHz"],
                    [qsTr("Electrical units"), "A mA V mV kV ohm kohm F uF C H"],
                    [qsTr("Other SI base units"), "mol cd"]
                ]
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Select a unit to attach it to x or convert x.")
                }
                ComboBox {
                    id: category
                    objectName: "unitCategory"
                    Layout.fillWidth: true
                    model: units.categories.map(group => group[0])
                }
                GridLayout {
                    columns: 3
                    columnSpacing: win.scaled(5)
                    rowSpacing: win.scaled(5)
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: Math.ceil(choices.count / columns) * win.scaled(52)
                    Layout.maximumHeight: Layout.preferredHeight
                    Repeater {
                        id: choices
                        model: units.categories[category.currentIndex]?.[1].split(" ") ?? []
                        delegate: MenuKey {
                            required property string modelData
                            objectName: "unit-" + modelData
                            text: modelData
                            onClicked: {
                                settings.close()
                                win.run("unit:" + modelData)
                            }
                        }
                    }
                }
                Item { Layout.fillHeight: true; Layout.preferredHeight: 0 }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: win.scaled(42)
                    spacing: win.scaled(5)
                    Repeater {
                        model: ["convert", "ubase"]
                        delegate: MenuKey {
                            required property string modelData
                            objectName: "unit-" + modelData
                            operation: true
                            text: modelData.toUpperCase()
                            onClicked: {
                                settings.close()
                                win.run(modelData)
                            }
                        }
                    }
                }
            }
            HistoryBrowser {
                id: history
                visible: settings.browsing
                Layout.fillWidth: true
                Layout.fillHeight: true
                unit: win.uiScale
                accent: win.accent
                ink: win.ink
                sourceView: calculator
                closeButton: settingsBack
                onInspectRequested: number => inspector.showValue(0, number)
                onRecallRequested: number => {
                    if (variables ? calculator.recallVariable(number) : calculator.recallResult(number)) stack.positionViewAtBeginning()
                    settings.close()
                }
            }
            ColumnLayout {
                id: inspector
                visible: settings.inspecting
                Layout.fillWidth: true
                Layout.fillHeight: true
                property var values: ({})
                property int depth: 0
                property string copied: ""
                property bool levelActions: false
                property string resultId: ""
                function openLevel(number: int) {
                    inspect(number)
                    levelActions = !win.screenData.editing
                }
                function inspect(number: int) {
                    showValue(number, "")
                }
                function showValue(number: int, result: string) {
                    levelActions = false
                    resultId = result
                    values = !result ? calculator.inspectLevel(number) : history.variables
                        ? calculator.inspectVariable(result) : calculator.inspectResult(result)
                    depth = number
                    copied = ""
                    settings.page = "inspect"
                    settings.open()
                    if (values.cells) {
                        Qt.callLater(() => arrayInspector.select(0, 0))
                        return
                    }
                    const flickable = inspectionScroll.contentItem as Flickable
                    flickable.contentY = 0
                }
                function copy(key: string) {
                    calculator.copyText(key === "cell" ? arrayInspector.cell.literal : values[key])
                    if (resultId) {
                        history.copied = key === "literal" ? resultId : ""
                        settings.backToHistory()
                        return
                    }
                    if (values.cells) arrayInspector.restoreFocus()
                    copied = key
                }
                Shortcut {
                    sequence: "Ctrl+C"
                    enabled: settings.visible && settings.inspecting && !!inspector.values.literal
                    onActivated: inspector.copy("literal")
                }
                Label {
                    objectName: "inspectedLevel"
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: !inspector.values.literal ? qsTr("Empty stack")
                        : (inspector.resultId ? (history.variables ? inspector.resultId : qsTr("Result #%1").arg(inspector.resultId)) : qsTr("Level %1").arg(inspector.depth))
                          + (inspector.values.cells ? " · " + (inspector.values.matrix
                             ? qsTr("Matrix (%1)").arg(inspector.values.dimensions)
                             : qsTr("Vector (%1)").arg(inspector.values.dimensions)) : "")
                          + (inspector.values.real !== undefined ? " · " + win.complexMode : "")
                    color: win.accent
                }
                ArrayInspector {
                    id: arrayInspector
                    onCellChanged: inspector.copied = ""
                    visible: !!inspector.values.cells
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    values: inspector.values
                    model: calculator.inspection
                    unit: win.uiScale
                    accent: win.accent
                    ink: win.ink
                    comma: win.screenData.decimalComma
                }
                ScrollView {
                    id: inspectionScroll
                    visible: !inspector.values.cells
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    clip: true
                    ColumnLayout {
                        id: inspectionFields
                        width: inspectionScroll.availableWidth - win.scaled(8)
                        spacing: win.scaled(6)
                        Repeater {
                            id: fieldRows
                            model: [
                                ["real", qsTr("Real part"), true],
                                ["imaginary", qsTr("Imaginary part"), true],
                                ["magnitude", qsTr("Magnitude"), true],
                                ["argument", qsTr("Angle") + " · " + win.angleUnit, true],
                                ["fraction", qsTr("Fraction")],
                                ["decimal", qsTr("Decimal value"), true],
                                ["unit", qsTr("Unit")],
                                ["2", "BIN"], ["8", "OCT"], ["10", "DEC"], ["16", "HEX"],
                                ["list", qsTr("List (%1)").arg(inspector.values.count ?? 0)],
                                ["string", qsTr("String")],
                                ["program", qsTr("Program")],
                                ["expression", qsTr("Expression")],
                                ["value", qsTr("Value")]
                            ].filter(field => inspector.values[field[0]] !== undefined)
                            delegate: ColumnLayout {
                                id: part
                                required property var modelData
                                readonly property string key: modelData[0]
                                readonly property string value: inspector.values[key] ?? ""
                                Layout.fillWidth: true
                                spacing: win.scaled(1)
                                RowLayout {
                                    Layout.fillWidth: true
                                    Label {
                                        text: part.modelData[1]
                                        color: win.accent
                                        font.bold: true
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        fontSizeMode: Text.HorizontalFit
                                    }
                                    MenuKey {
                                        objectName: "copy-" + part.key
                                        visible: part.value.length > 0 && fieldRows.count > 1
                                        Layout.fillWidth: false
                                        Layout.preferredWidth: win.scaled(82)
                                        Layout.preferredHeight: win.scaled(32)
                                        operation: true
                                        text: (inspector.copied === part.key ? "✓ " : "") + qsTr("Copy")
                                        Accessible.name: qsTr("Copy") + " " + part.modelData[1]
                                        onClicked: inspector.copy(part.key)
                                    }
                                }
                                Label {
                                    objectName: "inspect-" + part.key
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    Layout.preferredWidth: 1
                                    font.family: stack.typeface
                                    font.pixelSize: win.scaled(13)
                                    wrapMode: Text.WrapAnywhere
                                    textFormat: Text.PlainText
                                    text: !part.value ? (inspector.values[part.key + "Error"] ?? "")
                                          : part.modelData[2] && win.screenData.decimalComma ? part.value.replace(".", ",") : part.value
                                }
                            }
                        }
                    }
                }
                RowLayout {
                    visible: !!inspector.values.cells
                    Layout.fillWidth: true
                    Layout.preferredHeight: win.scaled(38)
                    MenuKey {
                        objectName: "copy-cell"
                        operation: true
                        text: (inspector.copied === "cell" ? "✓ " : "") + qsTr("Copy cell")
                        onClicked: inspector.copy("cell")
                    }
                    MenuKey {
                        objectName: "copy-table"
                        operation: true
                        text: (inspector.copied === "table" ? "✓ " : "") + qsTr("Copy as table")
                        onClicked: inspector.copy("table")
                    }
                }
                MenuKey {
                    objectName: "copy-literal"
                    visible: !!inspector.values.literal
                    text: (inspector.copied === "literal" ? "✓ " : "") + (inspector.values.matrix
                        ? qsTr("Copy matrix") : inspector.values.vector ? qsTr("Copy vector") : qsTr("Copy value"))
                        + (Qt.platform.os === "osx" ? "  (⌘C)" : "  (Ctrl+C)")
                    Layout.fillHeight: false
                    Layout.preferredHeight: win.scaled(40)
                    operation: true
                    onClicked: inspector.copy("literal")
                }
                RowLayout {
                    visible: inspector.levelActions
                    Layout.fillWidth: true
                    Layout.preferredHeight: win.scaled(40)
                    MenuKey {
                        objectName: "level-move"
                        text: qsTr("Move to X")
                        enabled: inspector.depth > 1
                        opacity: enabled ? 1 : 0.4
                        onClicked: {
                            if (calculator.moveLevel(inspector.depth)) stack.positionViewAtBeginning()
                            settings.close()
                        }
                    }
                    MenuKey {
                        objectName: "level-delete"
                        text: qsTr("Delete")
                        onClicked: {
                            calculator.deleteLevel(inspector.depth)
                            settings.close()
                        }
                    }
                }
            }
            ColumnLayout {
                id: editor
                enabled: visible
                visible: settings.editingPair
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: win.scaled(4)
                property TextField current: realField
                property string error: ""
                function begin() {
                    realField.clear()
                    imaginaryField.clear()
                    error = ""
                    settings.page = "pair"
                    realField.forceActiveFocus()
                }
                function submit() {
                    error = calculator.enterComplex(realField.text, imaginaryField.text)
                    if (error) return
                    settings.close()
                    stack.positionViewAtBeginning()
                }
                component PartField: TextField {
                    required property string caption
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredHeight: win.scaled(42)
                    placeholderText: caption
                    placeholderTextColor: Qt.alpha(win.ink, 0.7)
                    Accessible.name: caption
                    selectByMouse: true
                    onActiveFocusChanged: if (activeFocus) editor.current = this
                    onTextChanged: editor.error = ""
                    onAccepted: editor.submit()
                }
                PartField {
                    id: realField
                    objectName: "complexReal"
                    caption: qsTr("Real part")
                    KeyNavigation.tab: imaginaryField
                }
                PartField {
                    id: imaginaryField
                    objectName: "complexImaginary"
                    caption: qsTr("Imaginary part")
                    KeyNavigation.tab: realField
                }
                Label {
                    Layout.fillWidth: true
                    Layout.preferredHeight: win.scaled(20)
                    objectName: "complexError"
                    text: editor.error
                    color: win.accent
                    fontSizeMode: Text.HorizontalFit
                    horizontalAlignment: Text.AlignHCenter
                }
                GridLayout {
                    columns: 4
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    columnSpacing: win.scaled(4)
                    rowSpacing: win.scaled(4)
                    Repeater {
                        model: ["7","8","9","⌫","4","5","6","E","1","2","3","−","0",".","+","⇥"]
                        delegate: MenuKey {
                            required property string modelData
                            objectName: "pair-" + modelData
                            text: modelData === "." ? win.label(".") : modelData
                            focusPolicy: Qt.NoFocus
                            onClicked: {
                                const field = editor.current
                                if (text === "⇥") {
                                    (field === realField ? imaginaryField : realField).forceActiveFocus()
                                    return
                                }
                                if (field.selectedText.length)
                                    field.remove(field.selectionStart, field.selectionEnd)
                                else if (text === "⌫" && field.cursorPosition > 0)
                                    field.remove(field.cursorPosition - 1, field.cursorPosition)
                                if (text !== "⌫")
                                    field.insert(field.cursorPosition, text === "−" ? "-" : text)
                            }
                        }
                    }
                }
                MenuKey {
                    objectName: "complexSubmit"
                    text: qsTr("Enter complex number")
                    operation: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: win.scaled(40)
                    onClicked: editor.submit()
                }
            }
            ColumnLayout {
                visible: settings.page === "complex"
                Shortcut {
                    sequence: "I"
                    enabled: settings.visible && settings.page === "complex"
                    onActivated: settings.runAndClose("imaginaryUnit")
                }
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: win.scaled(6)
                Shortcut {
                    sequence: "E"
                    enabled: settings.visible && settings.page === "complex"
                    onActivated: editor.begin()
                }
                MenuKey {
                    objectName: "complex-editor"
                    Layout.fillHeight: false
                    Layout.preferredHeight: win.scaled(40)
                    text: qsTr("Enter complex number") + "  (E)"
                    labelSize: 14
                    onClicked: editor.begin()
                }
                GridLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    columns: 3
                    columnSpacing: win.scaled(5)
                    rowSpacing: win.scaled(5)
                    Repeater {
                        model: [
                            ["imaginaryUnit", "i", qsTr("Imaginary unit")],
                            ["r→c", "R→C", qsTr("Combine")], ["c→r", "C→R", qsTr("Split")],
                            ["re", "RE", qsTr("Real part")], ["im", "IM", qsTr("Imaginary part")],
                            ["conj", "CONJ", qsTr("Conjugate")],
                            ["abs", "ABS", qsTr("Magnitude")], ["arg", "ARG", qsTr("Angle")],
                            ["sign", "SIGN", qsTr("Direction")]
                        ]
                        delegate: MenuKey {
                            id: complexKey
                            required property var modelData
                            objectName: "complex-" + modelData[0]
                            text: modelData[1] + " " + modelData[2]
                            onClicked: settings.runAndClose(modelData[0])
                            contentItem: ColumnLayout {
                                spacing: 0
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    font.bold: true
                                    font.pixelSize: win.scaled(17)
                                    color: win.accent
                                    text: complexKey.modelData[1]
                                }
                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    Layout.preferredHeight: win.scaled(30)
                                    verticalAlignment: Text.AlignVCenter
                                    fontSizeMode: Text.Fit
                                    font.pixelSize: win.scaled(12)
                                    minimumPixelSize: win.scaled(9)
                                    wrapMode: Text.WordWrap
                                    text: complexKey.modelData[2]
                                }
                            }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: win.scaled(44)
                    spacing: win.scaled(5)
                    Repeater {
                        model: ["rect", "polar"]
                        delegate: MenuKey {
                            required property string modelData
                            objectName: "complex-" + modelData
                            labelSize: 16
                            operation: win.screenData.complexMode === modelData.toUpperCase()
                            text: (operation ? "✓ " : "") + modelData.toUpperCase()
                            onClicked: settings.runAndClose(modelData)
                        }
                    }
                }
            }
            GridLayout {
                id: matrixMenu
                visible: settings.page === "matrix"
                Layout.fillWidth: true
                Layout.fillHeight: true
                columns: 3
                columnSpacing: win.scaled(5)
                rowSpacing: win.scaled(5)
                readonly property bool canEdit: {
                    if (!visible || win.screenData.editing) return false
                    const x = calculator.inspectLevel(1)
                    return !!(x.matrix || x.vector)
                }
                Shortcut {
                    sequence: "E"
                    enabled: matrixMenu.visible && matrixMenu.canEdit
                    onActivated: settings.beginArray("edit", false)
                }
                Shortcut {
                    sequence: "M"
                    enabled: matrixMenu.visible
                    onActivated: settings.beginArray("matrix", false)
                }
                Shortcut {
                    sequence: "V"
                    enabled: matrixMenu.visible
                    onActivated: settings.beginArray("vector", false)
                }
                Repeater {
                    model: [["matrix", qsTr("New matrix"), "M"], ["vector", qsTr("New vector"), "V"],
                            ["edit", qsTr("Edit x"), "E"]]
                    delegate: MenuKey {
                        id: matrixAction
                        Layout.preferredHeight: 1.3
                        required property var modelData
                        objectName: "matrix-" + modelData[0]
                        enabled: modelData[0] !== "edit" || matrixMenu.canEdit
                        opacity: enabled ? 1 : 0.4
                        operation: true
                        text: modelData[1] + "\n" + modelData[2]
                        contentItem: Label {
                            text: matrixAction.text
                            color: win.accent
                            font.pixelSize: win.scaled(14)
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            wrapMode: Text.WordWrap
                            fontSizeMode: Text.Fit
                            minimumPixelSize: win.scaled(9)
                        }
                        onClicked: settings.beginArray(modelData[0], true)
                    }
                }
                Repeater {
                    model: calculator.matrixKeys
                    delegate: MenuKey {
                        required property string modelData
                        objectName: "matrix-" + modelData
                        text: modelData.toUpperCase()
                        onClicked: {
                            settings.close()
                            win.run(modelData)
                        }
                    }
                }
                MenuKey {
                    objectName: "matrix-multiline"
                    Layout.columnSpan: 3
                    checkable: true
                    checked: win.prefs.multilineMatrices
                    text: qsTr("Multiline matrices") + (checked ? "   ✓" : "   –")
                    onClicked: win.run("multilineMatrices")
                }
            }
            MatrixWriter {
                id: writer
                objectName: "matrixWriter"
                visible: settings.page === "writer"
                Layout.fillWidth: true
                Layout.fillHeight: true
                draft: calculator.draft
                unit: win.uiScale
                accent: win.accent
                ink: win.ink
                panel: win.panel
                comma: win.screenData.decimalComma
                onSubmitted: {
                    error = calculator.submitArray()
                    if (error) return
                    if (writer.statistics) {
                        settings.returnToStatistics()
                        return
                    }
                    settings.close()
                    stack.positionViewAtBeginning()
                }
            }
            ColumnLayout {
                id: statistics
                visible: settings.page === "statistics"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: win.scaled(5)
                property bool regression: false
                readonly property var equations: ({
                    linfit: "y = b + mx", logfit: "y = b + m ln(x)",
                    expfit: "y = b exp(mx)", pwrfit: "y = b xᵐ"
                })
                readonly property int columns: win.screenData.statColumns
                readonly property bool editable: win.screenData.canEditStatistics
                Shortcut {
                    sequence: "E"
                    enabled: statistics.visible && statistics.editable
                    onActivated: settings.beginArray("statistics", false)
                }
                Shortcut { sequence: "R"; enabled: statistics.visible; onActivated: statistics.regression = true }
                Shortcut { sequence: "D"; enabled: statistics.visible; onActivated: statistics.regression = false }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: win.scaled(36)
                    Label {
                        objectName: "stat-dimensions"
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        color: win.accent
                        font.bold: true
                        fontSizeMode: Text.HorizontalFit
                        text: "ΣDAT   " + win.screenData.observations + " × " + statistics.columns
                    }
                    MenuKey {
                        objectName: "stat-edit"
                        Layout.preferredWidth: 1.35
                        operation: true
                        enabled: statistics.editable
                        opacity: enabled ? 1 : 0.4
                        text: qsTr("Edit data") + "  ·  E"
                        onClicked: settings.beginArray("statistics", true)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: win.scaled(35)
                    MenuKey {
                        objectName: "stat-data"
                        text: qsTr("Data")
                        operation: !statistics.regression
                        labelSize: 14
                        onClicked: statistics.regression = false
                    }
                    MenuKey {
                        objectName: "stat-regression"
                        text: qsTr("Regression")
                        operation: statistics.regression
                        labelSize: 14
                        onClicked: statistics.regression = true
                    }
                }
                GridLayout {
                    visible: !statistics.regression
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: win.scaled(300)
                    columns: 3
                    columnSpacing: win.scaled(4)
                    rowSpacing: win.scaled(4)
                    Repeater {
                        model: [
                            ["sig+", "Σ+", qsTr("Add x")], ["sig-", "Σ−", qsTr("Return last")],
                            ["nsig", "NΣ", qsTr("Count")], ["stosig", "STOΣ", qsTr("Store data")],
                            ["rclsig", "RCLΣ", qsTr("Recall data")], ["clsig", "CLΣ", qsTr("Clear data")],
                            ["mean", "MEAN", qsTr("Mean")], ["median", "MEDIAN", qsTr("Median")],
                            ["tot", "TOT", qsTr("Total")], ["minsig", "MINΣ", qsTr("Minimum")],
                            ["sdev", "SDEV", qsTr("Sample std. dev.")], ["var", "VAR", qsTr("Sample variance")],
                            ["maxsig", "MAXΣ", qsTr("Maximum")], ["psdev", "PSDEV", qsTr("Population std. dev.")],
                            ["pvar", "PVAR", qsTr("Population variance")]
                        ]
                        delegate: MenuKey {
                            id: stat
                            required property var modelData
                            objectName: "stat-" + modelData[0]
                            text: modelData[1] + " " + modelData[2]
                            onClicked: settings.runAndClose(modelData[0])
                            contentItem: ColumnLayout {
                                spacing: 0
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    font.bold: true
                                    color: win.accent
                                    text: stat.modelData[1]
                                }
                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    Layout.fillHeight: true
                                    Layout.minimumHeight: 0
                                    verticalAlignment: Text.AlignVCenter
                                    fontSizeMode: Text.Fit
                                    font.pixelSize: win.scaled(12)
                                    minimumPixelSize: win.scaled(8)
                                    wrapMode: Text.Wrap
                                    elide: Text.ElideRight
                                    maximumLineCount: 2
                                    text: stat.modelData[2]
                                }
                            }
                        }
                    }
                }
                ColumnLayout {
                    id: regressionPanel
                    visible: statistics.regression
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: win.scaled(300)
                    spacing: win.scaled(4)

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: win.scaled(56)
                        spacing: win.scaled(8)
                        Repeater {
                            model: [qsTr("Independent column"), qsTr("Dependent column")]
                            delegate: ColumnLayout {
                                id: selector
                                required property string modelData
                                required property int index
                                readonly property int value: index === 0 ? win.screenData.xColumn : win.screenData.yColumn
                                readonly property string name: index === 0 ? "xcol" : "ycol"
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.preferredWidth: 1
                                spacing: win.scaled(2)
                                Label {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    horizontalAlignment: Text.AlignHCenter
                                    text: (selector.index === 0 ? "X  ·  " : "Y  ·  ") + selector.modelData
                                    fontSizeMode: Text.HorizontalFit
                                    font.pixelSize: win.scaled(12)
                                    minimumPixelSize: win.scaled(9)
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    spacing: 0
                                    MenuKey {
                                        objectName: "stat-" + selector.name + "-minus"
                                        text: "−"
                                        autoRepeat: true
                                        enabled: selector.value > 1
                                        opacity: enabled ? 1 : 0.35
                                        onClicked: calculator.selectColumn(selector.index === 0,
                                            Math.min(selector.value - 1, Math.max(1, statistics.columns)))
                                    }
                                    Label {
                                        objectName: "stat-" + selector.name
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        horizontalAlignment: Text.AlignHCenter
                                        fontSizeMode: Text.HorizontalFit
                                        minimumPixelSize: win.scaled(10)
                                        font.bold: true
                                        color: selector.value > statistics.columns ? win.ink : win.accent
                                        text: selector.value
                                    }
                                    MenuKey {
                                        objectName: "stat-" + selector.name + "-plus"
                                        text: "+"
                                        autoRepeat: true
                                        enabled: selector.value < statistics.columns
                                        opacity: enabled ? 1 : 0.35
                                        onClicked: calculator.selectColumn(selector.index === 0, selector.value + 1)
                                    }
                                }
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: win.scaled(33)
                        Layout.topMargin: win.scaled(3)
                        Label {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: win.screenData.error || qsTr("Fit model")
                            font.bold: true
                            font.pixelSize: win.scaled(13)
                            minimumPixelSize: win.scaled(9)
                            fontSizeMode: Text.HorizontalFit
                            elide: Text.ElideRight
                        }
                        MenuKey {
                            objectName: "stat-bestfit"
                            Layout.fillWidth: false
                            Layout.preferredWidth: win.scaled(88)
                            text: "BESTFIT"
                            labelSize: 12
                            onClicked: win.run("bestfit")
                        }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: win.scaled(96)
                        columns: 2
                        rowSpacing: win.scaled(4)
                        columnSpacing: win.scaled(8)
                        Repeater {
                            model: ["linfit", "logfit", "expfit", "pwrfit"]
                            delegate: MenuKey {
                                id: fit
                                required property string modelData
                                objectName: "stat-" + modelData
                                operation: modelData === win.screenData.fitModel
                                text: modelData.toUpperCase()
                                onClicked: win.run(modelData)
                                contentItem: ColumnLayout {
                                    spacing: 0
                                    Label {
                                        Layout.alignment: Qt.AlignHCenter
                                        color: fit.operation ? win.accent : win.ink
                                        font.bold: true
                                        font.pixelSize: win.scaled(13)
                                        text: (fit.operation ? "✓ " : "") + fit.text
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        Layout.minimumHeight: 0
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        font.pixelSize: win.scaled(12)
                                        minimumPixelSize: win.scaled(9)
                                        fontSizeMode: Text.Fit
                                        text: statistics.equations[fit.modelData]
                                    }
                                }
                            }
                        }
                    }
                    Label {
                        Layout.topMargin: win.scaled(3)
                        text: qsTr("Calculate")
                        font.bold: true
                        font.pixelSize: win.scaled(13)
                    }
                    Repeater {
                        model: [["corr", "cov", "lr"], ["predx", "predy"]]
                        delegate: RowLayout {
                            id: fitRow
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredHeight: win.scaled(39)
                            spacing: win.scaled(8)
                            Repeater {
                                model: fitRow.modelData
                                delegate: MenuKey {
                                    required property string modelData
                                    objectName: "stat-" + modelData
                                    text: modelData.toUpperCase()
                                    labelSize: 14
                                    onClicked: settings.runAndClose(modelData)
                                }
                            }
                        }
                    }
                }
            }
            ScrollView {
                visible: settings.page === "about"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                id: details
                Label {
                    objectName: "settingsDetails"
                    width: details.availableWidth
                    wrapMode: Text.Wrap
                    lineHeight: 1.25
                    text: qsTr("OmaRPN %1").arg(Qt.application.version) + "\nEcho Three, LLC\n\n" + qsTr("A scientific RPN calculator for Omarchy. Built with Qt and MPFR. MIT license.")
                }
            }
        }
    }
    KeyReference {
        id: help
        scaleFactor: win.uiScale
        rtl: win.rightToLeft
        ink: win.ink
        panel: win.panel
        accent: win.accent
        radius: theme.radius
    }
}
