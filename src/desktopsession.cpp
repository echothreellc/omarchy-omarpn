#include "desktopsession.h"
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

static constexpr int preferencesVersion = 1;

static bool supportedProfile(const QSettings &profile) {
    return profile.status() == QSettings::NoError &&
           (!profile.contains("preferencesVersion") ||
            profile.value("preferencesVersion").toString() == QString::number(preferencesVersion));
}

DesktopSession::DesktopSession(Backend &engine, QSettings &profile)
    : backend(engine), settings(profile), lock(settings.fileName() + ".session.lock") {
    // QSettings uses its own short-lived .lock during atomic replacement.
    lock.setStaleLockTime(0);
    if (QDir().mkpath(QFileInfo(settings.fileName()).absolutePath())) lock.tryLock();
    settings.sync();
    if (!supportedProfile(settings)) {
        qWarning("Cannot read desktop preferences. Leaving the saved profile untouched.");
        lock.unlock();
        return;
    }

    // Stage the old application's keys until its session has passed validation.
    QVariantMap imported;
    const bool unversioned = !settings.contains("preferencesVersion");
    if (!temporary() && unversioned && !settings.contains("session")) {
        QSettings legacy("Omarchy", "rpncalc");
        legacy.setFallbacksEnabled(false);
        if (supportedProfile(legacy)) {
            auto keys = backend.options().keys();
            keys << "session" << "swap";
            for (const auto &key : keys)
                if (legacy.contains(key) && !settings.contains(key))
                    imported.insert(key, legacy.value(key));
        }
    }
    if ((settings.contains("session") || imported.contains("session")) &&
        !backend.restore(settings.value("session", imported.value("session")).toByteArray())) {
        qWarning("Cannot restore desktop session. Leaving the saved profile untouched.");
        lock.unlock();
        return;
    }
    for (auto it = imported.cbegin(); it != imported.cend(); ++it)
        settings.setValue(it.key(), it.value());
    if (!imported.isEmpty()) {
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            qWarning("Cannot import desktop profile.");
            lock.unlock();
            return;
        }
    }

    // Old profiles saved false even when the separator default was unchanged.
    if (unversioned && !settings.contains("separator") && settings.value("swap").toBool())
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
    settings.setValue("preferencesVersion", preferencesVersion);
    settings.remove("swap");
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
