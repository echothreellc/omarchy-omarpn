#include "floating.h"

#include <QCoreApplication>
#include <QProcess>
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
