#pragma once
#include <QObject>
#include <QStringList>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList rows READ rows NOTIFY changed)
    Q_PROPERTY(QStringList memory READ memory NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool degrees READ degrees NOTIFY changed)
    Q_PROPERTY(bool editing READ editing NOTIFY changed)
public:
    QStringList rows() const;
    QStringList memory() const;
    QString error() const { return message; }
    bool degrees() const { return state.degrees; }
    bool editing() const { return !state.input.isEmpty(); }
    Q_INVOKABLE void press(QString key);
    QByteArray save() const;
    void restore(const QByteArray &data);
signals:
    void changed();
private:
    struct State {
        QStringList stack;
        QString input;
        QStringList registers = QStringList(6, "0");
        bool degrees = true;
    } state;
    QList<State> undo, redo;
    QString message;
    QString apply(QString key);
};
