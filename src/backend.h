#pragma once
#include <QObject>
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
    struct State {
        QStringList stack;
        QString input;
        QStringList registers = QStringList(6, "0");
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
    bool baseMenu = false;
    bool second = false;
    bool hyperbolic = false;
    bool disabledDigit(const QString &key) const;
    QString actionFor(const QString &key) const;
    void resetModes();
    QString execute(const QString &key, const QString &payload);
    QString apply(const QString &key, const QString &payload);
};
