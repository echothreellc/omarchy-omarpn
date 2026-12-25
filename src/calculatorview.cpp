#include "calculatorview.h"
#include <QClipboard>
#include <QGuiApplication>

CalculatorView::CalculatorView(Backend &backend) : engine(backend), snapshot(engine.display(true)) {
    connect(&engine, &Backend::changed, this, [this] {
        snapshot = engine.display(true);
        emit displayChanged();
    });
}

bool CalculatorView::press(const QString &key) {
    const auto action = snapshot.value("commands").toMap().value(key, key).toString();
    const auto payload = action == "paste" ? QGuiApplication::clipboard()->text() : QString();
    const auto result = engine.press(key, payload);
    if (!result.copyText.isEmpty()) QGuiApplication::clipboard()->setText(result.copyText);
    return result.stackAction;
}
