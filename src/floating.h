#pragma once

#include <QString>
#include <QSize>
#include <functional>

class QQuickWindow;

void floatOnFirstFrame(QQuickWindow *window, const QString &hyprctl);
void watchFloatingSize(QQuickWindow *window, const QString &hyprctl, std::function<void(QSize)> remember);
