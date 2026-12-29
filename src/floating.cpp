#include "floating.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <QQuickWindow>

void floatOnFirstFrame(QQuickWindow *window, const QString &hyprctl) {
    // Wait until the compositor has mapped the surface. Explicitly target this
    // process so another window gaining focus during startup is never affected.
    const QString batch = QStringLiteral(
        "dispatch hl.dsp.window.float({ window = \"pid:%1\", action = \"on\" }) ; "
        "dispatch hl.dsp.window.resize({ window = \"pid:%1\", x = %2, y = %3, relative = false }) ; "
        "dispatch hl.dsp.window.center({ window = \"pid:%1\" })")
        .arg(QCoreApplication::applicationPid()).arg(window->width()).arg(window->height());

    QObject::connect(window, &QQuickWindow::frameSwapped, window, [window, hyprctl, batch] {
        auto *request = new QProcess(window);
        QObject::connect(request, &QProcess::finished, request, &QObject::deleteLater);
        QObject::connect(request, &QProcess::errorOccurred, request, &QObject::deleteLater);
        request->start(hyprctl, {"--batch", batch});
    }, Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
}

static QSize floatingSize(const QByteArray &output) {
    const auto clients = QJsonDocument::fromJson(output).array();
    for (const auto &entry : clients) {
        const auto client = entry.toObject();
        if (client["pid"].toInteger() != QCoreApplication::applicationPid()) continue;
        if (!client["floating"].toBool() || client["fullscreen"].toInt(-1) != 0 ||
            client["fullscreenClient"].toInt() != 0) return {};
        const auto size = client["size"].toArray();
        if (size.size() == 2)
            return QSize(size.at(0).toInt(), size.at(1).toInt());
    }
    return {};
}

FloatingWindow::FloatingWindow(QQuickWindow *window, const QString &command)
    : QObject(window), hyprctl(command) {}

void FloatingWindow::resetSize(int width, int height) {
    auto *query = new QProcess(this);
    connect(query, &QProcess::errorOccurred, query, &QObject::deleteLater);
    connect(query, &QProcess::finished, this, [this, query, width, height](int code, QProcess::ExitStatus status) {
        query->deleteLater();
        if (code || status != QProcess::NormalExit || floatingSize(query->readAllStandardOutput()).isEmpty()) return;
        const auto resize = QStringLiteral(
            "hl.dsp.window.resize({ window = \"pid:%1\", x = %2, y = %3, relative = false })")
            .arg(QCoreApplication::applicationPid()).arg(width).arg(height);
        auto *request = new QProcess(this);
        connect(request, &QProcess::finished, request, &QObject::deleteLater);
        connect(request, &QProcess::errorOccurred, request, &QObject::deleteLater);
        request->start(hyprctl, {"dispatch", resize});
    });
    query->start(hyprctl, {"-j", "clients"});
}

void watchFloatingSize(QQuickWindow *window, const QString &hyprctl, std::function<void(QSize)> remember) {
    // Qt can report both floating and tiled clients as maximized. Read the
    // size and state from the same compositor snapshot after a resize burst.
    auto *settle = new QTimer(window);
    settle->setSingleShot(true);
    settle->setInterval(75);
    auto *query = new QProcess(window);
    auto resized = [settle] { settle->start(); };
    QObject::connect(window, &QWindow::widthChanged, settle, resized);
    QObject::connect(window, &QWindow::heightChanged, settle, resized);
    QObject::connect(settle, &QTimer::timeout, query, [query, settle, hyprctl] {
        if (query->state() != QProcess::NotRunning) {
            settle->start();
            return;
        }
        query->start(hyprctl, {"-j", "clients"});
    });
    QObject::connect(query, &QProcess::finished, window, [query, remember](int code, QProcess::ExitStatus status) {
        const auto output = query->readAllStandardOutput();
        if (code || status != QProcess::NormalExit) return;
        const auto size = floatingSize(output);
        if (!size.isEmpty()) remember(size);
    });
}
