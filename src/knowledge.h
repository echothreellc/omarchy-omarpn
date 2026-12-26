#pragma once
#include "clihelp.h"

namespace Terminal {
struct Config;
namespace Knowledge {
inline constexpr int revision = 1;
struct Selection {
    QString mode, reason;
    QStringList ids, hints;
    int estimate = 0;
    void dropLast();
};
Selection select(const QString &question, const Config &config);
QStringList topics();
CommandHelp help(const QString &topic);
}
}
