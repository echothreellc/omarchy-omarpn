#pragma once

#include <QString>

namespace Terminal {
// Only decorate generated checklist rows. Keep the underlying text plain.
struct AskRowStyle {
    QChar mark;
    qsizetype command = -1;

    explicit AskRowStyle(const QString &line) {
        if (line.size() < 4 || !line.startsWith("  ") || line[3] != ' ') return;
        mark = line[2];
        if (mark != u'○' && mark != u'✗') return;
        command = line.indexOf(" /config ");
        if (command < 0) command = line.indexOf(" yay -S ");
        if (command >= 0) ++command;
    }
};
}
