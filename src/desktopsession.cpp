#include "desktopsession.h"
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

DesktopSession::DesktopSession(Backend &engine, QSettings &profile)
    : backend(engine), settings(profile), lock(settings.fileName() + ".session.lock") {
    // QSettings uses its own short-lived .lock during atomic replacement.
    lock.setStaleLockTime(0);
    if (QDir().mkpath(QFileInfo(settings.fileName()).absolutePath())) lock.tryLock();
    settings.sync();
    if (!temporary() && !settings.contains("session")) {
        QSettings legacy("Omarchy", "rpncalc");
        legacy.setFallbacksEnabled(false);
        auto keys = backend.options().keys();
        keys << "session" << "swap";
        for (const auto &key : keys)
            if (legacy.contains(key) && !settings.contains(key))
                settings.setValue(key, legacy.value(key));
        settings.sync();
    }
    if (settings.status() != QSettings::NoError ||
        (settings.contains("session") && !backend.restore(settings.value("session").toByteArray()))) {
        qWarning("Cannot restore desktop session. Leaving the saved profile untouched.");
        lock.unlock();
        return;
    }
    // Older versions saved false even when the user never changed the default.
    if (!settings.contains("separator") && settings.value("swap").toBool())
        backend.configure("separator", 1);
    for (const auto &name : backend.options().keys())
        if (settings.contains(name)) backend.configure(name, settings.value(name));
    if (temporary()) return;

    saved = backend.saveWithHistory();
    preferences = backend.options();
    timer.setSingleShot(true);
    timer.setInterval(2000);
    QObject::connect(&backend, &Backend::changed, &timer, [this] { timer.start(); });
    QObject::connect(&timer, &QTimer::timeout, &timer, [this] { save(); });
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, &timer, [this] { save(); });
}

void DesktopSession::save() {
    const auto snapshot = backend.saveWithHistory();
    const auto options = backend.options();
    if (snapshot == saved && options == preferences) return;
    settings.setValue("session", snapshot);
    for (auto it = options.begin(); it != options.end(); ++it)
        settings.setValue(it.key(), it.value());
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qWarning("Cannot save desktop session.");
        return;
    }
    saved = snapshot;
    preferences = options;
}
