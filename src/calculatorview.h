#pragma once
#include "backend.h"

// The only calculator interface exposed to QML. Desktop services stay here.
class CalculatorView : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap display READ display NOTIFY displayChanged)
public:
    explicit CalculatorView(Backend &engine);
    QVariantMap display() const { return snapshot; }
    Q_INVOKABLE QVariantMap inspectComplex(int level) const { return engine.inspectComplex(level); }
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE QString enterComplex(const QString &real, const QString &imaginary);
    Q_INVOKABLE bool press(const QString &key);
signals:
    void displayChanged();
private:
    Backend &engine;
    QVariantMap snapshot;
};
