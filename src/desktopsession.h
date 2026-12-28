#pragma once
#include <QLockFile>
#include <QSettings>
#include <QTimer>
#include <QSize>

class QWindow;

class Backend;

// One desktop process owns the saved profile. Other windows work on copies.
class DesktopSession {
public:
    DesktopSession(Backend &backend, QSettings &settings);
    QVariantMap initialProperties(QSize available) const;
    void watchWindow(QWindow *window);
    void rememberSize(QSize size);
    bool temporary() const { return !lock.isLocked(); }

private:
    void save();
    Backend &backend;
    QSettings &settings;
    QLockFile lock;
    QTimer timer;
    QSize pendingSize;
    QByteArray saved;
    QVariantMap preferences;
};
