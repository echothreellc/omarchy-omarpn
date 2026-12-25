#pragma once
#include <QLockFile>
#include <QSettings>
#include <QTimer>

class Backend;

// One desktop process owns the saved profile. Other windows work on copies.
class DesktopSession {
public:
    DesktopSession(Backend &backend, QSettings &settings);
    bool temporary() const { return !lock.isLocked(); }

private:
    void save();
    Backend &backend;
    QSettings &settings;
    QLockFile lock;
    QTimer timer;
    QByteArray saved;
    QVariantMap preferences;
};
