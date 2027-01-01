#pragma once
#include <QObject>
#include "notation.h"
#include <optional>
#include <functional>
#include <QRegularExpression>
#include <QDataStream>
#include <QStringList>
#include <QVariantMap>

namespace Decimal { enum class Error; }
namespace Restricted { class Calculation; class Target; }

class Backend : public QObject {
    Q_OBJECT
public:
    static QString mathMessage(Decimal::Error error);
    // A frontend sends physical key IDs and renders display() after changed().
    // Paste supplies text as payload. Only copy can return nonempty copyText.
    struct KeyResult {
        bool stackAction = false;
        QString copyText;
    };
    KeyResult press(const QString &key, const QString &payload = {});
    QVariantMap display(bool desktop = false) const;

    // A display lasts for one submission, independent of session and undo history.
    struct ProgramDisplay {
        QStringList lines = QStringList(7);
        int mask = 0;
        bool active = false;
        QStringList visibleLines() const;
    };
    const ProgramDisplay &programDisplay() const { return lcd; }
    void resetProgramDisplay() { lcd = {}; }

    // INPUT edits the supplied text. MSGBOX passes nullptr for acknowledgement.
    // Returning false cancels execution, including enclosing programs.
    struct InputOptions {
        int cursor = -1; // Unicode character offset, -1 for end of line
        bool overwrite = false;
        QString notation; // Empty for an ordinary HP string prompt.
        bool alpha = false;
        bool verify = false;
        bool object = false;
        bool retry = false;
    };
    using ProgramPrompt = std::function<bool(const QString &, QString *, const InputOptions &)>;
    void setProgramPrompt(ProgramPrompt handler) { promptHandler = std::move(handler); }

    // Timeout in ms: 0 polls, -1 waits for a key, positive values delay.
    // Return HP rc.p in tenths, 0 for no key or -1 for cancellation.
    using ProgramWait = std::function<int(int)>;
    void setProgramWait(ProgramWait handler) { waitHandler = std::move(handler); }

    // Host configuration, inspection and session persistence.
    QVariantMap options() const { return preferences; }
    void configure(const QString &name, const QVariant &value);
    QStringList rows(bool full = false) const;
    QStringList memory(bool full = false) const;
    static const QStringList fitModels, statisticsKeys, operations, variableActions, reports, controlWords, comparisons;
    static const QStringList inputFlags;
    struct SourceRange { qsizetype start, end; };
    enum class Syntax { Algebraic, Functional };
    static QStringList algebraFunctions(Syntax syntax = Syntax::Algebraic);
    // Syntax only. The receiving profile must validate every generated token.
    static QStringList expressionTokens(const QString &source, Syntax syntax = Syntax::Algebraic);
    QString expression(const QString &source, SourceRange *at = nullptr, Syntax syntax = Syntax::Algebraic);
    static QStringList tokenize(const QString &line, bool groupLists = true,
                                QList<SourceRange> *ranges = nullptr);
    static QString variableName(QString token);
    QString program(const QString &name) const;
    struct DebugFrame {
        quint64 id;
        QString name, source;
        QList<SourceRange> sites;
        int instruction = -1;
        bool trapping = false;
    };
    enum class DebugEvent { Enter, Before, Error, Leave };
    // Synchronous, read-only observations. Returning false at Before or
    // Error aborts this call. Frame references expire on callback return.
    using Observer = std::function<bool(const Backend &, DebugEvent, const QList<DebugFrame> &,
                                        const QString &, bool caught)>;
    void debugCall(const QString &name, Observer observer);
    QVariantList debugLocals(int index) const;
    QList<SourceRange> debugSites(const QString &canonical) const;
    struct Definition {
        enum Kind { Program, Function } kind = Program;
        QString name, source, declared;
        QStringList parameters;
    };
    QList<Definition> definitions() const;
    struct DefinitionEdit {
        enum Action { Create, Replace, Duplicate, Rename, Remove, ClearVariables } action;
        QString name, expected, target, source;
    };
    QString editDefinition(const DefinitionEdit &edit);
    struct Diagnostic {
        QString error;
        SourceRange range{};
        QString canonical;
    };
    static Diagnostic checkDefinition(const DefinitionEdit &edit);
    static bool definitionName(const QString &name);
    // Read one instruction, advancing i over any additional tokens it consumes.
    struct Instruction { QString action, payload; };
    Instruction instruction(const QStringList &tokens, int &i) const;
    static constexpr int arrayLimit = 1024;
    static int commandBase(const QString &key);
    bool validLiteral(const QString &text, int wordBase = 0) const;
    static bool validCell(const QString &token);
    bool readArray(QList<QStringList> &rows, bool &vector, bool statistics = false) const;
    enum class StackAction { Pick, Roll, Delete };
    bool changeLevel(StackAction action, int level);
    QVariantMap inspectLevel(int level) const;
    QVariantMap inspectVariable(const QString &name) const;
    QVariantMap inspectResult(quint64 number) const;
    QVariantMap typedValues(bool includeRegisters = false) const;
    QVariantMap variables(bool full = false) const;
    struct ResultRow {
        quint64 number;
        QString expression, value;
        std::optional<EntryMode> mode;
    };
    void recordResult(const QString &expression, std::optional<EntryMode> mode = {});
    bool hasResults() const { return !savedResults.isEmpty(); }
    void clearResults();
    bool deleteResult(quint64 number);
    void recordDesktopResult(const QString &action);
    QList<ResultRow> results(bool full = false) const;
    QString error() const { return message; }
    bool decimalComma() const;
    // Radians and degrees retain the original serialized boolean values.
    enum class Angle : quint8 { Radians, Degrees, Grads };
    bool degrees() const { return state.angle == Angle::Degrees; }
    QString angleUnit() const {
        return degrees() ? "DEG" : state.angle == Angle::Radians ? "RAD" : "GRAD";
    }
    bool canUndo() const { return !undo.isEmpty(); }
    bool canRedo() const { return !redo.isEmpty(); }
    bool editing() const { return !state.input.isEmpty(); }
    bool hasX() const { return editing() || !state.stack.isEmpty(); }
    struct SessionDefaults {
        Angle angle = Angle::Degrees;
        int base = 10;
        int wordSize = 64;
        quint8 undoLimit = 100;
        quint8 resultLimit = 100;
    };
    void startSession(const SessionDefaults &defaults);
    QByteArray save() const;
    QByteArray saveObject(const QString &name) const;
    QString importObject(const QByteArray &data);
    QByteArray saveWithHistory() const;
    bool restore(const QByteArray &data);
    int undoDepth() const { return undo.size(); }
    int redoDepth() const { return redo.size(); }
signals:
    void changed();
private:
    friend class Restricted::Calculation;
    friend class Restricted::Target;
    // Process-local invalidation only. Never restore a preview's revision from disk or undo.
    quint64 revision = 0;
    QVariantMap preferences{{"multilineMatrices", true}, {"group", false}, {"separator", 0}, {"notation", 0}, {"significant", 10}, {"places", 2}};
    static constexpr int listDepth = 16;
    static constexpr int snapshotCellLimit = 10000;
    static constexpr int listLimit = 10000;
    class Value {
        // Session tags have their own numbering, including retired encodings.
        enum class Kind { Missing, Real, Word, String, Algebraic, Program, List, Vector, Matrix, Complex, InputFlag, Functional };
        Kind kind = Kind::Missing;
        Value(Kind kind, const QString &text) : kind(kind), text(text) {}

    public:
        Value() = default;
        static Value real(const QString &text) { return Value(Kind::Real, text); }
        static Value word(const QString &text) { return Value(Kind::Word, text); }
        static Value string(const QString &text) { return Value(Kind::String, text); }
        static Value functional(const QString &text) { return Value(Kind::Functional, text); }
        bool isFunctional() const { return kind == Kind::Functional; }
        static Value algebraic(const QString &text) { return Value(Kind::Algebraic, text); }
        static Value program(const QString &text) { return Value(Kind::Program, text); }
        static Value inputFlag(const QString &text) { return Value(Kind::InputFlag, text); }
        bool isInputFlag() const { return kind == Kind::InputFlag; }
        static Value list() { return Value(Kind::List, {}); }

        // Row-major items share QList storage across stack copies and snapshots.
        int columns = 0;
        bool isMatrix() const { return kind == Kind::Matrix; }
        bool isVector() const { return kind == Kind::Vector; }
        bool isArray() const { return isMatrix() || isVector(); }
        static Value array(bool matrix) { return Value(matrix ? Kind::Matrix : Kind::Vector, {}); }
        int rowCount() const { return items.size() / columns; }
        int positiveIndex() const;
        int positionOf(const Value &position) const;
        void appendElement(QList<Value> &out, int index) const;
        void appendLines(QList<Value> &parts, bool byColumn) const;
        static Value assemble(const QList<Value> &parts, bool byColumn);
        bool prepareCell();
        bool complexArray() const { return isArray() && !items.isEmpty() && items.first().isComplex(); }
        void promoteCells();
        Value statisticsMatrix() const;
        int arrayCells() const {
            if (isArray()) return items.size();
            int count = 0;
            for (const auto &item : items) count += item.arrayCells();
            return count;
        }
        QString arraySummary() const {
            return isMatrix() ? "[[" + dimensions() + "]]" : "[" + dimensions() + " …]";
        }
        QString dimensions() const {
            return isMatrix() ? QString("%1 × %2").arg(rowCount()).arg(columns)
                              : QString::number(columns);
        }
        QString text;
        QString imaginary;
        static Value complex(const QString &real, const QString &imaginary) {
            Value pair(Kind::Complex, real);
            pair.imaginary = imaginary;
            return pair;
        }
        bool isComplex() const { return kind == Kind::Complex; }
        QString fraction;
        QString unit;
        QList<Value> items;
        bool isMissing() const { return kind == Kind::Missing; }
        bool isReal() const { return kind == Kind::Real; }
        bool isUnitlessReal() const { return isReal() && unit.isEmpty(); }
        bool isWord() const { return kind == Kind::Word; }
        bool isScalar() const { return isReal() || isWord(); }
        bool isList() const { return kind == Kind::List; }
        bool isAlgebraic() const { return kind == Kind::Algebraic; }
        bool isEquation() const { return isAlgebraic() && text.contains('='); }
        bool isString() const { return kind == Kind::String; }
        bool isProgram() const { return kind == Kind::Program; }
        QString suffix() const { return unit.isEmpty() ? QString() : "_" + unit; }
        QString im() const { return isComplex() ? imaginary : "0"; }
        QStringList coordinates() const { return {magnitude(), im()}; }
        QString magnitude() const { return fraction.contains("π") ? text : operand(); }
        bool exact() const { return !fraction.isEmpty() && !fraction.startsWith("≈"); }
        QString operand() const { return exact() ? fraction : text; }
        bool operator==(const Value &v) const {
            return kind == v.kind && columns == v.columns && text == v.text && imaginary == v.imaginary && fraction == v.fraction && unit == v.unit && items == v.items;
        }
        friend QDataStream &operator<<(QDataStream &out, const Value &v) {
            Q_ASSERT(!v.isMissing());
            if (v.isArray()) {
                out << QString("[") << quint8((v.isMatrix() ? 15 : 14) + (v.complexArray() ? 2 : 0))
                    << quint32(v.columns) << quint32(v.items.size());
                for (const auto &cell : v.items) out << cell.text << (cell.isComplex() ? cell.imaginary : cell.fraction);
                return out;
            }
            if (v.isList()) {
                out << QString("{") << quint8(11) << quint32(v.items.size());
                for (const auto &item : v.items) out << item;
                return out;
            }
            if (v.isComplex()) return out << v.text << quint8(13) << v.imaginary;
            if (v.isFunctional()) return out << v.text << quint8(18);
            if (v.isInputFlag()) return out << v.text << quint8(12);
            if (v.isString()) return out << v.text << quint8(10);
            if (v.isAlgebraic()) return out << v.text << quint8(9);
            if (v.isProgram()) return out << v.text << quint8(8);
            // Tags 0 and 1 match the word/real boolean in older sessions.
            const quint8 type = v.fraction.isEmpty() ? v.isReal() : 2;
            out << v.text << quint8(v.unit.isEmpty() ? type : type + 2);
            if (!v.fraction.isEmpty()) out << v.fraction;
            if (!v.unit.isEmpty()) out << v.unit;
            return out;
        }
        friend QDataStream &operator>>(QDataStream &in, Value &v) {
            int budget = listLimit;
            return read(in, v, listDepth, budget);
        }
        static QDataStream &read(QDataStream &in, Value &v, int depth, int &budget) {
            quint8 type = 0;
            QString text;
            in >> text >> type;
            if ((type >= 14 && type <= 17) && text == "[") {
                quint32 columns = 0, count = 0;
                in >> columns >> count;
                if (!columns || !count || count > arrayLimit || count > quint32(budget) ||
                    count % columns || (type % 2 == 0 && count != columns)) {
                    in.setStatus(QDataStream::ReadCorruptData);
                    return in;
                }
                budget -= int(count);
                v = array(type % 2 != 0);
                v.columns = int(columns);
                for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
                    auto cell = real({});
                    in >> cell.text >> cell.fraction;
                    v.items.append(type >= 16 ? complex(cell.text, cell.fraction) : cell);
                }
                return in;
            }
            if (type == 11 && text == "{") {
                v = list();
                quint32 count = 0;
                in >> count;
                if (!depth || count > quint32(budget)) {
                    in.setStatus(QDataStream::ReadCorruptData);
                    return in;
                }
                budget -= int(count);
                for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
                    Value item;
                    read(in, item, depth - 1, budget);
                    v.items.append(item);
                }
                return in;
            }
            // Tags 8 and 9 distinguish SIGN from legacy negation.
            if (type == 13) {
                v = complex(text, {});
                in >> v.imaginary;
            } else if (type == 18) v = functional(text);
            else if (type == 12) v = inputFlag(text);
            else if (type == 10) v = string(text);
            else if (type == 9 || type == 7) {
                if (type == 7) {
                    static const QRegularExpression legacySign(R"(\bsign\s*\()");
                    text.replace(legacySign, "neg(");
                }
                v = algebraic(text);
            } else if (type == 5 || type == 6 || type == 8) {
                if (type != 8) {
                    auto words = text.split(' ');
                    for (auto &word : words) {
                        if (word == "sign") word = "neg";
                        if (type == 5 && word.isUpper() && Backend::controlWords.contains(word.toLower()))
                            word = word.toLower();
                    }
                    text = words.join(' ');
                }
                v = program(text);
            } else if (type <= 4) {
                v = type == 0 ? word(text) : real(text);
                if (type == 2 || type == 4) in >> v.fraction;
                if (type == 3 || type == 4) {
                    in >> v.unit;
                    if (v.unit.isEmpty()) in.setStatus(QDataStream::ReadCorruptData);
                }
            } else {
                in.setStatus(QDataStream::ReadCorruptData);
            }
            return in;
        }
    };
    QStringList numbers(const QList<Value> &values, const QString &entry, bool full, QVariantMap *complexRows = nullptr, int wordBits = 0) const;
    ProgramDisplay lcd;
    ProgramPrompt promptHandler;
    ProgramWait waitHandler;
    struct State {
        bool sameCalculation(const State &other) const;
        QList<Value> stack;
        QList<Value> lastArgs;
        void takeArgs(int count) {
            lastArgs = stack.mid(stack.size() - count);
            stack.resize(stack.size() - count);
        }
        QString input;
        QList<Value> registers = QList<Value>(6, Value::real("0"));
        QMap<QString, Value> variables;
        Value observations = Value::array(true);
        int xColumn = 1, yColumn = 2;
        QString fitModel = "linfit";
        int observationCount() const {
            return observations.items.isEmpty() ? 0 : observations.rowCount();
        }
        int wordSize = 64;
        Angle angle = Angle::Degrees;
        int base = 10;
        bool polar = false;
        bool fitsArrays() const;
    } state;
    unsigned long turnSize() const {
        return degrees() ? 360 : state.angle == Angle::Grads ? 400 : 0;
    }
    QVariantMap inspectValue(const Value &value) const;
    int resultIndex(quint64 number) const;
    struct SavedResult {
        quint64 number;
        QString expression;
        Value value;
        std::optional<EntryMode> mode;
    };
    QList<SavedResult> savedResults;
    quint64 nextResult = 1;
    static bool validateValue(Value &value, quint32 header, int base);
    static QByteArray encodeState(const State &state);
    static bool decodeState(const QByteArray &data, State &s);
    quint8 undoLimit = 100;
    quint8 resultLimit = 100;
    struct HistoryStep {
        State snapshot;
        quint64 group;
        bool typing;
    };
    QList<HistoryStep> undo, redo;
    quint64 nextGroup = 0;
    QString message;
    QString shift;
    QString activeMenu;
    bool second = false;
    bool hyperbolic = false;
    bool enteringWord() const { return state.input.section(' ', -1).startsWith('#'); }
    int entryBase() const;
    bool disabledDigit(const QString &key) const;
    QString actionFor(const QString &key) const;
    void resetModes();
    QString execute(const QString &key, const QString &payload,
                    std::optional<StackAction> indexed = {}, int level = 0,
                    const DefinitionEdit *edit = nullptr, const Value *imported = nullptr,
                    const Value *accepted = nullptr, bool expressionResult = false);
    QString applyDefinition(const DefinitionEdit &edit);
    QString applyLevel(StackAction action, int level);
    static constexpr int instructionLimit = 10000;
    static bool validName(const QString &name);
    Observer observer;
    QList<DebugFrame> frames;
    quint64 nextFrame = 0;
    bool unwinding = false;
    using Scopes = QList<QMap<QString, Value>>;
    QList<const Scopes *> debugScopes;
    void enterFrame(const QString &name, const QString &source, QList<SourceRange> sites, const Scopes &bindings);
    void leaveFrame();
    bool beforeInstruction(int index, bool trapping = false);
    QString instructionError(const QString &error, int &remaining);
    class Algebra;
    static bool validAlgebraic(const QString &source, SourceRange *at = nullptr);
    QString evaluateAlgebraic(const QString &source, int depth, int &remaining, int arity = -1,
                              const QList<QMap<QString, Value>> &scopes = {}, const QString &name = {},
                              const Algebra *compiled = nullptr, SourceRange *at = nullptr);
    static bool validString(const QString &text);
    static bool validProgram(const QString &source, int *at = nullptr);
    QStringList programTokens(const QString &source, QList<SourceRange> *positions) const;
    QString runProgram(const QString &source, int depth, int &remaining, const QString &name = {});
    QString waitCommand(bool poll, int &remaining);
    bool validInput(const QString &reply, const QString &notation) const;
    bool inputObject(const QString &reply, const QString &notation, Value &result) const;
    static bool validFunctional(const QString &source);
    static bool validInputExpression(const QString &reply, Syntax syntax);
    static bool inputOptions(const Value &list, QString &answer, InputOptions &options);
    QString promptCommand(bool input, int &remaining);
    QString displayCommand(const QString &key, int depth);
    static const QStringList listCommands, lineCommands;
    QString lineCommand(const QString &key, int &remaining);
    QString blockCommand(bool replace, int &remaining);
    static bool fitsList(const Value &v, int depth, int &budget);
    static bool parseCell(const QString &token, Value &cell);
    static bool parseArray(const QString &text, Value &value);
    QString parseLiteral(const QString &text, Value &value, int depth = 0) const;
    QString resolveTarget(Value &target, Scopes *scopes, Value *&object);
    QString constructArray(const QString &key, Scopes *scopes, int &remaining);
    QString factorMatrix(const QString &key, int depth, int &remaining);
    QString linearSystem(const QString &key, int depth, int &remaining);
    QString matrixProduct(int depth, int &remaining);
    QString arrayCommand(const QString &key, bool binary, int &remaining);
    QString listCommand(const QString &key, Scopes *scopes);
    QString apply(const QString &key, const QString &payload, int depth, int &remaining, Scopes *scopes = nullptr);
};
