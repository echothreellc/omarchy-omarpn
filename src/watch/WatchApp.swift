import SwiftUI

@main
struct OmaRPNWatchApp: App {
    var body: some Scene {
        WindowGroup {
            CalculatorWatch()
        }
    }
}

private enum Shift: String {
    case left, right

    var tint: Color {
        self == .left ? Color(red: 0.78, green: 0.69, blue: 1) : Color(red: 0.41, green: 0.90, blue: 0.94)
    }
}

private struct CalculatorSnapshot {
    let stack: [String]
    let entry: String
    let error: String
    let shift: Shift?
    let canUndo: Bool

    init(_ values: [String: Any]) {
        stack = values["stack"] as? [String] ?? []
        entry = values["entry"] as? String ?? ""
        error = values["error"] as? String ?? ""
        shift = Shift(rawValue: values["shift"] as? String ?? "")
        canUndo = values["canUndo"] as? Bool ?? false
    }
}

private struct CalculatorKey {
    let id: String
    let face: String
    var left: String? = nil
    var right: String? = nil

    func alternate(_ shift: Shift?) -> String? {
        switch shift {
        case .left: left
        case .right: right
        case nil: nil
        }
    }
}

private struct CalculatorWatch: View {
    @State private var calculator = WatchCalculator()
    @State private var snapshot = CalculatorSnapshot([:])
    @State private var level = 1
    @FocusState private var displayFocused: Bool

    private let panel = Color(red: 0.075, green: 0.093, blue: 0.104)
    private let digits = Color(red: 0.19, green: 0.23, blue: 0.25)
    private let operations = Color(red: 0.13, green: 0.26, blue: 0.29)
    private let lcd = Color(red: 0.78, green: 0.85, blue: 0.67)
    private let lcdInk = Color(red: 0.10, green: 0.19, blue: 0.12)
    private let lcdClock = Color(red: 0.20, green: 0.28, blue: 0.18)
    private let rows = [
        [CalculatorKey(id: "7", face: "7", left: "OVER", right: "→Q"),
         CalculatorKey(id: "8", face: "8", left: "DROP", right: "→Qπ"),
         CalculatorKey(id: "9", face: "9", left: "%", right: "EVAL"),
         CalculatorKey(id: "/", face: "÷")],
        [CalculatorKey(id: "4", face: "4"), CalculatorKey(id: "5", face: "5"),
         CalculatorKey(id: "6", face: "6"), CalculatorKey(id: "*", face: "×")],
        [CalculatorKey(id: "1", face: "1"), CalculatorKey(id: "2", face: "2"),
         CalculatorKey(id: "3", face: "3"), CalculatorKey(id: "-", face: "−")],
        [CalculatorKey(id: "0", face: "0"),
         CalculatorKey(id: ".", face: ".", left: "TSEC", right: "TMSC"),
         CalculatorKey(id: "neg", face: "±", left: "π", right: "e"),
         CalculatorKey(id: "+", face: "+")]
    ]

    private var shownValue: String {
        if !snapshot.error.isEmpty { return snapshot.error }
        if level == 1 && !snapshot.entry.isEmpty { return snapshot.entry }
        return snapshot.stack.indices.contains(level - 1) ? snapshot.stack[level - 1] : "0"
    }

    private var crownPosition: Binding<Double> {
        Binding(get: { Double(level) }, set: { value in
            level = min(max(1, Int(value.rounded())), max(1, snapshot.stack.count))
        })
    }

    var body: some View {
        GeometryReader { geometry in
            let gap: CGFloat = 2.5
            // Leave room for the system clock and the rounded lower corners.
            let top = max(32, geometry.size.height * 0.165)
            let bottom = max(12, geometry.size.height * 0.06)
            let bottomReduction = min(3, bottom - 12)
            let height = geometry.size.height - top - bottom
            let originalDisplayHeight = max(33, height * 0.21)
            let displayHeight = originalDisplayHeight * 0.75
            let controlsHeight = max(18, height * 0.10)
            let keypadHeight = height - controlsHeight - 6 * gap
            let originalEnterHeight = max(0, (keypadHeight - originalDisplayHeight) / 5.25) * 1.25
            let enterHeight = originalEnterHeight * 2 / 3 + 4
            let keyHeight = max(0, (keypadHeight - displayHeight - enterHeight + bottomReduction) / CGFloat(rows.count))
            let keyWidth = (geometry.size.width - 4 - 3 * gap) / 4
            let bottomInset = geometry.size.width * 0.10
            let bottomKeyWidth = (geometry.size.width - 2 * bottomInset - 3 * gap) / 4

            VStack(spacing: gap) {
                display(height: displayHeight)
                HStack(spacing: gap) {
                    control("Undo", icon: "arrow.uturn.backward", height: controlsHeight,
                            enabled: snapshot.canUndo) { press("undo") }
                    shiftKey(.left, height: controlsHeight)
                    shiftKey(.right, height: controlsHeight)
                }
                ForEach(rows.indices, id: \.self) { index in
                    HStack(spacing: gap) {
                        ForEach(rows[index], id: \.id) { key in
                            keyButton(key, width: keyWidth, height: keyHeight)
                        }
                    }
                }
                HStack(spacing: gap) {
                    keyButton(CalculatorKey(id: "enter", face: "ENTER"),
                              width: 3 * bottomKeyWidth + 2 * gap, height: enterHeight)
                    keyButton(CalculatorKey(id: "back", face: "⌫", left: "CLEAR"),
                              width: bottomKeyWidth, height: enterHeight)
                }
            }
            .padding(.horizontal, 2)
            .padding(.top, top)
            .background(alignment: .top) {
                displayPanel(clockHeight: top, readoutHeight: displayHeight)
            }
            .overlay(alignment: .topLeading) {
                statusStrip(width: geometry.size.width, clockHeight: top)
            }
        }
        .ignoresSafeArea(.container)
        .background(panel.ignoresSafeArea())
        .onAppear {
            refresh()
            displayFocused = true
        }
    }

    private func statusStrip(width: CGFloat, clockHeight: CGFloat) -> some View {
        ZStack(alignment: .leading) {
            HStack(spacing: 3) {
                Image(systemName: "square.stack")
                    .font(.system(size: 11, weight: .semibold))
                Text(snapshot.stack.count, format: .number)
                    .monospacedDigit()
            }
            .frame(width: width * 0.32 - 15, alignment: .leading)
            .padding(.leading, 15)
            .accessibilityElement(children: .ignore)
            .accessibilityLabel("Stack depth")
            .accessibilityValue(Text(snapshot.stack.count, format: .number))

            Text(verbatim: "OmaRPN")
                .frame(width: width * 0.36)
                .frame(maxWidth: .infinity)
        }
        .font(.system(size: 15, weight: .semibold))
        .lineLimit(1)
        .minimumScaleFactor(0.75)
        .foregroundStyle(lcd)
        .frame(width: width, height: 20)
        .padding(.top, clockHeight - 25)
    }

    private func displayPanel(clockHeight: CGFloat, readoutHeight: CGFloat) -> some View {
        let height = clockHeight + readoutHeight
        return LinearGradient(stops: [
            .init(color: lcdClock, location: 0),
            .init(color: lcdClock, location: (clockHeight - 5) / height),
            .init(color: lcd, location: (clockHeight + 2) / height),
            .init(color: lcd, location: 1)
        ], startPoint: .top, endPoint: .bottom)
        .frame(height: height)
        .allowsHitTesting(false)
    }

    private func display(height: CGFloat) -> some View {
        Button {
            guard snapshot.entry.isEmpty && !snapshot.stack.isEmpty else { return }
            calculator.duplicate(level)
            refresh()
        } label: {
            HStack(spacing: 5) {
                Text(level == 1 ? "X 1" : level == 2 ? "Y 2" : String(level))
                    .font(.system(size: 14, weight: .bold, design: .monospaced))
                Text(shownValue)
                    .font(.system(size: min(34, height * 0.80), weight: .bold, design: .monospaced))
                    .lineLimit(1)
                    .minimumScaleFactor(0.35)
                    .frame(maxWidth: .infinity, alignment: .trailing)
            }
            .foregroundStyle(lcdInk)
            .padding(.horizontal, 7)
            .frame(height: height)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel("Level \(level), \(shownValue)")
        .accessibilityHint("Turn the Digital Crown to browse. Tap to copy the value onto the stack.")
        .focusable()
        .focused($displayFocused)
        .digitalCrownRotation(crownPosition, from: 1, through: Double(max(2, snapshot.stack.count)),
                              by: 1, sensitivity: .medium, isContinuous: false, isHapticFeedbackEnabled: true)
    }

    private func shiftKey(_ shift: Shift, height: CGFloat) -> some View {
        control(shift == .left ? "Left Shift" : "Right Shift",
                icon: shift == .left ? "arrow.left" : "arrow.right", height: height,
                tint: shift.tint, selected: shift == snapshot.shift) {
            press(shift.rawValue)
        }
    }

    private func control(_ name: String, icon: String, height: CGFloat, tint: Color = .white,
                         enabled: Bool = true, selected: Bool = false, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: icon)
                .font(.system(size: 12, weight: .semibold))
                .foregroundStyle(selected ? panel : tint)
                .frame(maxWidth: .infinity)
                .frame(height: height)
                .background(selected ? tint : digits, in: RoundedRectangle(cornerRadius: 5))
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
        .opacity(enabled ? 1 : 0.48)
        .accessibilityLabel(name)
    }

    private func keyButton(_ key: CalculatorKey, width: CGFloat, height: CGFloat) -> some View {
        let alternate = key.alternate(snapshot.shift)
        let enter = key.id == "enter"
        let color = enter ? Shift.right.tint : "+-*/".contains(key.id) ? operations : digits
        return Button {
            press(key.id)
        } label: {
            Text(alternate ?? key.face)
                .font(.system(size: alternate == nil ? min(18, height * 0.81) : min(12, height * 0.64),
                              weight: .semibold, design: .monospaced))
                .minimumScaleFactor(0.65)
                .lineLimit(1)
                .foregroundStyle(enter ? panel : alternate == nil ? .white : snapshot.shift?.tint ?? .white)
                .frame(width: width, height: height)
                .background(color, in: RoundedRectangle(cornerRadius: 5))
        }
        .buttonStyle(.plain)
        .accessibilityLabel(key.id == "back" && alternate == nil ? "Backspace" : alternate ?? key.face)
    }

    private func press(_ key: String) {
        calculator.press(key)
        refresh()
    }

    private func refresh() {
        snapshot = CalculatorSnapshot(calculator.snapshot)
        level = 1
        displayFocused = true
    }
}
