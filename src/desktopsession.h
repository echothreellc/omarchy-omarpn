#pragma once
#include <QLockFile>
#include <QSettings>
#include <QTimer>
#include <QSize>
#ifdef Q_OS_MACOS
#include <QPoint>
#include <optional>
#endif

class QWindow;

class Backend;

// One desktop process owns the saved profile. Other windows work on copies.
class DesktopSession {
public:
    DesktopSession(Backend &backend, QSettings &settings);
    QVariantMap initialProperties(QSize available) const;
#ifdef Q_OS_MACOS
    void restoreWindowPosition(QWindow *window) const;
#endif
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
#ifdef Q_OS_MACOS
    std::optional<QPoint> pendingPosition;
#endif
    QByteArray saved;
    QVariantMap preferences;
};

#ifdef Q_OS_MACOS
class MacWindowControls : public QObject {
    Q_OBJECT
public:
    explicit MacWindowControls(QWindow &window);
    Q_INVOKABLE void resetSize(int width, int height);

private:
    QWindow &window;
};
#endif
