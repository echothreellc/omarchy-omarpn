#pragma once
#include <QObject>
#include <QDataStream>
#include <QStringList>
#include <QVariantMap>

class Backend : public QObject {
    Q_OBJECT
public:
    // A frontend sends physical key IDs and renders display() after changed().
    // Paste supplies text as payload. Only copy can return nonempty copyText.
    struct KeyResult {
        bool stackAction = false;
        QString copyText;
    };
    KeyResult press(const QString &key, const QString &payload = {});
    QVariantMap display() const;

    // Host configuration, inspection and session persistence.
    QVariantMap options() const { return preferences; }
    void configure(const QString &name, const QVariant &value);
    QStringList rows() const;
    QStringList memory() const;
    QVariantMap variables(bool full = false) const;
    QString error() const { return message; }
    bool decimalComma() const;
    bool degrees() const { return state.degrees; }
    bool canUndo() const { return !undo.isEmpty(); }
    bool canRedo() const { return !redo.isEmpty(); }
    bool editing() const { return !state.input.isEmpty(); }
    QByteArray save() const;
    void restore(const QByteArray &data);
signals:
    void changed();
private:
    QVariantMap preferences{{"group", false}, {"separator", 0}, {"notation", 0}, {"significant", 10}, {"places", 2}};
    struct Value {
        QString text;
        bool real = true;
        Value() = default;
        Value(const QString &text, bool real = true) : text(text), real(real) {}
        bool operator==(const Value &v) const { return text == v.text && real == v.real; }
        friend QDataStream &operator<<(QDataStream &out, const Value &v) { return out << v.text << v.real; }
        friend QDataStream &operator>>(QDataStream &in, Value &v) { return in >> v.text >> v.real; }
    };
    QStringList numbers(const QList<Value> &values, const QString &entry, QStringList rows = {}) const;
    struct State {
        QList<Value> stack;
        QString input;
        QList<Value> registers = QList<Value>(6, Value("0"));
        QMap<QString, Value> variables;
        int wordSize = 64;
        bool degrees = true;
        int base = 10;
    } state;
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
    QString execute(const QString &key, const QString &payload);
    QString apply(const QString &key, const QString &payload);
};
