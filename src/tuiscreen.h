#pragma once

#include "backend.h"
#include "tuimenu.h"
#include "tuieditor.h"
#include <QElapsedTimer>
#include <optional>

struct screen;

namespace Tui {
struct Search {
    Draft query;
    int index = -1;
    QString match;
};

struct Inspector {
    int level = 1;
    int bottom = 1;
    QString error;
    QString plain;
    bool expanded = false;
    int scroll = 0;
};

struct View {
    std::optional<Inspector> inspector;
    std::optional<Search> search;
    bool review = false;
    Menu menu;
    QStringList candidates;
    int candidate = 0;
    QString session, angle, base, wordSize, message;
    QStringList stack, memory, results;
    QString reportTitle;
    QStringList report, frozen;
    int mask = 0;
    int scroll = 0;
    bool hideMemory = false;
};

// The executable owns one terminal for its lifetime. All curses and signal
// handling stays here, including while the process is stopped by the shell.
class Screen {
public:
    Screen() = default;
    Screen(const Screen &) = delete;
    Screen &operator=(const Screen &) = delete;
    ~Screen();

    bool open(bool color, bool highlight);
    Event next(int timeout = 75);
    bool program(const Backend::ProgramDisplay &lcd, const QString &prompt,
                 const Draft *answer, bool overwrite);
    bool copyText(const QString &text);
    bool small() const;
    bool draw(View &view, const Draft &draft, const Backend &engine);
    int pageSize(Page page) const;
    int draftWidth() const;
    void repaint();
    bool runEditor(const QString &executable, const QStringList &arguments);
    bool ask(const QString &message, QString &answer);
    bool confirm(const QString &message);

private:
    QString clipboard;
    QElapsedTimer copied;
    screen *terminal = nullptr;
    bool highlightInput = false;
    bool pasteSupported = false;
    bool pasting = false;
    std::wstring pasted;
    bool resize();
    void pasteMode(bool enabled);
};
}
