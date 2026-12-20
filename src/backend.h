#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap options READ options NOTIFY changed)
    Q_PROPERTY(QStringList rows READ rows NOTIFY changed)
    Q_PROPERTY(QStringList memory READ memory NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool degrees READ degrees NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool editing READ editing NOTIFY changed)
public:
    QVariantMap options() const { return preferences; }
    Q_INVOKABLE void configure(const QString &name, const QVariant &value);
    QStringList rows() const;
    QStringList memory() const;
    QString error() const { return message; }
    bool degrees() const { return state.degrees; }
    bool canUndo() const { return !undo.isEmpty(); }
    bool canRedo() const { return !redo.isEmpty(); }
    bool editing() const { return !state.input.isEmpty(); }
    Q_INVOKABLE void press(QString key);
    QByteArray save() const;
    void restore(const QByteArray &data);
signals:
    void changed();
private:
    QVariantMap preferences{{"group", false}, {"swap", false}, {"notation", 0}, {"significant", 10}, {"places", 2},
                            {"colors", 0}, {"sounds", false}, {"highlights", true}, {"memory", false}};
    struct State {
        QStringList stack;
        QString input;
        QStringList registers = QStringList(6, "0");
        bool degrees = true;
    } state;
    struct HistoryStep {
        State snapshot;
        quint64 group;
        bool typing;
    };
    QList<HistoryStep> undo, redo;
    quint64 nextGroup = 0;
    QString message;
    QString apply(QString key);
};
