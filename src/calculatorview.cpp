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
    if (!result.copyText.isEmpty()) copyText(result.copyText);
    return result.stackAction;
}

void CalculatorView::copyText(const QString &text) {
    QGuiApplication::clipboard()->setText(text);
}

QString CalculatorView::enterComplex(const QString &real, const QString &imaginary) {
    // Each field is one component, so a comma is always a decimal separator.
    auto component = [](const QString &text) {
        return text.trimmed().replace(',', '.').replace(QChar(0x2212), '-');
    };
    engine.press("paste", "(" + component(real) + "," + component(imaginary) + ")");
    return engine.error();
}
