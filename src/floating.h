#pragma once

#include <QObject>
#include <QString>
#include <QSize>
#include <functional>

class QQuickWindow;

void floatOnFirstFrame(QQuickWindow *window, const QString &hyprctl);
void watchFloatingSize(QQuickWindow *window, const QString &hyprctl, std::function<void(QSize)> remember);

class FloatingWindow : public QObject {
    Q_OBJECT
public:
    FloatingWindow(QQuickWindow *window, const QString &command);
    Q_INVOKABLE void resetSize(int width, int height);

private:
    QString hyprctl;
};
