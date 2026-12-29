#include "backend.h"
#include "matrixmenu.h"

namespace {
const QVariantMap leftKeys{{"space","e"}, {"#","r2b"}, {"base","maskl"}, {"and","nand"}, {"or","nor"}, {"xor","not"},
                           {"shl","rol"}, {"shr","ror"}, {"7","over"}, {"8","drop"}, {"9","%"}, {".","tsec"},
                           {"sin","asin"}, {"cos","acos"}, {"tan","atan"}, {"sqrt","square"},
                           {"^","ten"}, {"inv","exp"}, {"enter","angle"}, {"neg","pi"},
                           {"e","undo"}, {"swap","undo"}, {"back","clear"}};
const QVariantMap rightKeys{{"swap","roll"}, {"#","b2r"}, {"base","maskr"}, {"and","bset"}, {"or","bclr"}, {"xor","btst"},
                            {"shl","popcount"}, {"shr","asr"}, {".","tmsc"}, {"7","toq"}, {"8","toqpi"}, {"9","eval"},
                            {"sqrt","root"}, {"^","log"}, {"inv","ln"}, {"enter","hyp"},
                            {"neg","euler"}};
const QVariantMap hexKeys{{"1","hexA"}, {"2","hexB"}, {"3","hexC"},
                          {"4","hexD"}, {"5","hexE"}, {"6","hexF"}};
const QVariantMap coordinateKeys{{"A","rect"}, {"B","polar"}};
const QVariantMap angleKeys{{"A","deg"}, {"B","rad"}, {"C","grad"}, {"D",""}, {"E",""}, {"F",""}};
const QVariantMap baseKeys{{"A","bin"}, {"B","oct"}, {"C","dec"}, {"D","hex"}, {"E","stws"}, {"F","rcws"}};
const QVariantMap secondKeys{{"A","copy"}, {"B","paste"}, {"C","mod"},
                             {"D","fact"}, {"E","logx"}, {"F","random"}};

QString trig(QString action, bool hyperbolic) {
    if (hyperbolic && (action == "sin" || action == "cos" || action == "tan" ||
                       action == "asin" || action == "acos" || action == "atan"))
        action += 'h';
    return action;
}
}

QString Backend::actionFor(const QString &key) const {
    if (!activeMenu.isEmpty() && baseKeys.contains(key))
        return (activeMenu == "base" ? baseKeys : activeMenu == "angles" ? angleKeys : coordinateKeys)
            .value(key).toString();
    if (entryBase() == 16 && shift == "left" && hexKeys.contains(key)) return hexKeys.value(key).toString();
    if (second && secondKeys.contains(key)) return secondKeys.value(key).toString();
    if (shift == "left" && secondKeys.contains(key)) return "sto" + key;
    if (shift == "left") return trig(leftKeys.value(key, key).toString(), hyperbolic);
    if (shift == "right") return trig(rightKeys.value(key, key).toString(), hyperbolic);
    return trig(key, hyperbolic);
}

// The desktop has no submitted command line. Describe each calculation
// from its actual operands, including the completed entry and shifted keys.
void Backend::recordDesktopResult(const QString &action) {
    if (editing() || !message.isEmpty() || state.stack.isEmpty()) return;
    static const auto standalone = QStringLiteral(
        "pi euler tau phi imaginaryUnit random tsec tmsc nsig mean median tot minsig maxsig "
        "sdev var corr cov lr").split(' ');
    static const auto calculations = QStringLiteral(
        "+ - * / ^ % mod root sqrt square inv neg fact logx ln log exp ten "
        "sin cos tan asin acos atan sinh cosh tanh asinh acosh atanh "
        "and or xor not nand nor shl shr asr rol ror maskl maskr bset bclr btst popcount "
        "r2b b2r toq toqpi eval convert ubase r→c c→r re im conj abs arg sign "
        "utpn utpt utpc utpf predx predy").split(' ');
    if (standalone.contains(action)) {
        recordResult(action);
    } else if (calculations.contains(action) || matrixMenuKeys.contains(action) || action.startsWith("unit:")) {
        auto parts = numbers(state.lastArgs, {}, true);
        parts.append(action);
        recordResult(parts.join(' '));
    }
}

bool Backend::disabledDigit(const QString &key) const {
    return (key.size() == 1 && key[0].digitValue() >= entryBase())
        || (enteringWord() && (key == "." || key == "e"));
}

QVariantMap Backend::display(bool desktop) const {
    QVariantMap commands, left = leftKeys;
    if (entryBase() == 16) left.insert(hexKeys);
    // Include only keys whose action can differ from their physical identity.
    for (const auto &layer : {left, rightKeys, secondKeys}) {
        for (auto it = layer.cbegin(); it != layer.cend(); ++it)
            commands.insert(it.key(), actionFor(it.key()));
    }
    for (auto it = left.begin(); it != left.end(); ++it)
        it.value() = trig(it.value().toString(), hyperbolic);

    QVariantMap snapshot;
    QStringList disabled;
    if (!activeMenu.isEmpty()) {
        for (const auto &key : baseKeys.keys())
            if (commands.value(key).toString().isEmpty()) disabled << key;
    }
    for (const QString &key : QStringList{"2", "3", "4", "5", "6", "7", "8", "9", ".", "space", "e"})
        if (disabledDigit(actionFor(key))) disabled << key;
    snapshot.insert("wordEntry", enteringWord());
    snapshot.insert("hexEntry", entryBase() == 16);
    snapshot.insert("disabled", disabled);
    snapshot.insert("wordSize", state.wordSize);
    snapshot.insert("base", state.base == 2 ? "BIN" : state.base == 8 ? "OCT" : state.base == 16 ? "HEX" : "DEC");
    QVariantMap complexRows;
    snapshot.insert("rows", numbers(state.stack, state.input, false, desktop ? &complexRows : nullptr));
    if (desktop) {
        snapshot.insert("complexRows", complexRows);
        QVariantMap summaries, matrices;
        for (int i = 0; i < state.stack.size(); ++i) {
            const auto &value = state.stack.at(i);
            const auto key = QString::number(i);
            if (value.isVector()) summaries.insert(key, value.arraySummary());
            if (!value.isMatrix()) continue;
            // Only X can take more than one line. Bound formatting work for
            // wide arrays independently of the stored dimensions.
            const bool expand = i == state.stack.size() - 1 && !editing() && preferences["multilineMatrices"].toBool();
            const int rows = qMin(value.rowCount(), expand ? 4 : 1);
            const int columns = qMin(value.columns, 32);
            QVariantList lines;
            for (int r = 0; r < rows; ++r)
                lines.append(QVariant(numbers(value.items.mid(r * value.columns, columns), {}, false)));
            matrices.insert(key, QVariantMap{{"rows", value.rowCount()}, {"columns", value.columns}, {"cells", lines}});
        }
        snapshot.insert("arraySummaries", summaries);
        snapshot.insert("matrixRows", matrices);
    }
    if (lcd.active) {
        snapshot.insert("lcd", lcd.visibleLines());
        snapshot.insert("freeze", lcd.mask);
    }
    snapshot.insert("depth", state.stack.size());
    snapshot.insert("observations", state.observationCount());
    snapshot.insert("fitModel", state.fitModel);
    if (desktop) {
        snapshot.insert("statColumns", state.observations.columns);
        snapshot.insert("xColumn", state.xColumn);
        snapshot.insert("yColumn", state.yColumn);
        snapshot.insert("canEditStatistics", state.observations.items.size() <= arrayLimit);
    }
    snapshot.insert("editing", editing());
    snapshot.insert("error", message);
    snapshot.insert("degrees", degrees());
    snapshot.insert("complexMode", state.polar ? "POLAR" : "RECT");
    snapshot.insert("angleUnit", angleUnit());
    snapshot.insert("decimalComma", decimalComma());
    snapshot.insert("canUndo", canUndo());
    snapshot.insert("canRedo", canRedo());
    auto options = preferences;
    if (!desktop) options.remove("multilineMatrices");
    snapshot.insert("options", options);
    snapshot.insert("shift", shift);
    snapshot.insert("baseMenu", activeMenu == "base");
    snapshot.insert("angleMenu", activeMenu == "angles");
    if (desktop || activeMenu == "coordinates") snapshot.insert("complexMenu", activeMenu == "coordinates");
    snapshot.insert("second", second);
    snapshot.insert("hyperbolic", hyperbolic);
    snapshot.insert("commands", commands);
    snapshot.insert("hexLegends", hexKeys);
    snapshot.insert("left", left);
    snapshot.insert("right", rightKeys);
    return snapshot;
}

void Backend::resetModes() {
    shift.clear();
    activeMenu.clear();
    second = hyperbolic = false;
}

Backend::KeyResult Backend::press(const QString &key, const QString &payload) {
    if (key == "multilineMatrices") {
        configure(key, !preferences[key].toBool());
        return {};
    }
    if (key == "group" || key == "notation" || key == "separator") {
        const int count = key == "notation" ? 4 : key == "separator" ? 3 : 2;
        configure(key, (preferences.value(key).toInt() + 1) % count);
        return {};
    }
    if (key == "places-plus" || key == "places-minus" ||
        key == "significant-plus" || key == "significant-minus") {
        const QString name = key.section('-', 0, 0);
        configure(name, preferences.value(name).toInt() + (key.endsWith("plus") ? 1 : -1));
        return {};
    }

    if (key == "cancel" && editing() && shift.isEmpty() && activeMenu.isEmpty() && !second && !hyperbolic) {
        // Remove only the unfinished input, including SPC-separated operands.
        // Stop at the first operation that changed anything else.
        while (!undo.isEmpty() && editing()) {
            if (!state.sameCalculation(undo.last().snapshot)) break;
            state.input = undo.takeLast().snapshot.input;
        }
        state.input.clear();
        message.clear();
        ++revision;
        emit changed();
        return {};
    }
    auto action = actionFor(key);
    // A base chosen immediately after # belongs only to that word.
    if (activeMenu == "base" && state.input.section(' ', -1) == "#" &&
        (action == "bin" || action == "oct" || action == "dec" || action == "hex"))
        action = action.left(1);
    if (!activeMenu.isEmpty() && action.isEmpty()) return {};
    if (action == "base" || action == "angles" || action == "coordinates") {
        const bool open = activeMenu != action;
        resetModes();
        if (open) activeMenu = action;
    } else if (key == "left" || key == "right") {
        activeMenu.clear();
        second = false;
        shift = shift == key ? QString() : key;
    } else if (key == "second") {
        const bool enable = !second;
        resetModes();
        second = enable;
    } else if (action == "hyp") {
        shift.clear();
        hyperbolic = !hyperbolic;
    } else {
        resetModes();
        if (action == "imaginaryUnit") return {true, execute("paste", "(0,1)")};
        if (key != "cancel" && key != "menu")
            return {true, execute(action, payload)};
    }
    emit changed();
    return {};
}
