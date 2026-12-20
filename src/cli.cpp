#include "backend.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QTextStream>

// A small second frontend. Each line is a key, optionally "paste <number>".
// Command-line arguments are also keys, with only the final display printed.
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Backend engine;
    QTextStream input(stdin), output(stdout);
    const auto keys = app.arguments().mid(1);
    auto press = [&](const QString &key) {
        const auto event = engine.press(key.section(' ', 0, 0), key.section(' ', 1));
        auto display = engine.display();
        if (!event.copyText.isEmpty()) display.insert("copyText", event.copyText);
        return display;
    };
    auto print = [&](const QVariantMap &display) {
        output << QString::fromUtf8(QJsonDocument::fromVariant(display).toJson(QJsonDocument::Compact)) << Qt::endl;
    };
    if (keys.isEmpty()) {
        QString line;
        while (input.readLineInto(&line)) print(press(line));
    } else {
        QVariantMap display;
        for (const auto &key : keys) display = press(key);
        print(display);
    }
    return engine.display().value("error").toString().isEmpty() ? 0 : 1;
}
