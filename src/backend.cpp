#include "backend.h"
#include <QIODevice>
#include <QClipboard>
#include <QGuiApplication>
#include <QDataStream>
#include "decimal.h"
#include <QRegularExpression>
#include <QLocale>

static QStringList numbers(QStringList values, const QString &entry = {}) {
    for (auto &value : values)
        value = Decimal::display(value);
    if (!entry.isEmpty()) values.append(entry);
    return values;
}

QStringList Backend::rows() const {
    return numbers(state.stack, state.input);
}

QStringList Backend::memory() const {
    return numbers(state.registers);
}

QByteArray Backend::save() const {
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint32(0x52504e31) << state.stack << state.input << state.registers << state.degrees;
    return data;
}

void Backend::restore(const QByteArray &data) {
    State s;
    QDataStream in(data);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 header = 0;
    in >> header;
    if (header == 0x52504e31) {
        in >> s.stack >> s.input >> s.registers >> s.degrees;
    } else if (header <= 100) {
        // The first release stored QList<double> and no format marker.
        in.device()->seek(0);
        QList<double> stack, registers;
        in >> stack >> s.input >> registers >> s.degrees;
        s.registers.clear();
        for (double v : stack) s.stack << QString::number(v, 'g', QLocale::FloatingPointShortest);
        for (double v : registers) s.registers << QString::number(v, 'g', QLocale::FloatingPointShortest);
    } else return;
    static const QRegularExpression entry("\\A-?[0-9]+(?:\\.[0-9]*)?(?:e-?[0-9]*)?\\z");
    if (in.status() != QDataStream::Ok || !in.atEnd() || s.registers.size() != 6 ||
        s.stack.size() + !s.input.isEmpty() > 100 || s.input.size() > 26 ||
        (!s.input.isEmpty() && !entry.match(s.input).hasMatch())) return;
    for (auto *list : {&s.stack, &s.registers}) {
        for (QString &value : *list) {
            value = Decimal::parse(value);
            if (value.isEmpty()) return;
        }
    }
    state = s;
    message.clear();
    undo.clear();
    redo.clear();
    emit changed();
}

void Backend::press(QString key) {
    message.clear();
    if (key == "undo" || key == "redo") {
        auto &from = key == "undo" ? undo : redo;
        auto &to = key == "undo" ? redo : undo;
        if (!from.isEmpty()) {
            to.append(state);
            state = from.takeLast();
        }
    } else if (key == "copy") {
        if (editing()) QGuiApplication::clipboard()->setText(state.input);
        else if (!state.stack.isEmpty()) QGuiApplication::clipboard()->setText(state.stack.last());
    } else {
        // Commit an entry and its operation together, including on undo.
        State before = state;
        message = apply(key);
        if (!message.isEmpty()) {
            state = before;
        } else if (state.input != before.input || state.stack != before.stack ||
                   state.registers != before.registers || state.degrees != before.degrees) {
            undo.append(before);
            if (undo.size() > 100) undo.removeFirst();
            redo.clear();
        }
    }
    emit changed();
}

QString Backend::apply(QString key) {
    auto &s = state.stack;
    auto &input = state.input;
    const QString missing = tr("Need more values");
    const QString invalid = tr("Invalid number");
    const QString full = tr("Stack full");
    if (key == "space") {
        if (!editing()) return {};
        key = "enter";
    }
    if (key == "clear") {
        input.clear();
        s.clear();
        return {};
    }
    if (key == "angle") {
        state.degrees = !degrees();
        return {};
    }
    if (key == "back" || key == "drop") {
        if (editing()) {
            input.chop(key == "back" ? 1 : input.size());
            if (input == "-") input.clear();
        }
        else if (!s.isEmpty()) s.removeLast();
        return {};
    }
    if (key.size() == 1 && QString("0123456789.e").contains(key)) {
        if (s.size() >= 100) return full;
        if (key == "." && (input.contains('.') || input.contains('e'))) return {};
        if (key == "e" && input.contains('e')) return {};
        if (!editing() && (key == "." || key == "e")) input = key == "." ? "0" : "1";
        if (input.size() >= 24) return invalid;
        input += key;
        return {};
    }
    if (key == "sign" && editing()) {
        int pos = input.indexOf('e') + 1;
        if (input.mid(pos, 1) == "-") input.remove(pos, 1);
        else input.insert(pos, '-');
        return {};
    }
    if (editing()) {
        const auto value = Decimal::parse(input);
        if (value.isEmpty()) return invalid;
        s.append(value);
        input.clear();
        if (key == "enter") return {};
    }
    if (key == "roll") {
        if (s.size() < 2) return missing;
        s.move(0, s.size() - 1);
        return {};
    }
    const auto name = key.startsWith("sto") ? key.mid(3) : key;
    int reg = name.size() == 1 ? QString("ABCDEF").indexOf(name) : -1;
    if (reg >= 0 && key.startsWith("sto")) {
        if (s.isEmpty()) return missing;
        state.registers[reg] = s.last();
        return {};
    }
    if (reg >= 0 || key == "pi" || key == "euler" || key == "paste" || key == "enter" || key == "over") {
        if (s.size() >= 100) return full;
        if (reg >= 0) s.append(state.registers[reg]);
        else if (key == "pi") s.append(Decimal::pi());
        else if (key == "euler") s.append(Decimal::calculate("exp", "1", "0", false));
        else if (key == "paste") {
            const auto value = Decimal::parse(QGuiApplication::clipboard()->text().trimmed());
            if (value.isEmpty()) return invalid;
            s.append(value);
        } else {
            int depth = key == "over" ? 2 : 1;
            if (s.size() < depth) return missing;
            QString value = s.at(s.size() - depth);
            s.append(value);
        }
        return {};
    }
    if (s.isEmpty()) return missing;
    const auto x = s.takeLast();
    const bool binary = key == "swap" || key == "root" || (key.size() == 1 && QString("+-*/^%").contains(key));
    if (binary && s.isEmpty()) return missing;
    if (key == "swap") {
        s.insert(s.size()-1, x);
        return {};
    }
    const auto y = !binary ? QString("0") : key == "%" ? s.last() : s.takeLast();
    const auto result = Decimal::calculate(key, x, y, degrees());
    if (result.isEmpty()) return tr("Math error");
    s.append(result);
    return {};
}
