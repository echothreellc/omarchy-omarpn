#include "backend.h"
#include <QDateTime>
#include <QCryptographicHash>
#include <algorithm>
#include <cmath>
#include <limits>
#include <QIODevice>
#include <QDataStream>
#include "decimal.h"
#include <QRegularExpression>
#include <QLocale>
#include <QRandomGenerator>

const QStringList Backend::fitModels{"linfit", "logfit", "expfit", "pwrfit"};
const QStringList Backend::statisticsKeys = fitModels + QStringList{
    "utpn", "utpt", "utpc", "utpf",
    "sig+", "sig-", "nsig", "clsig", "stosig", "rclsig", "mean", "median", "tot",
    "minsig", "maxsig", "sdev", "psdev", "var", "pvar",
    "colsig", "xcol", "ycol", "corr", "cov", "bestfit", "lr", "predx", "predy"
};

void Backend::configure(const QString &name, const QVariant &value) {
    if (!preferences.contains(name)) return;
    if (name == "significant") {
        preferences[name] = qBound(1, value.toInt(), 20);
    } else if (name == "places" || name == "notation" || name == "separator") {
        const int limit = name == "places" ? 15 : name == "notation" ? 3 : 2;
        preferences[name] = qBound(0, value.toInt(), limit);
    } else {
        preferences[name] = value.toBool();
    }
    ++revision;
    emit changed();
}

bool Backend::decimalComma() const {
    const int mode = preferences["separator"].toInt();
    return mode == 0 ? QLocale().decimalPoint() == "," : mode == 1;
}

static QString wordText(const QString &text, int base, int bits) {
    const auto suffix = base == 2 ? 'b' : base == 8 ? 'o' : base == 16 ? 'h' : 'd';
    return "#" + Decimal::integerText(text, base, bits) + suffix;
}

static int suffixBase(QChar c) {
    return c == 'b' ? 2 : c == 'o' ? 8 : c == 'd' ? 10 : c == 'h' ? 16 : 0;
}

int Backend::commandBase(const QString &key) {
    return key == "bin" ? 2 : key == "oct" ? 8 : key == "dec" ? 10 : key == "hex" ? 16 : 0;
}

int Backend::entryBase() const {
    if (!enteringWord()) return 10;
    const int base = suffixBase(state.input.back());
    return base ? base : state.base;
}

static QString canonicalUnit(const QString &symbol) {
    if (symbol == "°F") return "degF";
    if (symbol == "°C") return "degC";
    if (symbol == "°") return "deg";
    if (symbol == "′") return "arcmin";
    if (symbol == "″") return "arcsec";
    return symbol;
}

static QString programSource(QStringList words) {
    for (auto &word : words) {
        if (word == "«") word = "<<";
        else if (word == "»") word = ">>";
        else if (word == "→") word = "->";
        else if (!word.startsWith('"') && word.contains('_')) {
            const auto start = word.indexOf('_') + 1;
            word = word.left(start) + canonicalUnit(word.mid(start));
        }
    }
    return words.join(' ');
}

static Decimal::Result parseEntry(const QString &part, int base) {
    if (!part.startsWith('#')) return Decimal::parse(part);
    const int suffix = suffixBase(part.back());
    return Decimal::parse(part.mid(1, part.size() - 1 - bool(suffix)), suffix ? suffix : base, true);
}

QStringList Backend::numbers(const QList<Value> &values, const QString &entry, bool full, QVariantMap *complexRows, int wordBits) const {
    QStringList rows;
    const int mode = preferences["notation"].toInt();
    const int precision = preferences[mode == 0 ? "significant" : "places"].toInt();
    for (const auto &value : values) {
        if (value.isArray()) {
            if (!full && value.items.size() > 12) {
                rows << value.arraySummary();
                continue;
            }
            const auto cells = numbers(value.items, {}, full, nullptr, wordBits);
            QStringList lines;
            for (int i = 0; i < cells.size(); i += value.columns)
                lines << "[" + cells.mid(i, value.columns).join(' ') + "]";
            rows << (value.isMatrix() ? "[" + lines.join("") + "]" : lines.first());
        } else if (value.isList()) {
            const auto items = numbers(value.items, {}, full, nullptr, wordBits);
            rows << (items.isEmpty() ? "{ }" : "{ " + items.join(' ') + " }");
        } else if (value.isComplex()) {
            QString first = value.text, second = value.imaginary, suffix;
            if (state.polar && !full) {
                const auto radius = Decimal::magnitude(first, second);
                const auto angle = Decimal::argument(first, second, turnSize());
                // Keep the rectangular fallback for out-of-range polar results.
                if (radius.value == "0") {
                    rows << "0 ∠ —";
                    if (complexRows) complexRows->insert(QString::number(rows.size() - 1), QStringList{rows.last()});
                    continue;
                }
                if (radius.error == Decimal::Error::None && angle.error == Decimal::Error::None) {
                    first = radius.value;
                    second = angle.value;
                    suffix = degrees() ? "°" : state.angle == Angle::Grads ? " grad" : " rad";
                }
            }
            const bool comma = complexRows && decimalComma();
            auto pair = [&](int notation, int digits) {
                auto component = [&](const QString &part) {
                    return full ? part : Decimal::display(part, notation, digits, false, comma);
                };
                if (!suffix.isEmpty()) return component(first) + " ∠ " + component(second) + suffix;
                return "(" + component(first) + (comma ? ";" : ",") + component(second) + ")";
            };
            rows << pair(mode, precision);
            if (complexRows) {
                // Format from stored coordinates, never from rounded display text.
                // The desktop selects the first variant that fits its actual font.
                QStringList variants{rows.last()};
                for (int digits = precision - 1; digits >= (mode ? 0 : 1); --digits) {
                    const auto shorter = pair(mode, digits);
                    if (shorter.size() < variants.last().size()) variants.append(shorter);
                }
                // Fixed notation can still have two long integer parts.
                if (mode == 1) {
                    for (int digits : {8, 6, 4, 2}) {
                        const auto shorter = pair(0, digits);
                        if (shorter.size() < variants.last().size()) variants.append(shorter);
                    }
                }
                complexRows->insert(QString::number(rows.size() - 1), variants);
            }
        } else if (!value.isScalar()) rows << value.text;
        else if (full && value.isReal()) rows << value.operand();
        else if (!value.fraction.isEmpty()) rows << value.fraction;
        else rows << (value.isReal() ? Decimal::display(value.text, mode, precision, preferences["group"].toBool(), decimalComma())
                            : wordText(value.text, state.base, wordBits ? wordBits : state.wordSize));
        rows.last() += value.suffix();
    }
    if (!entry.isEmpty()) rows << (decimalComma() ? QString(entry).replace('.', ',') : entry);
    return rows;
}

QStringList Backend::rows(bool full) const {
    return numbers(state.stack, state.input, full);
}

QStringList Backend::memory(bool full) const {
    return numbers(state.registers, {}, full);
}

// Sparse companions to the existing JSON display fields, indexed like rows.
QVariantMap Backend::typedValues(bool includeRegisters) const {
    QVariantMap result;
    auto collect = [](auto &self, const Value &value, QVariantMap &map, const QString &name) -> void {
        if (value.isArray()) {
            QVariantList shape, values;
            if (value.isMatrix()) shape.append(value.rowCount());
            shape.append(value.columns);
            QVariantList row;
            for (const auto &cell : value.items) {
                if (cell.isComplex())
                    row.append(QVariantMap{{"type", "complex"}, {"real", cell.text}, {"imaginary", cell.imaginary}});
                else row.append(cell.operand());
                if (value.isMatrix() && row.size() == value.columns) {
                    values.append(QVariant(row));
                    row.clear();
                }
            }
            map.insert(name, QVariantMap{{"type", value.isMatrix() ? "matrix" : "vector"},
                                         {"shape", shape}, {"values", value.isMatrix() ? values : row}});
        } else if (value.isComplex()) {
            map.insert(name, QVariantMap{{"type", "complex"}, {"real", value.text}, {"imaginary", value.imaginary}});
        } else if (value.isList()) {
            QVariantMap items;
            for (int i = 0; i < value.items.size(); ++i)
                self(self, value.items.at(i), items, QString::number(i));
            if (!items.isEmpty()) map.insert(name, QVariantMap{{"type", "list"}, {"items", items}});
        }
    };
    QVariantMap rows, variables, registers;
    for (int i = 0; i < state.stack.size(); ++i)
        collect(collect, state.stack.at(i), rows, QString::number(i));
    for (auto it = state.variables.cbegin(); it != state.variables.cend(); ++it)
        collect(collect, it.value(), variables, it.key());
    if (includeRegisters)
        for (int i = 0; i < state.registers.size(); ++i)
            collect(collect, state.registers.at(i), registers, QString("ABCDEF").at(i));
    if (!rows.isEmpty()) result.insert("rows", rows);
    if (!variables.isEmpty()) result.insert("variables", variables);
    if (!registers.isEmpty()) result.insert("registers", registers);
    return result;
}

QVariantMap Backend::variables(bool full) const {
    QVariantMap result;
    for (auto it = state.variables.cbegin(); it != state.variables.cend(); ++it) {
        const auto &value = it.value();
        result.insert(it.key(), numbers({value}, {}, full).first());
    }
    return result;
}

bool Backend::validName(const QString &name) {
    static const QRegularExpression pattern(R"(\A[A-Za-z][A-Za-z0-9_]*\z)");
    return pattern.match(name).hasMatch() && !(name.size() == 1 && QString("ABCDEF").contains(name));
}

void Backend::startSession(const SessionDefaults &defaults) {
    State initial;
    initial.angle = defaults.angle;
    initial.base = defaults.base;
    initial.wordSize = defaults.wordSize;
    undoLimit = defaults.undoLimit;
    resultLimit = defaults.resultLimit;
    restore(encodeState(initial));
}

// One schema and digest cover the entire file, including every history step.
static constexpr auto recordMagic = "OMARPN";
static constexpr char formatVersion = 1;
static constexpr int headerSize = 8;
static constexpr int digestSize = 32;

static QByteArray wrapRecord(char kind, const QByteArray &payload) {
    QByteArray record(recordMagic);
    record.reserve(headerSize + payload.size() + digestSize);
    record += formatVersion;
    record += kind;
    record += payload;
    const auto digest = QCryptographicHash::hash(record, QCryptographicHash::Sha256);
    record += digest;
    return record;
}

QByteArray Backend::save() const {
    return wrapRecord('S', encodeState(state));
}

// A portable object is a snapshot containing only the original named value.
// Keep exact operands and definitions without evaluating their source text.
QByteArray Backend::saveObject(const QString &name) const {
    const auto it = state.variables.constFind(name);
    if (it == state.variables.cend()) return {};
    State snapshot;
    snapshot.variables.insert(name, it.value());
    return wrapRecord('S', encodeState(snapshot));
}

QString Backend::importObject(const QByteArray &data) {
    Backend source;
    if (!data.startsWith(recordMagic) || !source.restore(data) || source.state.variables.size() != 1)
        return tr("Invalid transfer file");
    const auto it = source.state.variables.cbegin();
    if (source.saveObject(it.key()) != data) return tr("Invalid transfer file");
    if (state.variables.contains(it.key())) return tr("Name already in use");
    execute({}, it.key(), {}, 0, nullptr, &it.value());
    return message;
}

// RPN8 and RPN9 are session wrappers. RPNA adds the second operand to RPN7.
// RPNB prefixes a polar snapshot. Rectangular sessions retain their encoding.
static constexpr quint32 polarHeader = 0x52504e42;
// RPNC stores 3–100 operands in original stack order.
static constexpr quint32 manyArgsHeader = 0x52504e43;
// RPND prefixes snapshots with non-default statistics columns.
static constexpr quint32 columnsHeader = 0x52504e44;
// RPNE stores a non-default model independently of columns and polar mode.
static constexpr quint32 modelHeader = 0x52504e45;
static constexpr quint32 argumentsHeader = 0x52504e41;

QByteArray Backend::encodeState(const State &state) {
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    const quint32 header = state.lastArgs.size() > 2 ? manyArgsHeader
        : state.lastArgs.size() == 2 ? argumentsHeader
        : !state.lastArgs.isEmpty() ? 0x52504e37
        : !state.observations.items.isEmpty() ? 0x52504e36
        : !state.variables.isEmpty() ? 0x52504e35 : 0x52504e34;
    if (state.fitModel != "linfit") out << modelHeader << state.fitModel;
    if (state.xColumn != 1 || state.yColumn != 2)
        out << columnsHeader << quint16(state.xColumn) << quint16(state.yColumn);
    if (state.polar) out << polarHeader;
    out << header << state.stack << state.input << state.registers << state.angle
        << quint8(state.wordSize) << quint8(state.base);
    if (header >= 0x52504e35) out << state.variables;
    // Keep the original scalar list encoding for one-column sessions.
    if (header >= 0x52504e36) {
        if (state.observations.columns > 1) out << QList<Value>{state.observations};
        else out << state.observations.items;
    }
    if (header == manyArgsHeader) out << state.lastArgs;
    else if (header >= 0x52504e37) {
        out << state.lastArgs.last();
        if (header == argumentsHeader) out << state.lastArgs.first();
    }
    return data;
}

const QStringList Backend::inputFlags{"alg", "rpn", "fun", "obj", "α", "alpha", "v"};

bool Backend::validateValue(Value &value, quint32 header, int base) {
    if (value.isArray()) {
        for (auto &cell : value.items) {
            if (cell.isComplex()) {
                if (!validateValue(cell, header, base)) return false;
                continue;
            }
            Value parsed;
            if (!parseCell(cell.operand(), parsed) || !(cell == parsed)) return false;
        }
        return true;
    }
    if (value.isList()) {
        for (auto &item : value.items)
            if (!validateValue(item, header, base)) return false;
        return true;
    }
    if (value.isComplex()) {
        value.text = Decimal::parse(value.text).value;
        value.imaginary = Decimal::parse(value.imaginary).value;
        return !value.text.isEmpty() && !value.imaginary.isEmpty();
    }
    if (value.isFunctional()) return validFunctional(value.text);
    if (value.isInputFlag()) return inputFlags.contains(value.text);
    if (value.isString()) return validString(value.text);
    if (value.isAlgebraic()) return validAlgebraic(value.text);
    if (value.isProgram()) {
        if (validProgram(value.text)) return true;
        // Older saved programs (including ttBest) used newly reserved loop counters.
        auto words = tokenize(value.text);
        if (words.join(' ') != value.text) return false;
        for (int i = 1; i < words.size(); ++i) {
            if (words[i - 1] != "for" || !validName(words[i]) || !listCommands.contains(words[i])) continue;
            const auto counter = words[i];
            auto replacement = counter + "Index";
            while (words.contains(replacement)) replacement += "_";
            for (auto &word : words)
                if (word == counter) word = replacement;
        }
        value.text = words.join(' ');
        return validProgram(value.text);
    }
    value.text = Decimal::parse(value.text).value;
    if (value.text.isEmpty() || !Decimal::validUnit(value.unit)) return false;
    if (!value.fraction.isEmpty()) {
        const auto f = value.exact() ? Decimal::parseFraction(value.fraction)
            : Decimal::approximate(value.text, value.fraction.contains("π"));
        return f.label == value.fraction && f.decimal == value.text;
    }
    const bool integer = !Decimal::integerText(value.text, 10, 64).isEmpty();
    if (header < 0x52504e34) {
        const bool real = base == 10 || !integer || (header == 0x52504e33 && value.isReal());
        if (real != value.isReal()) value = real ? Value::real(value.text) : Value::word(value.text);
    }
    return value.isReal() || integer;
}

void Backend::recordResult(const QString &expression, std::optional<EntryMode> mode) {
    if (!message.isEmpty() || state.stack.isEmpty() || expression.isEmpty()) return;
    savedResults.append({nextResult++, expression, state.stack.last(), mode});
    if (savedResults.size() > resultLimit) {
        savedResults.removeFirst();
    }
}

int Backend::resultIndex(quint64 number) const {
    for (int i = 0; i < savedResults.size(); ++i)
        if (savedResults.at(i).number == number) return i;
    return -1;
}

bool Backend::deleteResult(quint64 number) {
    const int index = resultIndex(number);
    if (index < 0) return false;
    savedResults.removeAt(index);
    if (savedResults.isEmpty()) nextResult = 1;
    emit changed();
    return true;
}

void Backend::clearResults() {
    savedResults.clear();
    nextResult = 1;
    emit changed();
}

QList<Backend::ResultRow> Backend::results(bool full) const {
    QList<ResultRow> rows;
    for (const auto &entry : savedResults)
        rows.append({entry.number, entry.expression, numbers({entry.value}, {}, full).first(), entry.mode});
    return rows;
}

// Snapshots share arrays in memory but encode every occurrence on disk.
bool Backend::State::fitsArrays() const {
    int remaining = snapshotCellLimit - observations.arrayCells();
    for (const auto &value : lastArgs) remaining -= value.arrayCells();
    for (const auto &value : stack) remaining -= value.arrayCells();
    for (const auto &value : registers) remaining -= value.arrayCells();
    for (const auto &value : variables) {
        remaining -= value.arrayCells();
        if (remaining < 0) return false;
    }
    return remaining >= 0;
}

bool Backend::decodeState(const QByteArray &data, State &s) {
    QDataStream in(data);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 header = 0;
    in >> header;
    if (header == modelHeader) {
        in >> s.fitModel >> header;
        if (!fitModels.contains(s.fitModel) || header < 0x52504e34) return false;
    }
    if (header == columnsHeader) {
        quint16 x = 0, y = 0;
        in >> x >> y >> header;
        if (!x || !y || x > arrayLimit || y > arrayLimit || header < 0x52504e34) return false;
        s.xColumn = x;
        s.yColumn = y;
    }
    if (header == polarHeader) {
        s.polar = true;
        in >> header;
        if (header < 0x52504e34) return false;
    }
    if ((header >= 0x52504e31 && header <= 0x52504e37) || header == argumentsHeader || header == manyArgsHeader) {
        if (header >= 0x52504e33) {
            quint8 bits = 0;
            in >> s.stack >> s.input >> s.registers >> s.angle >> bits;
            if (bits < 1 || bits > 64) return false;
            s.wordSize = bits;
        } else {
            QStringList stack, registers;
            in >> stack >> s.input >> registers >> s.angle;
            s.registers.clear();
            for (const auto &v : stack) s.stack << Value::real(v);
            for (const auto &v : registers) s.registers << Value::real(v);
        }
        if (header >= 0x52504e32) {
            quint8 base = 0;
            in >> base;
            if (base != 2 && base != 8 && base != 10 && base != 16) return false;
            s.base = base;
            if (header >= 0x52504e35) in >> s.variables;
            if (header >= 0x52504e36) in >> s.observations.items;
            if (header == manyArgsHeader) {
                quint32 count = 0;
                in >> count;
                if (count < 3 || count > 100) return false;
                s.lastArgs.resize(count);
                for (auto &arg : s.lastArgs) in >> arg;
            } else if (header >= 0x52504e37) {
                s.lastArgs.resize(header == argumentsHeader ? 2 : 1);
                in >> s.lastArgs.last();
                if (header == argumentsHeader) in >> s.lastArgs.first();
            }
        }
    } else if (header <= 100) {
        // The first release stored QList<double> and no format marker.
        in.device()->seek(0);
        QList<double> stack, registers;
        in >> stack >> s.input >> registers >> s.angle;
        s.registers.clear();
        for (double v : stack) s.stack << Value::real(QString::number(v, 'g', QLocale::FloatingPointShortest));
        for (double v : registers) s.registers << Value::real(QString::number(v, 'g', QLocale::FloatingPointShortest));
    } else return false;
    static const QRegularExpression entry("\\A-?[0-9]+(?:\\.[0-9]*)?(?:e-?[0-9]*)?\\z");
    if (header < 0x52504e34 && s.base != 10 && !s.input.isEmpty())
        s.input.replace(QRegularExpression("(^| )(?=[^ ])"), "\\1#");
    const auto parts = s.input.split(' ', Qt::SkipEmptyParts);
    if (in.status() != QDataStream::Ok || !in.atEnd() || s.registers.size() != 6 ||
        s.angle > Angle::Grads ||
        s.stack.size() + parts.size() > 100 || s.input.startsWith(' ') || s.input.contains("  ")) return false;
    for (const auto &part : parts) {
        if (part.startsWith('#')) {
            const int suffix = suffixBase(part.back());
            const auto digits = part.mid(1, part.size() - 1 - bool(suffix));
            // The current keyboard entry may still be waiting for a suffix.
            const bool pending = header >= 0x52504e34 && !suffix && (s.input == part || s.input.endsWith(" " + part));
            const int base = suffix ? suffix : s.base;
            if (digits.size() > Decimal::maxBits + digits.startsWith('-')
                || digits.startsWith('+') || digits != digits.toUpper()
                || (!digits.isEmpty() && Decimal::parse(digits, pending ? 16 : base, true).value.isEmpty())) return false;
        } else if (part.size() > 26 || !entry.match(part).hasMatch()) return false;
    }
    const auto validate = [&](Value &value) { return validateValue(value, header, s.base); };
    for (auto *list : {&s.stack, &s.registers})
        for (auto &value : *list)
            if (!validate(value)) return false;
    for (auto &arg : s.lastArgs)
        if (!validate(arg)) return false;
    auto &dataSet = s.observations;
    if (dataSet.items.size() == 1 && dataSet.items.first().isMatrix()) {
        dataSet = dataSet.items.takeFirst();
        if (dataSet.complexArray() || dataSet.columns < 2 || !validate(dataSet)) return false;
    } else if (!dataSet.items.isEmpty()) {
        dataSet.columns = 1;
        for (auto &value : dataSet.items)
            if (!value.isUnitlessReal() || !validate(value)) return false;
    }
    for (auto it = s.variables.begin(); it != s.variables.end(); ++it)
        if (!validName(it.key()) || variableName(it.key()).isEmpty() || !validate(it.value())) return false;
    return s.fitsArrays();
}

// RPN8 wraps independent state records so snapshots cannot nest more history.
static constexpr quint32 historyHeader = 0x52504e38;
static constexpr quint32 resultsHeader = 0x52504e39;
static constexpr quint32 numberedHeader = 0x52504e3a;
static constexpr quint32 notationHeader = 0x52504e3b;

QByteArray Backend::saveWithHistory() const {
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    const bool tagged = std::any_of(savedResults.cbegin(), savedResults.cend(),
                                    [](const SavedResult &row) { return row.mode.has_value(); });
    const bool numbered = tagged || (hasResults() && nextResult - savedResults.first().number != quint64(savedResults.size()));
    const auto header = tagged ? notationHeader : numbered ? numberedHeader : hasResults() ? resultsHeader : historyHeader;
    out << header << encodeState(state) << quint8(undo.size()) << quint8(redo.size());
    for (const auto *steps : {&undo, &redo})
        for (const auto &step : *steps)
            out << step.group << step.typing << encodeState(step.snapshot);
    if (!savedResults.isEmpty()) {
        out << (numbered ? nextResult : savedResults.first().number) << quint8(savedResults.size());
        for (const auto &entry : savedResults) {
            if (numbered) out << entry.number;
            out << entry.expression << entry.value;
            if (tagged) out << quint8(entry.mode ? quint8(*entry.mode) : 0);
        }
    }
    return wrapRecord('H', data);
}

bool Backend::restore(const QByteArray &recordData) {
    QByteArray data = recordData;
    const bool wrapped = data.startsWith(recordMagic);
    if (wrapped) {
        if (data.size() < headerSize + digestSize || data[6] != formatVersion) return false;
        const auto body = QByteArrayView(data).chopped(digestSize);
        if (QCryptographicHash::hash(body, QCryptographicHash::Sha256) != data.right(digestSize))
            return false;
        data = data.mid(headerSize, body.size() - headerSize);
    }
    State current;
    QList<HistoryStep> past, future;
    quint64 group = 0;
    QDataStream in(data);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 header = 0;
    in >> header;
    QList<SavedResult> loadedResults;
    quint64 first = 1;
    const bool tagged = header == notationHeader;
    const bool numbered = tagged || header == numberedHeader;
    if (numbered) header = resultsHeader;
    const bool history = header == historyHeader || header == resultsHeader;
    if (wrapped && recordData[7] != (history ? 'H' : 'S')) return false;
    if (history) {
        QByteArray record;
        quint8 pastCount = 0, futureCount = 0;
        in >> record >> pastCount >> futureCount;
        if (pastCount + futureCount > 255 || !decodeState(record, current)) return false;
        for (int i = 0; i < pastCount + futureCount; ++i) {
            HistoryStep step{};
            in >> step.group >> step.typing >> record;
            if (!decodeState(record, step.snapshot)) return false;
            group = qMax(group, step.group);
            (i < pastCount ? past : future).append(std::move(step));
        }
        if (header == resultsHeader) {
            quint8 count = 0;
            in >> first >> count;
            if (!first || !count || (!numbered && first + count < first)) return false;
            for (int i = 0; i < count; ++i) {
                SavedResult entry{};
                if (numbered) in >> entry.number;
                else entry.number = first + i;
                if (numbered && (entry.number >= first || entry.number <= (i ? loadedResults.last().number : 0))) return false;
                in >> entry.expression >> entry.value;
                if (tagged) {
                    quint8 code = 0;
                    in >> code;
                    if (code > quint8(EntryMode::Functional)) return false;
                    if (code) entry.mode = EntryMode(code);
                }
                if (entry.expression.isEmpty() || !validateValue(entry.value, header, current.base)) return false;
                loadedResults.append(std::move(entry));
            }
            if (!numbered) first += count;
        }
        if (in.status() != QDataStream::Ok || !in.atEnd()) return false;
    } else if (!decodeState(data, current)) return false;

    resetModes();
    state = std::move(current);
    resetProgramDisplay();
    message.clear();
    // Keep the most recent timeline steps, dropping the oldest undo entries first.
    const auto excess = qMax<qsizetype>(0, past.size() + future.size() - undoLimit);
    past.remove(0, qMin(excess, past.size()));
    if (future.size() > undoLimit) future.remove(0, future.size() - undoLimit);
    if (loadedResults.size() > resultLimit) {
        loadedResults.remove(0, loadedResults.size() - resultLimit);
    }
    undo = std::move(past);
    redo = std::move(future);
    savedResults = std::move(loadedResults);
    nextResult = first;
    nextGroup = group;
    ++revision;
    emit changed();
    return true;
}

bool Backend::changeLevel(StackAction action, int level) {
    execute({}, {}, action, level);
    return message.isEmpty();
}

QString Backend::applyLevel(StackAction action, int level) {
    auto &stack = state.stack;
    if (editing() || level < 1 || level > stack.size()) return tr("Invalid stack level");
    const auto index = stack.size() - level;
    if (action == StackAction::Pick) {
        if (stack.size() >= 100) return tr("Stack full");
        stack.append(stack.at(index));
    } else if (action == StackAction::Roll) stack.move(index, stack.size() - 1);
    else stack.removeAt(index);
    return {};
}

bool Backend::definitionName(const QString &name) {
    return validName(name) && !variableName(name).isEmpty();
}

QString Backend::editDefinition(const DefinitionEdit &edit) {
    execute({}, {}, {}, 0, &edit);
    return message;
}

QString Backend::applyDefinition(const DefinitionEdit &edit) {
    using Edit = DefinitionEdit;
    auto &vars = state.variables;
    if (edit.action == Edit::ClearVariables) {
        vars.clear();
        return {};
    }
    const auto &name = edit.name;
    const auto &target = edit.target;
    if (edit.action != Edit::Create && (edit.expected.isEmpty() || program(name) != edit.expected))
        return tr("Definition changed");
    if (edit.action == Edit::Remove) {
        vars.remove(name);
        return {};
    }
    if (!definitionName(target)) return tr("Invalid variable name");
    if (edit.action == Edit::Replace ? target != name : vars.contains(target))
        return tr("Name already in use");
    if (edit.action == Edit::Duplicate || edit.action == Edit::Rename) {
        auto value = vars.value(name);
        if (value.isEquation()) {
            const auto declared = value.text.section('(', 0, 0).mid(1).trimmed();
            if (declared == name) {
                value.text.replace(value.text.indexOf(name), name.size(), target);
                if (!validAlgebraic(value.text)) return tr("Invalid expression");
            }
        }
        vars.insert(target, value);
        if (edit.action == Edit::Rename) vars.remove(name);
        return {};
    }
    const auto checked = checkDefinition(edit);
    if (!checked.error.isEmpty()) return checked.error;
    vars.insert(target, checked.canonical.startsWith('\'') ? Value::algebraic(checked.canonical)
                                                          : Value::program(checked.canonical));
    return {};
}

Backend::Diagnostic Backend::checkDefinition(const DefinitionEdit &edit) {
    Diagnostic result;
    auto text = edit.source.trimmed();
    const auto start = edit.source.indexOf(text);
    if (text.startsWith('\'')) {
        text.replace('\n', ' ');
        SourceRange at{};
        if (!validAlgebraic(text, &at) || !text.contains('=')) {
            result.error = tr("Invalid expression");
            if (!text.endsWith('\'')) at = {text.size(), text.size()};
            result.range = {start + at.start, start + at.end};
        } else {
            const auto declared = text.section('(', 0, 0).mid(1).trimmed();
            const auto previous = edit.action == DefinitionEdit::Replace && edit.expected.startsWith('\'')
                ? edit.expected.section('(', 0, 0).mid(1).trimmed() : edit.target;
            if (declared != previous) {
                result.error = tr("Function name must be %1").arg(previous);
                result.range = {start + text.indexOf(declared), start + text.indexOf(declared) + declared.size()};
            }
        }
        result.canonical = text;
    } else {
        QList<SourceRange> ranges;
        const auto words = tokenize(edit.source, true, &ranges);
        result.canonical = programSource(words);
        int at = 0;
        if (!validProgram(result.canonical, &at)) {
            result.error = tr("Invalid program");
            if (result.canonical.startsWith("<< ") && !result.canonical.endsWith(" >>")) {
                int depth = 0;
                at = words.size();
                for (int i = 0; i < words.size(); ++i) {
                    if (words[i] == "<<" || words[i] == "«") ++depth;
                    if (words[i] == ">>" || words[i] == "»") {
                        --depth;
                        if (!depth) { at = i + 1; break; }
                    }
                }
            }
            result.range = ranges.value(at, {edit.source.size(), edit.source.size()});
        }
    }
    return result;
}

bool Backend::State::sameCalculation(const State &other) const {
    return stack == other.stack && lastArgs == other.lastArgs && variables == other.variables &&
           registers == other.registers && fitModel == other.fitModel && xColumn == other.xColumn &&
           yColumn == other.yColumn && observations == other.observations && angle == other.angle &&
           polar == other.polar && base == other.base && wordSize == other.wordSize;
}

QString Backend::execute(const QString &key, const QString &payload,
                         std::optional<StackAction> indexed, int level, const DefinitionEdit *edit, const Value *imported,
                         const Value *accepted, bool expressionResult) {
    QString copied;
    message.clear();
    const bool grouped = key == "undoEntry" || key == "redoEntry";
    if (grouped || key == "undo" || key == "redo") {
        const bool backwards = key == "undo" || key == "undoEntry";
        auto &from = backwards ? undo : redo;
        auto &to = backwards ? redo : undo;
        if (!from.isEmpty()) {
            ++revision;
            const auto group = from.last().group;
            do {
                auto step = from.takeLast();
                std::swap(state, step.snapshot);
                to.append(std::move(step));
            } while (grouped && !from.isEmpty() && from.last().group == group);
        }
    } else if (key == "copy") {
        if (editing()) copied = state.input.trimmed().section(' ', -1);
        else if (!state.stack.isEmpty()) {
            copied = numbers({state.stack.last()}, {}, true).first();
        }
    } else {
        // Commit an entry and its operation together, including on undo.
        State before = state;
        const auto displayBefore = lcd;
        int remaining = instructionLimit;
        if (accepted) {
            if (expressionResult && !state.stack.isEmpty()) state.lastArgs = {state.stack.last()};
            state.stack.append(*accepted);
        }
        else if (imported) state.variables.insert(payload, *imported);
        else if (edit) message = applyDefinition(*edit);
        else message = indexed ? applyLevel(*indexed, level) : apply(key, payload, 0, remaining);
        if (message.isEmpty() && !state.fitsArrays()) message = tr("Array storage limit exceeded");
        if (!message.isEmpty()) {
            state = before;
            lcd = displayBefore;
        } else if (state.input != before.input || !state.sameCalculation(before)) {
            ++revision;
            // Keep individual keystrokes for Ctrl+Z. Swipes follow number boundaries.
            const bool typing = editing() && state.input != before.input && key != "space";
            const bool continues = (typing || key == "enter" || key == "space")
                && !before.input.isEmpty() && !undo.isEmpty() && undo.last().typing;
            const auto group = continues ? undo.last().group : ++nextGroup;
            undo.append({before, group, typing});
            if (undo.size() > undoLimit) undo.removeFirst();
            redo.clear();
        }
    }
    emit changed();
    return copied;
}

QString Backend::mathMessage(Decimal::Error error) {
    using Decimal::Error;
    switch (error) {
    case Error::SingularFit: return Backend::tr("Singular fit");
    case Error::InvalidUnit: return Backend::tr("Invalid unit");
    case Error::IncompatibleUnits: return Backend::tr("Incompatible units");
    case Error::IntegerRequired: return Backend::tr("Integers required");
    case Error::InvalidBit: return Backend::tr("Invalid bit position");
    case Error::InvalidCount: return Backend::tr("Invalid bit count");
    case Error::InvalidNumber: return Backend::tr("Invalid number");
    case Error::DivisionByZero: return Backend::tr("Division by zero");
    case Error::LogArgument: return Backend::tr("Log requires a positive value");
    case Error::LogBase: return Backend::tr("Log base must be > 0 and ≠ 1");
    case Error::NegativeSquareRoot: return Backend::tr("Square root of negative number");
    case Error::ZeroDegree: return Backend::tr("Root degree cannot be zero");
    case Error::InvalidRoot: return Backend::tr("No real root");
    case Error::Factorial: return Backend::tr("Factorial needs an integer ≥ 0");
    case Error::Tangent: return Backend::tr("Tangent undefined at this angle");
    case Error::InverseTrig: return Backend::tr("ASIN and ACOS require |x| ≤ 1");
    case Error::Acosh: return Backend::tr("ACOSH requires x ≥ 1");
    case Error::Atanh: return Backend::tr("ATANH requires |x| < 1");
    case Error::Overflow: return Backend::tr("Numeric overflow");
    case Error::Underflow: return Backend::tr("Numeric underflow");
    case Error::None: return {};
    default: return Backend::tr("Undefined result");
    }
}

QVariantMap Backend::inspectLevel(int level) const {
    if (level < 1 || level > state.stack.size()) return {};
    return inspectValue(state.stack.at(state.stack.size() - level));
}

QVariantMap Backend::inspectVariable(const QString &name) const {
    const auto it = state.variables.constFind(name);
    return it == state.variables.cend() ? QVariantMap{} : inspectValue(it.value());
}

QVariantMap Backend::inspectResult(quint64 number) const {
    const int index = resultIndex(number);
    return index < 0 ? QVariantMap{} : inspectValue(savedResults.at(index).value);
}

QVariantMap Backend::inspectValue(const Value &value) const {
    // Inspection includes bits hidden by STWS, even in nested lists.
    QVariantMap fields{{"literal", numbers({value}, {}, true, nullptr, Decimal::maxBits).first()}};
    if (value.isArray()) {
        fields.insert("dimensions", value.dimensions());
        fields.insert("rows", value.rowCount());
        fields.insert("columns", value.columns);
        const auto displayed = numbers(value.items, {}, false);
        const auto stored = numbers(value.items, {}, true);
        QVariantList cells;
        cells.reserve(value.items.size());
        for (int i = 0; i < value.items.size(); ++i) {
            const auto &item = value.items.at(i);
            const int row = i / value.columns + 1, column = i % value.columns + 1;
            cells.append(QVariantMap{
                {"row", row}, {"column", column},
                {"coordinate", value.isMatrix() ? QString("[%1,%2]").arg(row).arg(column)
                                                : QString("[%1]").arg(column)},
                {"display", displayed.at(i)}, {"literal", stored.at(i)},
                {"decimal", item.isComplex() ? stored.at(i) : item.text}, {"fraction", item.fraction}});
        }
        fields.insert("cells", cells);
        QStringList table;
        for (int i = 0; i < stored.size(); i += value.columns)
            table.append(stored.mid(i, value.columns).join('\t'));
        fields.insert("table", table.join('\n'));
        fields.insert(value.isMatrix() ? "matrix" : "vector", fields["literal"]);
    } else if (value.isComplex()) {
        const auto radius = Decimal::magnitude(value.text, value.imaginary);
        const auto angle = Decimal::argument(value.text, value.imaginary, turnSize());
        fields.insert("real", value.text);
        fields.insert("imaginary", value.imaginary);
        fields.insert("magnitude", radius.value);
        fields.insert("magnitudeError", mathMessage(radius.error));
        fields.insert("argument", angle.value);
        fields.insert("argumentError", mathMessage(angle.error));
    } else if (value.isReal()) {
        if (!value.fraction.isEmpty()) fields.insert("fraction", value.fraction);
        fields.insert("decimal", value.text);
        if (!value.unit.isEmpty()) fields.insert("unit", value.unit);
    } else if (value.isWord()) {
        for (int base : {2, 8, 10, 16})
            fields.insert(QString::number(base), wordText(value.text, base, Decimal::maxBits));
    } else if (value.isList()) {
        const auto items = numbers(value.items, {}, true, nullptr, Decimal::maxBits);
        fields.insert("count", items.size());
        fields.insert("list", items.isEmpty() ? QString("{ }") : items.join('\n'));
    } else {
        const auto key = value.isString() ? "string" : value.isProgram() ? "program"
                       : value.isAlgebraic() || value.isFunctional() ? "expression" : "value";
        fields.insert(key, value.text);
        if (value.isFunctional() || value.isAlgebraic())
            fields.insert("notation", value.isFunctional() ? "FUN" : "ALG");
    }
    return fields;
}

static QString stringContents(const QString &literal) {
    static const QRegularExpression escape(R"(\\([\x22\\]))");
    return literal.sliced(1, literal.size() - 2).replace(escape, "\\1");
}

static QString escapeString(QString text) {
    return text.replace("\\", "\\\\").replace("\"", "\\\"");
}

QString Backend::waitCommand(bool poll, int &remaining) {
    auto &s = state.stack;
    int timeout = 0;
    if (poll) {
        if (s.size() >= 100) return tr("Stack full");
    } else {
        if (s.isEmpty()) return tr("Need X value");
        const auto &x = s.last();
        if (!x.isUnitlessReal()) return tr("Invalid number");
        if (x.text == "0" || x.text == "-1") timeout = -1;
        else {
            if (x.text.startsWith('-')) return tr("Invalid number");
            const double ms = std::ceil(x.text.toDouble() * 1000);
            if (ms > std::numeric_limits<int>::max()) return tr("Numeric overflow");
            timeout = qMax(1, int(ms));
        }
        if (!waitHandler) return tr("Program prompts require an interactive terminal");
        s.removeLast();
    }
    const int code = waitHandler ? waitHandler(timeout) : 0;
    if (!code && timeout < 0) return tr("Program prompts require an interactive terminal");
    if (code < 0) {
        remaining = -1;
        return tr("Program cancelled");
    }
    if (poll) {
        if (code && s.size() == 99) return tr("Stack full");
        if (code) s.append(Value::real(QString::number(code / 10)));
        s.append(Value::real(code ? "1" : "0"));
    } else if (timeout < 0) {
        // A successful blocking key wait starts a new interactive turn.
        // Polls and timers cannot extend the unattended instruction budget.
        remaining = instructionLimit;
        s.append(Value::real(QString::number(code / 10) + "." + QString::number(code % 10)));
    }
    return {};
}

// The HP 48 accepts the parameters in any order. Keep the flags local to
// the list so an ordinary variable called v still works in a program.
bool Backend::inputOptions(const Value &list, QString &answer, InputOptions &options) {
    bool hasText = false, hasCursor = false;
    if (list.items.isEmpty()) return false;
    for (const auto &item : list.items) {
        if (item.isString()) {
            if (hasText) return false;
            hasText = true;
            answer = stringContents(item.text);
        } else if (item.isInputFlag()) {
            if (item.text == "v") options.verify = true;
            else if (item.text == "obj") options.object = true;
            else if (item.text == "α" || item.text == "alpha") options.alpha = true;
            else {
                if (!options.notation.isEmpty() && options.notation != item.text) return false;
                options.notation = item.text;
            }
        } else {
            if (hasCursor) return false;
            hasCursor = true;
            auto integer = [](const Value &v, int &n) {
                bool ok;
                n = v.text.toInt(&ok);
                return v.isUnitlessReal() && ok && n >= -65536 && n <= 65536;
            };
            int row = 1, column;
            if (item.isList()) {
                if (item.items.size() != 2 || !integer(item.items[0], row) || !row ||
                    !integer(item.items[1], column) || column < 0) return false;
                options.overwrite = row < 0;
            } else {
                if (!integer(item, column)) return false;
                options.overwrite = column < 0;
                column = std::abs(column);
            }
            // Project the single-line response onto 22-character LCD rows.
            if (item.isList() || column)
                options.cursor = (std::abs(row) - 1) * 22 + (column ? column - 1 : 22);
        }
    }
    options.cursor = qMin(options.cursor, int(answer.toUcs4().size()));
    return true;
}

// Check object syntax without running the reply, even on a scratch stack.
bool Backend::validInput(const QString &reply, const QString &notation) const {
    if (notation == "fun") return validInputExpression(reply, Syntax::Functional);
    // HP ALG also permits program entry. Keep accepting the original RPL objects.
    if (notation == "alg" && validInputExpression(reply, Syntax::Algebraic)) return true;
    const auto words = tokenize(programSource(tokenize(reply)));
    if (!validProgram("<< " + words.join(' ') + " >>")) return false;
    for (const auto &word : words) {
        if (word == "<<" || word == ">>" || word == "->" || validName(word) ||
            operations.contains(word) || statisticsKeys.contains(word)) continue;
        Value item;
        if (!parseLiteral(word, item).isEmpty()) return false;
    }
    return true;
}

// Object construction must never execute the reply or touch the caller's stack.
bool Backend::inputObject(const QString &reply, const QString &notation, Value &result) const {
    auto source = reply.trimmed();
    if (notation == "alg" || notation == "fun") {
        const bool fun = notation == "fun";
        const QString prefix = fun ? "fun'" : "'";
        if (!source.startsWith(prefix)) source = prefix + source + "'";
        if (fun ? !validFunctional(source) : (!validAlgebraic(source) || source.contains('='))) return false;
        result = fun ? Value::functional(source) : Value::algebraic(source);
    } else {
        if (!validInput(source, "rpn")) return false;
        source = programSource(tokenize(source));
        if (!validProgram(source)) source = "<< " + source + " >>";
        result = Value::program(source);
    }
    return true;
}

QString Backend::promptCommand(bool input, int &remaining) {
    auto &s = state.stack;
    if (s.isEmpty()) return input ? tr("Need X and Y values") : tr("Need X value");
    if (input && s.size() < 2) return tr("Need Y value");
    const auto &prompt = s.at(s.size() - (input ? 2 : 1));
    if (!prompt.isString()) return tr("Invalid string");
    auto text = stringContents(prompt.text);
    InputOptions options;
    QString answer;
    if (!input) {
        const auto chars = text.toStdU32String();
        if (chars.size() > 75) text = QString::fromUcs4(chars.data(), 75);
    } else if (s.last().isList()) {
        if (!inputOptions(s.last(), answer, options)) return tr("Invalid list");
    } else if (s.last().isString()) answer = stringContents(s.last().text);
    else return tr("Invalid string");
    if (!promptHandler) return tr("Program prompts require an interactive terminal");
    Value result;
    for (;;) {
        if (!promptHandler(text, input ? &answer : nullptr, options)) {
            remaining = -1; // An explicit cancellation must also escape IFERR loops.
            return tr("Program cancelled");
        }
        if (!input) break;
        const auto literal = '"' + escapeString(answer) + '"';
        if (!validString(literal)) return tr("Invalid string");
        if (options.object) {
            if (inputObject(answer, options.notation, result)) break;
            if (!options.verify) return tr("Invalid syntax");
        } else if (!options.verify || validInput(answer, options.notation)) {
            result = Value::string(literal);
            break;
        }
        options.retry = true;
        options.cursor = -1;
    }
    s.removeLast();
    if (input) {
        s.last() = result;
        resetProgramDisplay();
    }
    return {};
}

QStringList Backend::ProgramDisplay::visibleLines() const {
    if (!active || !(mask & 3)) return {};
    auto visible = lines;
    for (int i = 0; i < visible.size(); ++i)
        if (!(mask & (i < 2 ? 1 : 2))) visible[i].clear();
    return visible;
}

QString Backend::displayCommand(const QString &key, int depth) {
    auto &s = state.stack;
    if (key == "cllcd") {
        lcd.lines.fill(QString());
    } else {
        if (s.isEmpty()) return key == "disp" ? tr("Need X and Y values") : tr("Need X value");
        if (key == "disp" && s.size() < 2) return tr("Need Y value");
        const auto &x = s.last();
        if (!x.isUnitlessReal() || Decimal::integerText(x.text, 10, 64).isEmpty())
            return tr("Invalid number");
        const int n = Decimal::compare("<", x.text, "0") ? -1
            : Decimal::compare(">", x.text, "7") ? 8 : x.text.toInt();
        s.removeLast();
        if (key == "freeze") {
            lcd.mask = n < 0 || n > 7 ? 7 : n;
            return {};
        }
        const auto object = s.takeLast();
        const auto text = object.isString() ? stringContents(object.text) : numbers({object}, {}, false).first();
        // HP's medium font fits 22 characters. Never split a surrogate pair.
        const auto chars = text.toStdU32String();
        lcd.lines[qBound(1, n, 7) - 1] = chars.size() > 22
            ? QString::fromUcs4(chars.data(), 21) + "…" : text;
    }
    lcd.active = true;
    if (!depth) lcd.mask = 3;
    return {};
}

bool Backend::validCell(const QString &token) {
    Value cell;
    return parseCell(token, cell);
}

Backend::Value Backend::Value::statisticsMatrix() const {
    if (columns != 1) return *this;
    // Scalar sessions can contain symbolic π or approximate labels.
    auto copy = *this;
    for (auto &cell : copy.items)
        if (!cell.prepareCell()) cell.fraction.clear();
    return copy;
}

bool Backend::readArray(QList<QStringList> &rows, bool &vector, bool statistics) const {
    if (!statistics && (editing() || state.stack.isEmpty() || !state.stack.constLast().isArray())) return false;
    if (statistics && state.observations.items.size() > arrayLimit) return false;
    rows.clear();
    const auto x = statistics ? state.observations.statisticsMatrix() : state.stack.constLast();
    vector = x.isVector();
    for (const auto &cell : x.items) {
        if (rows.isEmpty() || rows.constLast().size() == x.columns) rows.append(QStringList{});
        rows.last().append(cell.isComplex() ? numbers({cell}, {}, true).first() : cell.operand());
    }
    return true;
}

bool Backend::parseCell(const QString &token, Value &cell) {
    if (token.startsWith('(')) {
        const auto pair = Decimal::parseComplex(token);
        if (pair.error != Decimal::Error::None) return false;
        cell = Value::complex(pair.real, pair.imaginary);
        return true;
    }
    cell = Value::real({});
    if (token.contains('/') && !token.contains("π")) {
        const auto f = Decimal::parseFraction(token);
        if (f.error != Decimal::Error::None) return false;
        cell.text = f.decimal;
        // Keep /1 for reduced integers so copy preserves exactness,
        // including numerators longer than the decimal input limit.
        cell.fraction = f.label.contains('/') ? f.label : f.label + "/1";
    } else {
        cell.text = Decimal::parse(token).value;
        if (cell.text.isEmpty()) return false;
    }
    return true;
}

// Brackets describe shape only. Never evaluate a cell as a program or name.
bool Backend::parseArray(const QString &text, Value &value) {
    if (!text.endsWith(']')) return false;
    auto body = text.sliced(1, text.size() - 2).trimmed();
    const bool matrix = body.startsWith('[');
    if (matrix) {
        if (!body.endsWith(']')) return false;
        body = body.sliced(1, body.size() - 2);
    }
    static const QRegularExpression boundary(R"(\]\s*\[)");
    static const QRegularExpression spaces(R"(\s+)");
    const auto rows = matrix ? body.split(boundary) : QStringList{body};
    value = Value::array(matrix);
    for (const auto &row : rows) {
        const auto cells = row.split(spaces, Qt::SkipEmptyParts);
        if (cells.isEmpty() || (value.columns && cells.size() != value.columns) ||
            cells.size() > arrayLimit - value.items.size()) return false;
        value.columns = cells.size();
        for (const auto &token : cells) {
            Value cell;
            if (!parseCell(token, cell)) return false;
            value.items.append(cell);
        }
    }
    value.promoteCells();
    return true;
}

bool Backend::validLiteral(const QString &text, int wordBase) const {
    // An editor can preview a base change earlier on the same line.
    if (wordBase && text.startsWith('#'))
        return parseEntry(text, wordBase).error == Decimal::Error::None;
    Value value;
    return parseLiteral(text, value).isEmpty();
}

// Parse objects without executing their contents or borrowing stack capacity.
QString Backend::parseLiteral(const QString &source, Value &value, int depth) const {
    auto text = source;
    if (text.startsWith('[')) return parseArray(text, value) ? QString() : tr("Invalid array");
    if (text.startsWith("<< ") || text.startsWith("« ")) {
        const auto program = programSource(tokenize(text));
        if (!validProgram(program)) return tr("Invalid program");
        value = Value::program(program);
        return {};
    }
    if (text.startsWith('{')) {
        if (depth >= listDepth || !text.endsWith('}')) return tr("Invalid list");
        const auto words = tokenize(text.sliced(1, text.size() - 2));
        if (words.size() > listLimit) return tr("Invalid list");
        value = Value::list();
        for (int i = 0; i < words.size(); ++i) {
            Value item;
            if (words[i] == "<<" || words[i] == "«") {
                const int start = i;
                int nesting = 1;
                while (++i < words.size()) {
                    if (words[i] == "<<" || words[i] == "«") ++nesting;
                    if ((words[i] == ">>" || words[i] == "»") && --nesting == 0) break;
                }
                const auto program = programSource(words.mid(start, i - start + 1));
                if (nesting || !validProgram(program)) return tr("Invalid program");
                item = Value::program(program);
            } else {
                const auto error = parseLiteral(words[i], item, depth + 1);
                if (!error.isEmpty()) return error;
            }
            value.items.append(item);
        }
        int budget = listLimit;
        if (!fitsList(value, listDepth, budget)) return tr("Invalid list");
        return {};
    }
    if (text == "}") return tr("Invalid list");
    if (depth && inputFlags.contains(text)) {
        value = Value::inputFlag(text);
        return {};
    }
    if (text.startsWith('"')) {
        if (!validString(text)) return tr("Invalid string");
        value = Value::string(text);
        return {};
    }
    if (text.startsWith("fun'")) {
        if (!validFunctional(text)) return tr("Invalid expression");
        value = Value::functional(text);
        return {};
    }
    if (text.startsWith("'")) {
        if (!validAlgebraic(text)) return tr("Invalid expression");
        value = Value::algebraic(text);
        return {};
    }
    if (text.startsWith('(')) {
        const auto pair = Decimal::parseComplex(text);
        if (pair.error != Decimal::Error::None) return mathMessage(pair.error);
        value = Value::complex(pair.real, pair.imaginary);
        return {};
    }
    if (text.startsWith("DEC ")) text.remove(0, 4);
    QString unit;
    const auto separator = text.indexOf('_');
    if (separator >= 0) {
        unit = canonicalUnit(text.mid(separator + 1));
        text.truncate(separator);
        if (text.startsWith('#') || unit.isEmpty() || !Decimal::validUnit(unit))
            return tr("Invalid unit");
    }
    if (text.contains('/') || text.contains("π")) {
        const auto f = Decimal::parseFraction(text);
        if (f.error != Decimal::Error::None) return mathMessage(f.error);
        value = Value::real(f.decimal);
        value.fraction = f.label;
    } else {
        const auto parsed = parseEntry(text, state.base);
        if (parsed.error != Decimal::Error::None) return mathMessage(parsed.error);
        value = text.startsWith('#') ? Value::word(parsed.value) : Value::real(parsed.value);
    }
    value.unit = unit;
    return {};
}

// Limit the whole tree, including repeated sublists from ENTER and +.
bool Backend::fitsList(const Value &v, int depth, int &budget) {
    if (!depth || v.items.size() > budget) return false;
    budget -= v.items.size();
    for (const auto &item : v.items) {
        if (item.isArray() && (budget -= item.items.size()) < 0) return false;
        if (item.isList() && !fitsList(item, depth - 1, budget)) return false;
    }
    return true;
}

QString Backend::listCommand(const QString &key, Scopes *scopes) {
    auto &s = state.stack;
    if (s.isEmpty()) return tr("Need X value");
    if (key == "→list" || key == "->list") {
        const auto count = s.takeLast();
        bool ok;
        const int n = count.text.toInt(&ok);
        if (!ok || !count.isUnitlessReal() || n < 0) return tr("Invalid count");
        if (n > s.size()) return tr("Not enough arguments");
        auto list = Value::list();
        list.items = s.mid(s.size() - n);
        int budget = listLimit;
        if (!fitsList(list, listDepth, budget)) return tr("Invalid list");
        s.resize(s.size() - n);
        s.append(list);
        state.lastArgs = {count};
        return {};
    }
    if (key == "list→" || key == "list->") {
        const auto list = s.takeLast();
        if (!list.isList()) return tr("Invalid list");
        if (s.size() + list.items.size() >= 100) return tr("Stack full");
        s.append(list.items);
        s.append(Value::real(QString::number(list.items.size())));
        state.lastArgs = {list};
        return {};
    }
    if (key == "size") {
        const auto x = s.takeLast();
        if (!x.unit.isEmpty() || x.isAlgebraic() || x.isFunctional()) return tr("Invalid list");
        if (x.isArray()) {
            auto shape = Value::list();
            if (x.isMatrix()) shape.items.append(Value::real(QString::number(x.rowCount())));
            shape.items.append(Value::real(QString::number(x.columns)));
            s.append(shape);
        } else {
            const auto n = x.isList() ? x.items.size() : x.isString() ? stringContents(x.text).toUcs4().size() : 1;
            s.append(Value::real(QString::number(n)));
        }
        state.lastArgs = {x};
        return {};
    }
    const bool put = key == "put" || key == "puti";
    const bool increment = key == "geti" || key == "puti";
    if (increment && !put && s.size() == 100) return tr("Stack full");
    if (s.size() < (put ? 3 : 2)) return tr("Not enough arguments");
    if (key == "pos") {
        const auto x = s.takeLast();
        const auto y = s.takeLast();
        qsizetype index;
        if (y.isList()) index = y.items.indexOf(x);
        else if (y.isString() && x.isString()) {
            const auto text = stringContents(y.text);
            index = text.indexOf(stringContents(x.text));
            if (index >= 0) index = text.left(index).toUcs4().size();
        } else return tr("Invalid list");
        s.append(Value::real(QString::number(index + 1)));
        state.lastArgs = {y, x};
        return {};
    }

    auto replacement = put ? s.takeLast() : Value{};
    const auto position = s.takeLast();
    auto target = s.takeLast();
    Value *object;
    const auto error = resolveTarget(target, scopes, object);
    if (!error.isEmpty()) return error;
    const int index = object->positionOf(position);
    if (!object->isList() && !object->isArray()) return tr("Invalid list");
    if (!index || index > object->items.size())
        return object->isArray() ? tr("Invalid array index") : tr("Invalid list index");
    if (put) {
        if (object->isArray() && !replacement.prepareCell()) return tr("Invalid number");
        auto updated = *object;
        if (object->complexArray() && !replacement.isComplex())
            replacement = Value::complex(replacement.text, "0");
        updated.items[index - 1] = replacement;
        if (updated.isArray()) updated.promoteCells();
        int budget = listLimit;
        if (updated.isList() && !fitsList(updated, listDepth, budget)) return tr("Invalid list");
        *object = updated;
    }
    if (increment) {
        const int next = index % object->items.size();
        s.append(target);
        if (position.isList()) {
            auto coord = Value::list();
            if (object->isMatrix()) coord.items.append(Value::real(QString::number(next / object->columns + 1)));
            coord.items.append(Value::real(QString::number(object->isMatrix() ? next % object->columns + 1 : next + 1)));
            s.append(coord);
        } else s.append(Value::real(QString::number(next + 1)));
    } else if (put && object == &target) s.append(target);
    if (!put) object->appendElement(s, index - 1);
    return {};
}

// One-based row-major positions. Zero signals an invalid coordinate.
int Backend::Value::positionOf(const Value &position) const {
    if (!position.isList()) return position.positiveIndex();
    if (!isMatrix()) return position.items.size() == 1 ? position.items.first().positiveIndex() : 0;
    if (position.items.size() != 2) return 0;
    const int row = position.items[0].positiveIndex();
    const int column = position.items[1].positiveIndex();
    if (!row || row > rowCount() || !column || column > columns) return 0;
    return (row - 1) * columns + column;
}

void Backend::Value::appendElement(QList<Value> &out, int index) const {
    auto item = items.at(index);
    // Array literals retain /1 for copying. Scalar exact integers omit it.
    if (isArray() && item.fraction.endsWith("/1")) item.fraction.chop(2);
    out.append(item);
}

int Backend::Value::positiveIndex() const {
    const int n = operand().toInt();
    return isUnitlessReal() && n > 0 ? n : 0;
}

// Every stored cell must round-trip through the numeric array literal grammar.
void Backend::Value::promoteCells() {
    if (!std::any_of(items.cbegin(), items.cend(), [](const Value &v) { return v.isComplex(); })) return;
    for (auto &cell : items)
        if (!cell.isComplex()) cell = complex(cell.text, "0");
}

bool Backend::Value::prepareCell() {
    if (isComplex()) return true;
    if (!isUnitlessReal() || fraction.contains("π") || fraction.startsWith("≈")) return false;
    if (exact() && !fraction.contains('/')) fraction += "/1";
    return true;
}

QString Backend::resolveTarget(Value &target, Scopes *scopes, Value *&object) {
    object = &target;
    if (target.isAlgebraic()) {
        const auto name = variableName(target.text);
        if (!validName(name)) return tr("Invalid variable name");
        object = nullptr;
        if (scopes) {
            for (auto it = scopes->rbegin(); it != scopes->rend(); ++it) {
                auto local = it->find(name);
                if (local != it->end()) {
                    object = &local.value();
                    break;
                }
            }
        }
        if (!object) {
            auto variable = state.variables.find(name);
            if (variable == state.variables.end()) return tr("Unknown variable");
            object = &variable.value();
        }
    }
    return {};
}

QString Backend::constructArray(const QString &key, Scopes *scopes, int &remaining) {
    auto &s = state.stack;
    const bool binary = key == "con" || key == "rdm";
    if (s.isEmpty()) return binary ? tr("Need X and Y values") : tr("Need X value");
    if (binary && s.size() < 2) return tr("Need Y value");
    const auto x = s.takeLast();
    auto target = binary ? s.takeLast() : x;
    Value *source;
    const auto error = resolveTarget(target, scopes, source);
    if (!error.isEmpty()) return error;
    const bool named = source != &target;
    if (named && (!source->isArray() || key == "ranm")) return tr("Invalid array");

    const auto &shape = key == "rdm" ? x : *source;
    bool matrix = true;
    int rows = 1, columns = 0;
    if (key == "trn") {
        if (!source->isMatrix()) return tr("Invalid array");
        rows = source->columns;
        columns = source->rowCount();
    } else if (key == "idn") {
        if (source->isUnitlessReal()) rows = columns = Decimal::roundedSize(source->text, arrayLimit);
        else if (source->isMatrix() && source->rowCount() == source->columns) rows = columns = source->columns;
    } else if (key != "rdm" && shape.isArray()) {
        matrix = shape.isMatrix();
        rows = shape.rowCount();
        columns = shape.columns;
    } else if (shape.isList() && (shape.items.size() == 1 || shape.items.size() == 2)) {
        matrix = shape.items.size() == 2;
        if (matrix) rows = shape.items.first().positiveIndex();
        columns = shape.items.last().positiveIndex();
    }
    if (!rows || !columns || rows > arrayLimit / columns) return tr("Invalid array dimensions");
    const int count = rows * columns;
    if ((remaining -= count) < 0) return tr("Program limit exceeded");
    auto result = Value::array(matrix);
    result.columns = columns;
    if (key == "rdm") {
        if (!source->isArray()) return tr("Invalid array");
        result.items = source->items;
        result.items.resize(count, Value::real("0"));
    } else if (key == "trn") {
        for (int col = 0; col < rows; ++col)
            for (int row = 0; row < columns; ++row)
                result.items.append(source->items.at(row * rows + col));
        if (source->complexArray()) {
            for (auto &cell : result.items)
                cell.imaginary = Decimal::complexArithmetic("conj", "0", "0", cell.text, cell.imaginary).imaginary;
        }
    } else if (key == "ranm") {
        // Twenty equiprobable outcomes with two encodings of zero.
        for (int i = 0; i < count; ++i) {
            const int draw = QRandomGenerator::global()->bounded(20);
            result.items.append(Value::real(QString::number(draw < 10 ? draw : 10 - draw)));
        }
    } else {
        auto fill = key == "con" ? x : Value::real("0");
        if (!fill.prepareCell()) return tr("Invalid number");
        result.items.fill(fill, count);
        if (key == "idn")
            for (int i = 0; i < count; i += columns + 1) result.items[i] = Value::real("1");
    }
    result.promoteCells();
    if (named) *source = result;
    else {
        state.lastArgs = binary ? QList<Value>{target, x} : QList<Value>{x};
        s.append(result);
    }
    return {};
}

// Split and assemble in stack order. Vectors expose individual scalar values.
void Backend::Value::appendLines(QList<Value> &parts, bool byColumn) const {
    if (isVector()) {
        for (int i = 0; i < columns; ++i) appendElement(parts, i);
        return;
    }
    const int count = byColumn ? columns : rowCount();
    const int width = byColumn ? rowCount() : columns;
    for (int i = 0; i < count; ++i) {
        auto line = array(false);
        line.columns = width;
        for (int j = 0; j < width; ++j)
            line.items.append(items.at(byColumn ? j * columns + i : i * columns + j));
        parts.append(line);
    }
}

Backend::Value Backend::Value::assemble(const QList<Value> &parts, bool byColumn) {
    const auto &first = parts.first();
    auto result = array(first.isVector());
    if (first.isVector()) {
        if (parts.size() > arrayLimit / first.columns) return {};
        result.columns = byColumn ? parts.size() : first.columns;
        result.items.resize(parts.size() * first.columns);
        for (int i = 0; i < parts.size(); ++i) {
            const auto &line = parts[i];
            if (!line.isVector() || line.columns != first.columns) return {};
            for (int j = 0; j < line.columns; ++j)
                result.items[byColumn ? j * result.columns + i : i * result.columns + j] = line.items[j];
        }
    } else {
        if (parts.size() > arrayLimit) return {};
        result.columns = parts.size();
        result.items = parts;
        for (auto &cell : result.items)
            if (!cell.prepareCell()) return {};
    }
    result.promoteCells();
    return result;
}

QString Backend::lineCommand(const QString &key, int &remaining) {
    auto &s = state.stack;
    if (s.isEmpty()) return tr("Need X value");
    const bool column = key.contains("col") || key == "cswp";
    const auto rounded = [](const Value &value, int limit) {
        return value.isUnitlessReal() ? Decimal::roundedSize(value.text, limit) : 0;
    };
    if (key.endsWith("→")) {
        const int count = rounded(s.constLast(), 99);
        if (!count) return tr("Invalid count");
        if (s.size() <= count) return tr("Not enough arguments");
        state.takeArgs(count + 1);
        const auto result = Value::assemble(state.lastArgs.first(count), column);
        if (result.isMissing()) return tr("Invalid array dimensions");
        if ((remaining -= result.items.size()) < 0) return tr("Program limit exceeded");
        s.append(result);
        return {};
    }
    const bool split = key.startsWith("→");
    const bool remove = key.endsWith('-');
    const bool insert = key.endsWith('+');
    const int arity = split ? 1 : remove ? 2 : key == "rcij" ? 4 : 3;
    if (s.size() < arity) return tr("Not enough arguments");
    state.takeArgs(arity);
    const auto &args = std::as_const(state.lastArgs);
    const auto &array = args.first();
    if (!array.isArray()) return tr("Invalid array");
    if ((remaining -= array.items.size()) < 0) return tr("Program limit exceeded");
    const int count = array.isVector() || column ? array.columns : array.rowCount();
    if (split && s.size() + count + 1 > 100) return tr("Stack full");
    if (split) {
        array.appendLines(s, column);
        s.append(Value::real(QString::number(count)));
        return {};
    }
    const int index = rounded(args.last(), count + int(insert)) - 1;
    if (index < 0) return tr("Invalid array index");
    if (key == "rci" || key == "rcij") {
        // RCIJ adds factor * source to destination before rounding once.
        const bool add = key == "rcij";
        const int source = rounded(args[2], count) - 1;
        if (source < 0) return tr("Invalid array index");
        if (!args[1].isUnitlessReal() && !args[1].isComplex()) return tr("Invalid number");
        const auto factor = args[1].magnitude();
        const int width = array.isMatrix() ? array.columns : 1;
        auto result = array;
        for (int j = 0; j < width; ++j) {
            const auto &a = array.items[source * width + j];
            const auto &b = array.items[index * width + j];
            if (array.complexArray() || args[1].isComplex()) {
                const auto z = Decimal::complexDot(a.coordinates() + b.coordinates(),
                                                  args[1].coordinates() + QStringList{add ? "1" : "0", "0"});
                if (z.error != Decimal::Error::None) return mathMessage(z.error);
                result.items[index * width + j] = Value::complex(z.real, z.imaginary);
                continue;
            }
            const auto value = add ? Decimal::dotProduct({a.operand(), b.operand()}, {factor, "1"})
                                   : Decimal::dotProduct({a.operand()}, {factor});
            if (value.error != Decimal::Error::None) return mathMessage(value.error);
            auto cell = Value::real(value.decimal);
            cell.fraction = value.label;
            cell.prepareCell();
            result.items[index * width + j] = cell;
        }
        result.promoteCells();
        s.append(result);
        return {};
    }
    QList<Value> parts;
    array.appendLines(parts, column);
    Value removed;
    if (remove) {
        if (parts.size() == 1) return tr("Invalid array dimensions");
        removed = parts.takeAt(index);
    } else if (insert) {
        const auto &source = args[1];
        if (array.items.size() + source.items.size() > arrayLimit) return tr("Invalid array dimensions");
        if (array.isMatrix() && source.isVector()) parts.insert(index, source);
        else if (array.isVector() && (source.isUnitlessReal() || source.isComplex())) parts.insert(index, source);
        else if (array.isMatrix() && source.isMatrix()) {
            QList<Value> added;
            source.appendLines(added, column);
            parts = parts.first(index) + added + parts.sliced(index);
        } else return tr("Invalid array");
    } else {
        const int other = rounded(args[1], parts.size()) - 1;
        if (other < 0) return tr("Invalid array index");
        parts.swapItemsAt(index, other);
    }
    const auto result = Value::assemble(parts, column);
    if (result.isMissing() || result.isMatrix() != array.isMatrix()) return tr("Invalid array dimensions");
    s.append(result);
    if (remove) s.append(removed);
    return {};
}

QString Backend::blockCommand(bool replace, int &remaining) {
    if (state.stack.size() < 3) return tr("Not enough arguments");
    state.takeArgs(3);
    const auto &args = std::as_const(state.lastArgs);
    const auto &array = args[0];
    const auto &x = args[2];
    if (!array.isArray()) return tr("Invalid array");
    int start = array.positionOf(args[1]) - 1;
    if (start < 0 || start >= array.items.size() || (array.isVector() && args[1].isList()))
        return tr("Invalid array index");
    const int top = start / array.columns, left = start % array.columns;
    int rows, columns;
    if (replace) {
        if (!x.isArray() || x.isMatrix() != array.isMatrix()) return tr("Invalid array");
        rows = x.rowCount();
        columns = x.columns;
        if (top + rows > array.rowCount() || left + columns > array.columns)
            return tr("Invalid array dimensions");
    } else {
        const int end = array.positionOf(x) - 1;
        if (end < 0 || end >= array.items.size() || (array.isVector() && x.isList()))
            return tr("Invalid array index");
        // SUB accepts either diagonal and either order of the two corners.
        const int bottom = end / array.columns, right = end % array.columns;
        start = qMin(top, bottom) * array.columns + qMin(left, right);
        rows = std::abs(bottom - top) + 1;
        columns = std::abs(right - left) + 1;
    }
    if ((remaining -= rows * columns) < 0) return tr("Program limit exceeded");
    auto result = replace ? array : Value::array(array.isMatrix());
    if (!replace) result.columns = columns;
    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < columns; ++j) {
            const int offset = start + i * array.columns + j;
            if (replace) {
                const auto &cell = x.items[i * columns + j];
                result.items[offset] = array.complexArray() && !cell.isComplex()
                    ? Value::complex(cell.text, "0") : cell;
            } else result.items.append(array.items[offset]);
        }
    }
    result.promoteCells();
    state.stack.append(result);
    return {};
}

QString Backend::factorMatrix(const QString &key, int depth, int &remaining) {
    auto &s = state.stack;
    const auto &a = s.constLast();
    if (!a.isMatrix()) return tr("Invalid array");
    const int m = a.rowCount(), n = a.columns;
    const bool eigen = key == "egv" || key == "egvl";
    const bool square = eigen || key == "schur" || key == "lu";
    const bool valuesOnly = key == "svl" || key == "egvl";
    if ((square && m != n) || (!valuesOnly && qMax(m, n) * qMax(m, n) > arrayLimit))
        return tr("Invalid array dimensions");
    const int outputs = valuesOnly ? 1 : eigen || key == "schur" ? 2 : 3;
    if (s.size() - 1 + outputs > 100) return tr("Stack full");
    const int work = qMin(m, n) * (m * n + (valuesOnly ? 0 : m * m + n * n));
    if (depth && (remaining -= work) < 0)
        return tr("Program limit exceeded");
    QStringList cells;
    for (const auto &cell : a.items) cells.append(cell.operand());
    const auto factors = a.complexArray() ? QList<QList<Decimal::Fraction>>() : Decimal::factor(key, cells, n);
    const int widths[] = {key == "qr" || key == "svd" ? m : n, n, key == "qr" ? n : m};
    if (a.complexArray() || (eigen && factors.isEmpty())) {
        cells.clear();
        for (const auto &cell : a.items) cells.append(cell.coordinates());
        const auto results = Decimal::complexFactor(key, cells, n);
        if (results.isEmpty()) return key == "lu" ? tr("Singular matrix") : mathMessage(Decimal::Error::Undefined);
        state.takeArgs(1);
        for (int i = 0; i < results.size(); ++i) {
            const bool vector = (valuesOnly || eigen || key == "svd") && i == outputs - 1;
            auto matrix = Value::array(!vector);
            matrix.columns = vector ? qMin(m, n) : widths[i];
            for (const auto &z : results[i]) {
                if (z.error != Decimal::Error::None) return mathMessage(z.error);
                matrix.items.append(z.imaginary.isEmpty() ? Value::real(z.real) : Value::complex(z.real, z.imaginary));
            }
            s.append(matrix);
        }
        return {};
    }
    if (factors.isEmpty()) return tr("Singular matrix");
    state.takeArgs(1);
    for (int i = 0; i < factors.size(); ++i) {
        const bool vector = (valuesOnly || eigen || key == "svd") && i == outputs - 1;
        auto matrix = Value::array(!vector);
        matrix.columns = vector ? qMin(m, n) : widths[i];
        for (const auto &value : factors[i]) {
            if (value.error != Decimal::Error::None) return mathMessage(value.error);
            auto cell = Value::real(value.decimal);
            cell.fraction = value.label;
            cell.prepareCell();
            matrix.items.append(cell);
        }
        s.append(matrix);
    }
    return {};
}

QString Backend::linearSystem(const QString &key, int depth, int &remaining) {
    const bool solve = key == "/" || key == "lsq";
    const auto &a = state.stack.constLast();
    if (!a.isMatrix()) return tr("Invalid array");
    const int m = a.rowCount(), n = a.columns;
    if (key != "lsq" && key != "rank" && key != "rref" && m != n) return tr("Invalid array dimensions");
    const bool scalar = key == "det" || key == "trace" || key == "rank" || key == "cond";
    int columns = scalar ? 0 : n;
    bool vector = false;
    const bool complex = a.complexArray() || (solve && state.stack.at(state.stack.size() - 2).complexArray());
    if (complex && (key == "cond" || key == "rank" || key == "rref")) return tr("Invalid number");
    auto append = [complex](QStringList &numbers, const Value &cell) {
        numbers.append(cell.operand());
        if (complex) numbers.append(cell.im());
    };
    QStringList cells, rhs;
    if (solve) {
        const auto &b = state.stack.at(state.stack.size() - 2);
        if (!b.isArray()) return tr("Invalid array");
        vector = b.isVector();
        columns = vector ? 1 : b.columns;
        if (b.items.size() != m * columns || n * columns > arrayLimit) return tr("Invalid array dimensions");
        for (const auto &cell : b.items) append(rhs, cell);
    }
    const int sides = key == "cond" ? n : key == "rref" ? 0 : columns;
    const int work = key == "trace" ? m * n : qMin(m, n) * (m * n + (m + n) * sides);
    if (depth && (remaining -= work) < 0) return tr("Program limit exceeded");
    for (const auto &cell : a.items) append(cells, cell);
    if (complex) {
        const auto values = Decimal::complexSystem(key, cells, n, rhs);
        if (values.isEmpty()) return tr("Singular matrix");
        auto result = Value::array(!vector);
        result.columns = vector ? n : columns;
        for (const auto &z : values) {
            if (z.error != Decimal::Error::None) return mathMessage(z.error);
            const auto cell = Value::complex(z.real, z.imaginary);
            if (scalar) result = cell;
            else result.items.append(cell);
        }
        state.takeArgs(solve ? 2 : 1);
        state.stack.append(result);
        return {};
    }
    const auto values = Decimal::linearSystem(key, cells, n, rhs);
    if (values.isEmpty()) return key == "cond" ? tr("Infinite result") : tr("Singular matrix");
    auto result = Value::array(!vector);
    result.columns = vector ? n : columns;
    for (const auto &value : values) {
        if (value.error != Decimal::Error::None) return mathMessage(value.error);
        auto cell = Value::real(value.decimal);
        cell.fraction = value.label;
        if (scalar) {
            result = cell;
            break;
        }
        cell.prepareCell();
        result.items.append(cell);
    }
    state.takeArgs(solve ? 2 : 1);
    state.stack.append(result);
    return {};
}

QString Backend::matrixProduct(int depth, int &remaining) {
    auto &s = state.stack;
    const auto &left = s.at(s.size() - 2);
    const auto &right = s.constLast();
    const bool complex = left.complexArray() || right.complexArray();
    const int inner = left.columns;
    const int rows = left.rowCount();
    const int columns = right.isVector() ? 1 : right.columns;
    if (inner != (right.isVector() ? right.columns : right.rowCount()) || rows > arrayLimit / columns)
        return tr("Invalid array dimensions");
    if (depth && (remaining -= rows * columns * inner) < 0) return tr("Program limit exceeded");

    // Prepare each column once. The dot product accumulates before rounding.
    QList<QStringList> cols(columns);
    for (int k = 0; k < inner; ++k)
        for (int j = 0; j < columns; ++j) {
            const auto &cell = right.items[k * columns + j];
            cols[j].append(cell.operand());
            if (complex) cols[j].append(cell.im());
        }
    auto result = Value::array(right.isMatrix());
    result.items.reserve(rows * columns);
    result.columns = right.isVector() ? rows : columns;
    for (int i = 0; i < rows; ++i) {
        QStringList row;
        for (int k = 0; k < inner; ++k) {
            const auto &cell = left.items[i * inner + k];
            row.append(cell.operand());
            if (complex) row.append(cell.im());
        }
        for (const auto &column : std::as_const(cols)) {
            if (complex) {
                const auto z = Decimal::complexDot(row, column);
                if (z.error != Decimal::Error::None) return mathMessage(z.error);
                result.items.append(Value::complex(z.real, z.imaginary));
                continue;
            }
            const auto product = Decimal::dotProduct(row, column);
            if (product.error != Decimal::Error::None) return mathMessage(product.error);
            auto cell = Value::real(product.decimal);
            cell.fraction = product.label;
            cell.prepareCell();
            result.items.append(cell);
        }
    }
    state.takeArgs(2);
    s.append(result);
    return {};
}

QString Backend::arrayCommand(const QString &key, bool binary, int &remaining) {
    auto &stack = state.stack;
    state.takeArgs(binary ? 2 : 1);
    // Put the array on the left for scaling without changing LASTARG.
    const bool reverse = key == "*" && state.lastArgs.constLast().isArray();
    const auto &left = !binary || reverse ? state.lastArgs.constLast() : state.lastArgs.constFirst();
    const auto &right = reverse ? state.lastArgs.constFirst() : state.lastArgs.constLast();
    const bool scale = key == "*" || key == "/";
    const bool vectorsOnly = key == "dot" || key == "cross";
    if (!left.isArray() || (vectorsOnly && !left.isVector())) return tr("Invalid number");
    if (scale && !right.isUnitlessReal() && !right.isComplex()) return tr("Invalid number");
    if (binary && !scale && (!right.isArray() || left.isMatrix() != right.isMatrix()))
        return tr("Invalid number");
    const bool complex = left.complexArray() || right.complexArray() || right.isComplex();
    const int n = left.items.size();
    if (binary && !scale && (n != right.items.size() || left.columns != right.columns))
        return left.isMatrix() ? tr("Invalid array dimensions") : tr("Vector lengths must match");
    if (key == "cross" && n != 3) return tr("CROSS requires two 3D vectors");
    if ((remaining -= n) < 0) return tr("Program limit exceeded");

    if (key == "conj" && !complex) {
        stack.append(left);
        return {};
    }
    if (key == "dot" || key == "abs") {
        QStringList y;
        for (const auto &cell : left.items) {
            y.append(cell.operand());
            if (complex) y.append(cell.im());
        }
        if (key == "abs") {
            const auto norm = Decimal::vectorNorm(y);
            if (norm.error != Decimal::Error::None) return mathMessage(norm.error);
            stack.append(Value::real(norm.value));
            return {};
        }
        QStringList x;
        if (complex) {
            for (const auto &cell : right.items) x.append(cell.coordinates());
            const auto z = Decimal::complexDot(y, x);
            if (z.error != Decimal::Error::None) return mathMessage(z.error);
            stack.append(Value::complex(z.real, z.imaginary));
            return {};
        }
        for (const auto &cell : right.items) x.append(cell.operand());
        const auto result = Decimal::dotProduct(y, x);
        if (result.error != Decimal::Error::None) return mathMessage(result.error);
        auto scalar = Value::real(result.decimal);
        scalar.fraction = result.label;
        stack.append(scalar);
        return {};
    }

    auto result = Value::array(left.isMatrix());
    result.columns = left.columns;
    result.items.reserve(n);
    for (int i = 0; i < n; ++i) {
        if (complex) {
            Decimal::ComplexResult z;
            if (key == "cross") {
                const int j = (i + 1) % 3, k = (i + 2) % 3;
                z = Decimal::complexDot(left.items[j].coordinates() + left.items[k].coordinates(),
                                        right.items[k].coordinates() + right.items[j].coordinates(), true);
            } else {
                const auto &a = left.items[i];
                const auto &b = scale ? right : right.items[i];
                z = Decimal::complexArithmetic(key, a.magnitude(), a.im(), b.magnitude(), b.im());
            }
            if (z.error != Decimal::Error::None) return mathMessage(z.error);
            result.items.append(Value::complex(z.real, z.imaginary));
            continue;
        }
        Decimal::Fraction cell;
        if (key == "cross") {
            const int j = (i + 1) % 3, k = (i + 2) % 3;
            cell = Decimal::determinant2(left.items[j].operand(), left.items[k].operand(),
                                         right.items[j].operand(), right.items[k].operand());
        } else {
            const auto &component = left.items[i];
            const auto &operand = scale ? right : right.items[i];
            const auto x = operand.magnitude();
            const auto y = binary ? component.operand() : QString("0");
            if (component.exact() || (operand.exact() && !operand.fraction.contains("π"))) {
                cell = Decimal::fractionOperation(key, x, y);
            } else {
                const auto r = Decimal::calculate(key, x, y, turnSize());
                cell = {r.value, {}, r.error};
            }
        }
        if (cell.error != Decimal::Error::None) return mathMessage(cell.error);
        auto component = Value::real(cell.decimal);
        component.fraction = cell.label;
        component.prepareCell();
        result.items.append(component);
    }
    stack.append(result);
    return {};
}

QString Backend::apply(const QString &action, const QString &payload, int depth, int &remaining, Scopes *scopes) {
    QString key = action;
    auto &s = state.stack;
    auto &input = state.input;
    const QString full = tr("Stack full");
    const auto start = input.lastIndexOf(' ') + 1;
    const bool suffixed = enteringWord() && suffixBase(input.back());
    const auto current = input.mid(start, input.size() - start - suffixed);
    // A keyboard word can contain digits from a different base until its
    // suffix is known. Touch keys always follow the selected entry base.
    const bool typed = key.size() == 5 && key.startsWith("word");
    if (typed) {
        const auto ch = key.back();
        if (!enteringWord()) return tr("Invalid number");
        if (suffixBase(ch) && !(entryBase() == 16 && current == "#" && (ch == 'b' || ch == 'd')))
            key = ch;
        else if (QString("0123456789ABCDEF").contains(ch.toUpper()))
            key = ch.isDigit() ? QString(ch) : "hex" + QString(ch.toUpper());
        else return tr("Invalid number");
    }
    const int target = commandBase(key);
    if (key.size() == 1 && suffixBase(key[0])) {
        if (!enteringWord() || suffixed) return tr("Invalid number");
        if (current != "#" && parseEntry(current + key, state.base).error != Decimal::Error::None)
            return tr("Invalid number");
        input += key;
        return {};
    }
    // Desktop draft commits and selectors never consume pending entry or stack space.
    if (key == "replaceStatistics") {
        Value replacement;
        if (!payload.startsWith("[[") || !parseArray(payload, replacement) || replacement.complexArray()) return tr("Invalid array");
        if (replacement.columns == 1) {
            const auto previous = state.observations.statisticsMatrix();
            for (int i = 0; i < replacement.items.size(); ++i) {
                auto &cell = replacement.items[i];
                if (previous.columns == 1 && i < previous.items.size() && cell == previous.items[i])
                    cell = state.observations.items.at(i);
                else if (cell.fraction.endsWith("/1")) cell.fraction.chop(2);
            }
        }
        state.observations = replacement;
        return {};
    }
    if ((key == "xcol" || key == "ycol") && !payload.isEmpty()) {
        const auto column = payload.toInt();
        if (column < 1 || column > arrayLimit) return tr("Invalid array index");
        (key == "xcol" ? state.xColumn : state.yColumn) = column;
        return {};
    }
    if (fitModels.contains(key)) {
        state.fitModel = key;
        return {};
    }
    if (key == "replaceArray") {
        Value replacement;
        if (editing() || s.isEmpty() || !s.constLast().isArray() || !payload.startsWith('[') ||
            !parseArray(payload, replacement) || replacement.isVector() != s.constLast().isVector())
            return tr("Invalid array");
        s.last() = replacement;
        return {};
    }
    if (target == state.base) return {};
    if (key == "enter" && !editing() && s.isEmpty()) return {};
    if (key == "space") {
        if (current.isEmpty()) return {};
        const auto parsed = parseEntry(input.mid(start), state.base);
        if (parsed.error != Decimal::Error::None) return mathMessage(parsed.error);
        input += ' ';
        return {};
    }
    if (key == "clear") {
        input.clear();
        s.clear();
        return {};
    }
    if (key == "polar" || key == "rect") {
        state.polar = key == "polar";
        return {};
    }
    if (key == "angle" || key == "deg" || key == "rad" || key == "grad") {
        if (key == "grad") state.angle = Angle::Grads;
        else if (key == "rad" || (key == "angle" && degrees())) state.angle = Angle::Radians;
        else state.angle = Angle::Degrees;
        return {};
    }
    if (key == "back" || key == "drop") {
        if (editing()) {
            input.chop(key == "back" ? 1 : input.size());
            if (input.mid(start) == "-" || input.mid(start) == "#-") input.chop(1);
        }
        else if (!s.isEmpty()) s.removeLast();
        return {};
    }
    if (key == "#") {
        if (!current.isEmpty()) return tr("Invalid number");
        if (s.size() + input.count(' ') >= 100) return full;
        input += '#';
        return {};
    }
    const bool hexLetter = key.size() == 4 && key.startsWith("hex") && QString("ABCDEF").contains(key.back());
    if (hexLetter || (key.size() == 1 && QString("0123456789.e").contains(key))) {
        if ((!typed || suffixed) && ((hexLetter && entryBase() != 16) || disabledDigit(key)))
            return tr("Invalid number");
        if (s.size() + input.count(' ') >= 100) return full;
        if (key == "." && (current.contains('.') || current.contains('e'))) return {};
        if (key == "e" && current.contains('e')) return {};
        if (current.isEmpty() && (key == "." || key == "e")) input += key == "." ? "0" : "1";
        if (enteringWord()) {
            const auto digits = current.size() - 1 - current.startsWith("#-");
            if (digits >= Decimal::maxBits) return tr("Numeric overflow");
        } else if (current.size() >= 24) return tr("Invalid number");
        input.insert(input.size() - suffixed, hexLetter ? key.right(1) : key);
        return {};
    }
    if (key == "neg" && !current.isEmpty()) {
        if (current == "#") return tr("Invalid number");
        int pos = start + current.indexOf('e') + 1 + enteringWord();
        if (input.mid(pos, 1) == "-") input.remove(pos, 1);
        else input.insert(pos, '-');
        return {};
    }
    if (editing() && key != "bestfit" && key != "purg") {
        for (const auto &part : input.split(' ', Qt::SkipEmptyParts)) {
            const auto parsed = parseEntry(part, state.base);
            if (parsed.error != Decimal::Error::None) return mathMessage(parsed.error);
            s.append(part.startsWith('#') ? Value::word(parsed.value) : Value::real(parsed.value));
        }
        input.clear();
        if (key == "enter") return {};
    }
    if (target) {
        state.base = target;
        return {};
    }
    if (key == "sq") key = "square";
    if (key == "rand") key = "random";
    if (key == "dup") {
        if (s.isEmpty()) return tr("Need X value");
        key = "enter";
    }
    if (key == "key") return waitCommand(true, remaining);
    if (key == "wait") return waitCommand(false, remaining);
    if (listCommands.contains(key)) return listCommand(key, scopes);
    if (lineCommands.contains(key)) return lineCommand(key.replace("->", "→"), remaining);
    if (key == "sub" || key == "repl") return blockCommand(key == "repl", remaining);
    if (key == "trn" || key == "idn" || key == "con" || key == "rdm" || key == "ranm")
        return constructArray(key, scopes, remaining);
    if (key == "input") return promptCommand(true, remaining);
    if (key == "msgbox") return promptCommand(false, remaining);
    if (key == "disp" || key == "cllcd" || key == "freeze") return displayCommand(key, depth);
    if (key == "program") {
        // Keep one representation for execution, recall and saved sessions.
        const auto source = programSource(tokenize(payload.section(' ', 1)));
        if (!validProgram(source)) return tr("Invalid program");
        const auto name = variableName(payload.section(' ', 0, 0));
        if (!validName(name)) return tr("Invalid variable name");
        state.variables.insert(name, Value::program(source));
        return {};
    }
    if (key == "define") {
        if (s.isEmpty()) return tr("Need X value");
        if (!s.last().isEquation()) return tr("Invalid expression");
        const auto equation = s.takeLast();
        const auto name = equation.text.section('(', 0, 0).mid(1).trimmed();
        state.variables.insert(name, equation);
        return {};
    }
    if (key == "str→" || key == "str->") {
        if (s.isEmpty()) return tr("Need X value");
        if (!s.last().isString()) return tr("Invalid string");
        const auto original = s.takeLast();
        const auto words = tokenize(stringContents(original.text));
        const auto source = programSource(words);
        if (validProgram(source)) s.append(Value::program(source));
        else if (!words.isEmpty()) {
            const auto program = "<< " + source + " >>";
            if (!validProgram(program)) return tr("Invalid program");
            const auto error = runProgram(program, depth, remaining);
            if (!error.isEmpty()) return error;
        }
        state.lastArgs = {original};
        return {};
    }
    if (key == "eval" && !s.isEmpty() && (s.last().isString() || s.last().isList() || s.last().isArray())) return {};
    if (key == "call" || (key == "eval" && !s.isEmpty() && (s.last().isProgram() || s.last().isAlgebraic() || s.last().isFunctional()))) {
        QString called = payload;
        Value object = key == "call" ? state.variables.value(payload) : s.takeLast();
        // Evaluating a quoted name resolves the same object as a bare name.
        // RCL always returns the object itself, including a stored program.
        while (object.isAlgebraic() && validName(variableName(object.text))) {
            if (++depth >= 32) {
                remaining = -1;
                return tr("Program limit exceeded");
            }
            const auto name = variableName(object.text);
            if (scopes) {
                for (auto it = scopes->crbegin(); it != scopes->crend(); ++it) {
                    if (it->contains(name)) {
                        s.append(it->value(name));
                        return {};
                    }
                }
            }
            called = name;
            object = state.variables.value(name);
        }
        if (object.isMissing()) return tr("Unknown variable");
        if (object.isProgram()) return runProgram(object.text, depth, remaining, called);
        if (object.isAlgebraic() || object.isFunctional())
            return evaluateAlgebraic(object.text, depth, remaining, -1, scopes ? *scopes : Scopes{}, called);
        if (s.size() >= 100) return full;
        s.append(object);
        return {};
    }
    if (statisticsKeys.contains(key)) {
        if (key.startsWith("utp")) {
            const int count = key == "utpn" || key == "utpf" ? 3 : 2;
            if (s.size() < count) return tr("Not enough arguments");
            QStringList args;
            for (int i = s.size() - count; i < s.size(); ++i) {
                if (!s.at(i).isUnitlessReal()) return tr("Invalid number");
                args.append(s.at(i).text);
            }
            const auto result = Decimal::upperTail(key, args);
            if (result.error != Decimal::Error::None) return mathMessage(result.error);
            state.lastArgs = s.last(count);
            s.resize(s.size() - count);
            s.append(Value::real(result.value));
            return {};
        }
        auto &data = state.observations;
        if (key == "colsig" || key == "xcol" || key == "ycol") {
            const int count = key == "colsig" ? 2 : 1;
            if (s.size() < count) return count == 2 ? tr("Need X and Y values") : tr("Need X value");
            const auto column = [](const Value &v) {
                return v.isUnitlessReal() ? Decimal::roundedSize(v.text, arrayLimit) : 0;
            };
            const int x = key == "ycol" ? state.xColumn : column(s.at(s.size() - count));
            const int y = key == "xcol" ? state.yColumn : column(s.constLast());
            if (!x || !y) return tr("Invalid array index");
            state.xColumn = x;
            state.yColumn = y;
            s.resize(s.size() - count);
            return {};
        }
        if (key == "sig+" || key == "stosig") {
            if (s.isEmpty()) return tr("Need X value");
            const auto &x = s.constLast();
            if (key == "stosig" && !x.isMatrix()) return tr("Invalid array");
            if (x.complexArray() || (!x.isArray() && !x.isUnitlessReal())) return tr("Invalid number");
            const int width = x.isArray() ? x.columns : 1;
            if (key == "stosig") data = Value::array(true);
            if (data.columns && data.columns != width) return tr("Invalid array dimensions");
            if (data.items.size() + (x.isArray() ? x.items.size() : 1) > arrayLimit)
                return tr("Array storage limit exceeded");
            data.columns = width;
            if (!x.isArray()) data.items.append(x);
            else if (width == 1) {
                // Keep exact integers in scalar form in legacy one-column records.
                for (int i = 0; i < x.items.size(); ++i) x.appendElement(data.items, i);
            } else data.items.append(x.items);
            s.removeLast();
        } else if (key == "clsig") {
            data = Value::array(true);
        } else {
            const bool predict = key == "predx" || key == "predy";
            if (predict) {
                if (s.isEmpty()) return tr("Need X value");
                if (!s.constLast().isUnitlessReal()) return tr("Invalid number");
            } else if (key != "bestfit" && s.size() + (key == "lr" ? 2 : 1) > 100) return full;
            if (key == "nsig") s.append(Value::real(QString::number(state.observationCount())));
            else if (data.items.isEmpty()) return tr("No observations");
            else if (key == "corr" || key == "cov" || key == "lr" || key == "bestfit" || predict) {
                if (state.xColumn > data.columns || state.yColumn > data.columns)
                    return tr("Invalid array index");
                if (data.rowCount() < 2) return tr("Need at least two observations");
                QStringList x, y;
                for (int offset = 0; offset < data.items.size(); offset += data.columns) {
                    x.append(data.items.at(offset + state.xColumn - 1).magnitude());
                    y.append(data.items.at(offset + state.yColumn - 1).magnitude());
                }
                if (key == "bestfit") {
                    const auto best = Decimal::bestFit(x, y, fitModels);
                    if (best.isEmpty()) return tr("Singular fit");
                    state.fitModel = best;
                    return {};
                }
                const auto results = Decimal::pairedStatistics(key, x, y, state.fitModel,
                                                               predict ? s.constLast().magnitude() : QString());
                for (const auto &result : results)
                    if (result.error != Decimal::Error::None) return mathMessage(result.error);
                if (predict) state.takeArgs(1);
                for (const auto &result : results) s.append(Value::real(result.value));
            } else if (key == "rclsig") {
                if (data.items.size() > arrayLimit) return tr("Array storage limit exceeded");
                s.append(data.statisticsMatrix());
            } else if (key == "sig-") {
                const int start = data.items.size() - data.columns;
                if (data.columns == 1) s.append(data.items.at(start));
                else {
                    auto row = Value::array(false);
                    row.columns = data.columns;
                    row.items = data.items.mid(start);
                    s.append(row);
                }
                data.items.resize(start);
                if (!start) data.columns = 0;
            } else {
                const int rows = data.rowCount();
                if ((key == "sdev" || key == "var") && rows < 2)
                    return tr("Need at least two observations");
                auto results = Value::array(false);
                results.columns = data.columns;
                for (int column = 0; column < data.columns; ++column) {
                    QStringList values;
                    values.reserve(rows);
                    for (int row = 0; row < rows; ++row)
                        values.append(data.items.at(row * data.columns + column).magnitude());
                    const auto result = Decimal::statistic(key, values);
                    if (result.error != Decimal::Error::None) return mathMessage(result.error);
                    results.items.append(Value::real(result.value));
                }
                s.append(data.columns == 1 ? results.items.first() : results);
            }
        }
        return {};
    }
    if (key == "sto" || key == "rcl" || key == "purg") {
        if (!validName(payload) || variableName(payload).isEmpty()) return tr("Invalid variable name");
        if (key == "sto") {
            if (s.isEmpty()) return tr("Need X value");
            state.variables.insert(payload, s.takeLast());
        } else {
            if (!state.variables.contains(payload)) return tr("Unknown variable");
            if (key == "purg") state.variables.remove(payload);
            else {
                if (s.size() >= 100) return full;
                s.append(state.variables.value(payload));
            }
        }
        return {};
    }
    if (key == "stws") {
        if (s.isEmpty()) return tr("Need X value");
        if (!s.last().isScalar()) return tr("Invalid number");
        if (!s.last().unit.isEmpty()) return tr("Incompatible units");
        const int bits = Decimal::roundedSize(s.last().text, Decimal::maxBits);
        if (!bits) return tr("Word size must be 1–64");
        s.removeLast();
        state.wordSize = bits;
        return {};
    }
    if (key == "result") {
        if (payload.isEmpty() && s.isEmpty()) return tr("Need X value");
        const Value index = payload.isEmpty() ? s.takeLast() : Value::real(payload);
        bool ok;
        const auto n = index.text.toULongLong(&ok);
        const int position = resultIndex(n);
        if (!ok || !index.isUnitlessReal() || position < 0) return tr("Result not found");
        if (s.size() >= 100) return full;
        s.append(savedResults.at(position).value);
        return {};
    }
    if (key == "lastx" || key == "lastarg") {
        if (state.lastArgs.isEmpty()) return tr("No previous X value");
        const bool all = key == "lastarg";
        if (s.size() + (all ? state.lastArgs.size() : 1) > 100) return full;
        if (all) s.append(state.lastArgs);
        else s.append(state.lastArgs.last());
        return {};
    }
    if (key == "rcws") {
        if (s.size() >= 100) return full;
        s.append(Value::real(QString::number(state.wordSize)));
        return {};
    }
    const int bitArity = Decimal::bitArity(key);
    const bool comparison = comparisons.contains(key);
    const bool combine = key == "r->c" || key == "r→c";
    const bool product = key == "dot" || key == "cross";
    const bool binary = key == "lsq" || product || combine || comparison || bitArity == 2 || key == "convert" || key == "swap" || key == "root" || key == "mod" || key == "logx"
        || (key.size() == 1 && QString("+-*/^%").contains(key));
    const bool indexed = key == "roll" || key == "pick";
    if ((binary || indexed || key == "over") && s.size() < 2)
        return s.isEmpty() ? tr("Need X and Y values") : tr("Need Y value");
    if (indexed) {
        if (!s.last().unit.isEmpty()) return tr("Incompatible units");
        bool ok = false;
        const auto level = s.takeLast();
        const int depth = level.isScalar() ? level.text.toInt(&ok) : 0;
        return applyLevel(key == "pick" ? StackAction::Pick : StackAction::Roll, ok ? depth : 0);
    }
    const auto name = key.startsWith("sto") ? key.mid(3) : key;
    int reg = name.size() == 1 ? QString("ABCDEF").indexOf(name) : -1;
    if (reg >= 0 && key.startsWith("sto")) {
        if (s.isEmpty()) return tr("Need X value");
        state.registers[reg] = s.takeLast();
        return {};
    }
    if (key == "clipboardPaste") {
        if (s.size() >= 100) return full;
        const auto text = payload.trimmed();
        // Preserve whole literals containing spaces (matrices, strings, lists, etc.).
        Value single;
        const auto error = parseLiteral(text, single);
        if (error.isEmpty()) {
            s.append(single);
            return {};
        }
        // Scan only as far as the available stack space. execute() rolls back
        // both the current entry and the entire batch on any error.
        static const QRegularExpression field(R"(\S+)", QRegularExpression::UseUnicodePropertiesOption);
        auto fields = field.globalMatch(text);
        if (text.isEmpty() || !fields.hasNext()) return error;
        while (fields.hasNext()) {
            if (s.size() >= 100) return full;
            const auto match = fields.next();
            if (match.capturedLength() == text.size()) return error;
            Value number;
            const auto invalid = parseLiteral(match.captured(), number);
            if (!invalid.isEmpty()) return invalid;
            if (!number.isScalar() && !number.isComplex()) return tr("Invalid number");
            s.append(number);
        }
        return {};
    }
    const bool timestamp = key == "tsec" || key == "tmsc";
    if (reg >= 0 || timestamp || key == "pi" || key == "tau" || key == "phi" || key == "euler" || key == "random" || key == "paste" || key == "enter" || key == "over") {
        if (s.size() >= 100) return full;
        if (reg >= 0) s.append(state.registers[reg]);
        else if (timestamp) {
            const auto now = key == "tsec" ? QDateTime::currentSecsSinceEpoch()
                                           : QDateTime::currentMSecsSinceEpoch();
            s.append(Value::real(QString::number(now)));
        } else if (key == "pi") s.append(Value::real(Decimal::pi()));
        else if (key == "tau") s.append(Value::real(Decimal::tau()));
        else if (key == "phi") s.append(Value::real(Decimal::phi()));
        else if (key == "euler") s.append(Value::real(Decimal::calculate("exp", "1", "0", 0).value));
        else if (key == "random") {
            const int n = QRandomGenerator::global()->bounded(1, 1000000000);
            s.append(Value::real(Decimal::parse(QString::number(n) + "e-9").value));
        } else if (key == "paste") {
            Value value;
            const auto error = parseLiteral(payload.trimmed(), value);
            if (!error.isEmpty()) return error;
            if (depth && (remaining -= value.arrayCells()) < 0) return tr("Program limit exceeded");
            s.append(value);
        } else {
            const int depth = key == "over" ? 2 : 1;
            const auto value = s.at(s.size() - depth);
            s.append(value);
        }
        return {};
    }
    if (s.isEmpty()) return tr("Need X value");
    // Capture the original operand before conversions. press() rolls back failed operations.
    if (key == "+" && (s.last().isList() || s.at(s.size() - 2).isList())) {
        state.takeArgs(2);
        auto list = Value::list();
        for (const auto *v : {&state.lastArgs.constFirst(), &state.lastArgs.constLast()}) {
            if (v->isList()) list.items.append(v->items);
            else list.items.append(*v);
        }
        int budget = listLimit;
        if (!fitsList(list, listDepth, budget)) return tr("Invalid list");
        s.append(list);
        return {};
    }
    const bool concatenate = key == "+" && (s.last().isString() || s.at(s.size() - 2).isString());
    if (concatenate || key == "→str" || key == "->str") {
        auto contents = [&](const Value &v) {
            if (v.isString()) return v.text.sliced(1, v.text.size() - 2);
            return escapeString(numbers({v}, {}, false).first());
        };
        state.takeArgs(concatenate ? 2 : 1);
        auto text = contents(state.lastArgs.constLast());
        if (concatenate) text.prepend(contents(state.lastArgs.constFirst()));
        const auto literal = '"' + text + '"';
        if (!validString(literal)) return tr("Invalid string");
        s.append(Value::string(literal));
        return {};
    }
    if (key == "lu" || key == "lq" || key == "qr" || key == "svl" || key == "svd" ||
        key == "schur" || key == "egv" || key == "egvl")
        return factorMatrix(key, depth, remaining);
    if (key == "rank" || key == "cond" || key == "rref" ||
        key == "det" || key == "trace" || key == "lsq" ||
        ((key == "inv" || key == "/") && s.last().isMatrix()))
        return linearSystem(key, depth, remaining);
    if (key == "*" && s.at(s.size() - 2).isMatrix() && s.last().isArray())
        return matrixProduct(depth, remaining);
    if ((key == "conj" && s.last().isArray()) || product || (key == "abs" && s.last().isVector()) || (key == "neg" && s.last().isArray()) ||
        ((key == "+" || key == "-" || key == "*" || key == "/") &&
         (s.last().isArray() || s.at(s.size() - 2).isArray())))
        return arrayCommand(key, binary, remaining);
    if (key == "abs" || key == "arg" || (key == "sign" && s.last().isComplex())) {
        const auto x = s.takeLast();
        if (!x.isComplex() && !x.isUnitlessReal()) return tr("Invalid number");
        state.lastArgs = {x};
        if (key == "sign") {
            const auto z = Decimal::direction(x.text, x.imaginary);
            if (z.error != Decimal::Error::None) return mathMessage(z.error);
            s.append(Value::complex(z.real, z.imaginary));
        } else if (key == "abs" && x.exact()) {
            const auto f = Decimal::fractionOperation(key, x.operand(), "0");
            s.append(Value::real(f.decimal));
            s.last().fraction = f.label;
        } else {
            const auto result = key == "abs" ? Decimal::magnitude(x.text, x.isComplex() ? x.imaginary : "0")
                : Decimal::argument(x.text, x.isComplex() ? x.imaginary : "0", turnSize());
            if (result.error != Decimal::Error::None) return mathMessage(result.error);
            s.append(Value::real(result.value));
        }
        return {};
    }
    const bool split = key == "c->r" || key == "c→r";
    if (key != "swap" && key != "same" &&
        (combine || split || key == "re" || key == "im" || key == "conj" ||
         s.last().isComplex() || (binary && s.at(s.size() - 2).isComplex()))) {
        const auto x = s.takeLast();
        const auto y = binary ? s.takeLast() : Value::real(key == "inv" ? "1" : "0");
        state.lastArgs = binary ? QList<Value>{y, x} : QList<Value>{x};
        if (combine) {
            if (!x.isUnitlessReal() || !y.isUnitlessReal()) return tr("Invalid number");
            s.append(Value::complex(y.text, x.text));
        } else if (split || key == "re" || key == "im") {
            if (!x.isComplex()) return tr("Invalid number");
            if (split && s.size() >= 99) return full;
            if (key != "im") s.append(Value::real(x.text));
            if (key != "re") s.append(Value::real(x.imaginary));
        } else {
            if ((!x.isComplex() && !x.isUnitlessReal()) || (!y.isComplex() && !y.isUnitlessReal()) ||
                (key == "conj" && !x.isComplex())) return tr("Invalid number");
            const QString xi = x.isComplex() ? x.imaginary : "0";
            const QString yi = y.isComplex() ? y.imaginary : "0";
            if (key == "==" || key == "!=" || key == "≠") {
                const bool equal = xi == yi && Decimal::compare("==", y.magnitude(), x.magnitude());
                s.append(Value::real(equal == (key == "==") ? "1" : "0"));
            } else {
                const auto z = Decimal::complexArithmetic(key, y.magnitude(), yi, x.magnitude(), xi);
                if (z.error != Decimal::Error::None) return mathMessage(z.error);
                s.append(Value::complex(z.real, z.imaginary));
            }
        }
        return {};
    }
    if (key != "swap") {
        if (key != "same" && (!s.last().isScalar() || (binary && !s.at(s.size() - 2).isScalar())))
            return tr("Invalid number");
        state.lastArgs = s.mid(s.size() - (binary ? 2 : 1));
    }
    if (key == "toq" || key == "toqpi" || key == "eval") {
        auto &x = s.last();
        if (!x.isReal()) return tr("Invalid number");
        if (key == "eval") x.fraction.clear();
        else if (x.fraction.isEmpty() || x.fraction.contains("π") != (key == "toqpi")) {
            const auto f = Decimal::approximate(x.text, key == "toqpi");
            if (f.error != Decimal::Error::None) return mathMessage(f.error);
            x.fraction = f.label;
        }
        return {};
    }
    if (key.startsWith("unit:")) {
        const auto unit = canonicalUnit(key.mid(5));
        auto &x = s.last();
        if (!x.isReal() || unit.isEmpty() || !Decimal::validUnit(unit)) return tr("Invalid unit");
        if (x.unit.isEmpty()) x.unit = unit;
        else {
            const auto converted = Decimal::quantity("convert", "1", unit, x.magnitude(), x.unit);
            if (converted.number.error != Decimal::Error::None) return mathMessage(converted.number.error);
            x = Value::real(converted.number.value);
            x.unit = unit;
        }
        return {};
    }
    if (key == "r2b" || key == "b2r") {
        if (!s.last().unit.isEmpty()) return tr("Incompatible units");
        auto &x = s.last();
        if (key == "r2b" && x.isReal())
            x = Value::word(Decimal::toWord(x.text, state.wordSize));
        else if (key == "b2r" && x.isWord())
            x = Value::real(Decimal::integerText(x.text, 10, state.wordSize));
        return {};
    }
    auto x = s.takeLast();
    if (key == "swap") {
        s.insert(s.size()-1, x);
        return {};
    }
    auto y = !binary ? Value::real("0") : key == "%" ? s.last() : s.takeLast();
    if (key == "same") {
        s.append(Value::real(y == x ? "1" : "0"));
        return {};
    }
    if (comparison) {
        if (!x.isReal() || !y.isReal()) return tr("Invalid number");
        if (x.unit != y.unit) return tr("Incompatible units");
        s.append(Value::real(Decimal::compare(key, y.magnitude(), x.magnitude()) ? "1" : "0"));
        return {};
    }
    unsigned long turn = turnSize();
    if (!x.unit.isEmpty() && (key == "sin" || key == "cos" || key == "tan")) {
        if (x.unit == "rad") turn = 0;
        else if (x.unit == "deg") turn = 360;
        else if (x.unit == "grad") turn = 400;
        else if (x.unit == "arcmin") turn = 21600;
        else if (x.unit == "arcsec") turn = 1296000;
        else return tr("Incompatible units");
        x.unit.clear();
    }
    if (key == "convert" || key == "ubase" || !x.unit.isEmpty() || !y.unit.isEmpty()) {
        if (!x.isReal() || !y.isReal()) return tr("Incompatible units");
        const auto result = Decimal::quantity(key, x.magnitude(), x.unit, y.magnitude(), y.unit);
        if (result.number.error != Decimal::Error::None) return mathMessage(result.number.error);
        s.append(Value::real(result.number.value));
        s.last().unit = result.unit;
        return {};
    }
    if (x.isReal() && y.isReal() && (x.exact() || y.exact())) {
        const auto f = Decimal::fractionOperation(key, x.operand(), y.operand());
        if (f.error != Decimal::Error::None) return mathMessage(f.error);
        if (!f.label.isEmpty()) {
            s.append(Value::real(f.decimal));
            s.last().fraction = f.label;
            return {};
        }
    }
    if (x.isReal() && y.isReal() && (key == "and" || key == "or" || key == "xor" ||
                             key == "not" || key == "nand" || key == "nor")) {
        // Logical operations on ordinary numbers have one-bit truth tables.
        auto truth = [](const Value &v) { return QString::number(v.text != "0"); };
        s.append(Value::real(Decimal::calculateBits(key, truth(x), truth(y), 1).value));
        return {};
    }
    // HP 48 mixed arithmetic applies R→B before the four basic operations.
    if (x.isReal() != y.isReal() && key.size() == 1 && QString("+-*/").contains(key)) {
        auto &operand = x.isReal() ? x : y;
        operand = Value::word(Decimal::toWord(operand.text, state.wordSize));
    }
    const bool word = x.isWord() && (!binary || y.isWord());
    auto visible = [&](const Value &v) {
        return v.isReal() ? v.text : Decimal::integerText(v.text, 10, state.wordSize);
    };
    const auto result = bitArity ? Decimal::calculateBits(key, x.text, y.text, state.wordSize)
        : word ? Decimal::calculateWord(key, x.text, y.text, state.wordSize, turn)
               : Decimal::calculate(key, visible(x), visible(y), turn);
    if (result.error == Decimal::Error::None) {
        const bool real = (!bitArity && !word) || Decimal::integerText(result.value, 10, 64).isEmpty();
        s.append(real ? Value::real(result.value) : Value::word(result.value));
    }
    return mathMessage(result.error);
}
