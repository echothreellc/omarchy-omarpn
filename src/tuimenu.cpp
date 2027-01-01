#include "tuimenu.h"
#include "tuiscreen.h"
#include "terminal.h"
#include "terminalinput.h"
#include <QRegularExpression>
#include <climits>

namespace Tui {
QString Binding::hint() const {
    return key.isEmpty() ? label : key + "  " + label;
}

QStringList storyHints(bool session, int width) {
    QStringList actions{"E  " + QObject::tr("Edit RPN"), "Esc  " + QObject::tr("Discard")};
    if (session) actions.prepend("Enter  " + QObject::tr("Accept"));
    // Prefer a shorter label over dropping the last shortcut at minimum width.
    const auto fits = [&] { return actions.join(" • ").simplified().size() <= width; };
    if (!fits()) actions[session ? 1 : 0] = "E  " + QObject::tr("Edit");
    if (session && !fits()) actions.first() = "Enter  " + QObject::tr("OK");
    if (!fits()) actions.last() = QObject::tr("Esc  Back");
    return actions;
}

static QList<Binding> bindings(bool report, bool activeOnly = false) {
    const auto prompt = QObject::tr("Prompt");
    const auto list = QObject::tr("Report");
    const auto context = report ? list : prompt;
    QList<Binding> common{
        {Action::Help, "F1", QObject::tr("Help"), context},
        {Action::Actions, "Ctrl+O", QObject::tr("Actions"), context},
        {Action::Shortcuts, {}, QObject::tr("Keyboard shortcuts"), context},
        {Action::Native, {}, QObject::tr("Native selection"), context},
        {Action::Redraw, "Ctrl+L", QObject::tr("Redraw"), context}
    };
    QList<Binding> navigation{
        {Action::Back, "Esc", QObject::tr("Back"), list},
        {Action::None, "Enter", QObject::tr("Close"), list},
        {Action::None, "↑ ↓ PgUp PgDn", QObject::tr("Scroll"), list}
    };
    QList<Binding> input{
        {Action::Panel, "F3", QObject::tr("Base"), prompt},
        {Action::Panel, "F4", QObject::tr("Angle"), prompt},
        {Action::Panel, "F5", QObject::tr("Units"), prompt},
        {Action::Panel, "F6", QObject::tr("Complex"), prompt},
        {Action::Panel, "F7", QObject::tr("Matrix"), prompt},
        {Action::Panel, "F8", QObject::tr("Statistics"), prompt},
        {Action::Inspect, "F11", QObject::tr("Stack Inspector"), prompt},
        {Action::Panel, "F12", QObject::tr("Settings"), prompt},
        {Action::Panel, "Alt+M", QObject::tr("Memory"), prompt},
        {Action::Run, "Enter", QObject::tr("Run"), prompt},
        {Action::Newline, "Shift+Enter", QObject::tr("Insert newline"), prompt},
        {Action::External, "Alt+E", QObject::tr("External editor"), prompt},
        {Action::Complete, "Tab", QObject::tr("Complete word"), prompt},
        {Action::Search, "Ctrl+R", QObject::tr("Search history backward"), prompt},
        {Action::Previous, "Ctrl+P / ↑", QObject::tr("Previous command"), prompt},
        {Action::Next, "Ctrl+N / ↓", QObject::tr("Next command"), prompt},
        {Action::None, "← → Home End", QObject::tr("Move cursor"), prompt},
        {Action::Clear, "Esc", QObject::tr("Clear"), prompt},
        {Action::Command, "undo", QObject::tr("Undo"), prompt, "undo"},
        {Action::Command, "redo", QObject::tr("Redo"), prompt, "redo"},
        {Action::UndoEdit, "Ctrl+_", QObject::tr("Undo edit"), prompt},
        {Action::RedoEdit, {}, QObject::tr("Redo edit"), prompt},
        {Action::WordLeft, "Ctrl+←", QObject::tr("Previous word"), prompt},
        {Action::WordRight, "Ctrl+→", QObject::tr("Next word"), prompt},
        {Action::None, "Shift+←/→", QObject::tr("Select text"), prompt},
        {Action::None, "Ctrl+W", QObject::tr("Cut word"), prompt},
        {Action::None, "Ctrl+U", QObject::tr("Cut to start"), prompt},
        {Action::None, "Ctrl+K", QObject::tr("Cut to end"), prompt},
        {Action::None, "Ctrl+Y", QObject::tr("Yank"), prompt},
        {Action::Command, "/ask", QObject::tr("Question"), prompt, "/ask"},
        {Action::Command, "stack", QObject::tr("Stack"), prompt, "stack"},
        {Action::Command, "status", QObject::tr("Status"), prompt, "status"},
        {Action::Panel, "Alt+P", QObject::tr("Programs"), prompt},
        {Action::Panel, "Alt+R", QObject::tr("Results"), prompt},
        {Action::None, "/results", QObject::tr("Results"), prompt},
        {Action::Panel, "Alt+S", QObject::tr("Sessions"), prompt},
        {Action::Panel, "Alt+H", QObject::tr("History"), prompt},
        {Action::None, "/history", QObject::tr("History"), prompt},
        {Action::Command, "regs", QObject::tr("Memory"), prompt, "regs"},
        {Action::Command, "vars", QObject::tr("Variables"), prompt, "vars"},
        {Action::ToggleMemory, {}, QObject::tr("Toggle memory pane"), prompt}
    };
    for (const auto &name : Terminal::entryModes.keys()) {
        const auto command = "/mode " + name;
        input.append({Action::Command, command, Terminal::modeDescription(name), prompt, command});
    }
    input.append({Action::Quit, "Ctrl+D", QObject::tr("Quit"), prompt});
    input.append({Action::None, "/quit", QObject::tr("Quit"), prompt});
    if (activeOnly) return common + (report ? navigation : input);
    common.append({Action::None, "Enter", QObject::tr("Duplicate X"), QObject::tr("Empty prompt")});
    common.append({Action::None, "Backspace", QObject::tr("Drop X"), QObject::tr("Empty prompt")});
    common.append({Action::None, {}, QObject::tr("Space  Inspect"), QObject::tr("Stack Inspector")});
    common.append({Action::None, "Home / End", QObject::tr("First / last item"), QObject::tr("Lists and reports")});
    common.append({Action::None, "Shift+Tab", QObject::tr("Previous tab"), QObject::tr("Panels")});
    const auto results = QObject::tr("Results");
    common.append({Action::None, "Ctrl+Y", QObject::tr("Copy value"), results});
    common.append({Action::None, "Alt+Y", QObject::tr("Copy") + " " + QObject::tr("Expression"), results});
    const auto programs = QObject::tr("Programs");
    common.append({Action::None, "Ctrl+T", QObject::tr("Debug"), programs});
    common.append({Action::None, "Ctrl+B", QObject::tr("Breakpoint"), programs});
    common.append({Action::None, "Tab", QObject::tr("Actions"), programs});
    common.append({Action::None, "R", QObject::tr("Run saved"), programs});
    common.append({Action::None, "E", QObject::tr("Edit"), programs});
    common.append({Action::None, "Ctrl+O", QObject::tr("Save"), programs});
    common.append({Action::None, "Ctrl+R", QObject::tr("Run copy"), programs});
    const auto debug = QObject::tr("Debug");
    common.append({Action::None, "S", QObject::tr("Step"), debug});
    common.append({Action::None, "N", QObject::tr("Over"), debug});
    common.append({Action::None, "O", QObject::tr("Out"), debug});
    common.append({Action::None, "C", QObject::tr("Continue"), debug});
    common.append({Action::None, "Esc", QObject::tr("Stop"), debug});
    common.append({Action::None, "B", QObject::tr("Breakpoint"), debug});
    common.append({Action::None, "Tab", QObject::tr("Inspect"), debug});
    common.append({Action::None, "Shift+Tab", QObject::tr("Previous view"), debug});
    const auto writer = QObject::tr("Matrix Writer");
    common.append({Action::None, "Enter", QObject::tr("Edit"), writer});
    common.append({Action::None, "Tab", QObject::tr("Next cell"), writer});
    common.append({Action::None, "Shift+Tab", QObject::tr("Previous cell"), writer});
    common.append({Action::None, "r / R", QObject::tr("+ Row") + " / " + QObject::tr("− Row"), writer});
    common.append({Action::None, "c / C", QObject::tr("+ Col") + " / " + QObject::tr("− Col"), writer});
    common.append({Action::None, "z", QObject::tr("Resize"), writer});
    common.append({Action::None, "Ctrl+O", QObject::tr("Save"), writer});
    common.append({Action::None, "Esc", QObject::tr("Cancel"), writer});
    const auto inspector = QObject::tr("Stack Inspector");
    const auto grid = QObject::tr("Array grid");
    common.append({Action::None, "Y", QObject::tr("Copy cell"), grid});
    common.append({Action::None, "A", QObject::tr("Copy matrix") + " / " + QObject::tr("Copy vector"), grid});
    common.append({Action::None, "T", QObject::tr("Copy as table"), grid});
    common.append({Action::None, "Enter", "pick", inspector});
    common.append({Action::None, "R", "roll", inspector});
    common.append({Action::None, "Y", QObject::tr("Copy value"), inspector});
    common.append({Action::None, "D", QObject::tr("Delete"), inspector});
    const Binding cancel{Action::None, "Esc / Ctrl+G", QObject::tr("Cancel"), QObject::tr("Program")};
    return common + (report ? navigation + input : input + navigation) + QList<Binding>{cancel};
}

QStringList hints(bool editing, bool report) {
    const auto all = bindings(report, true);
    QStringList labels;
    for (Action action : {report ? Action::Back : Action::Run,
                          editing ? Action::Clear : Action::Quit, Action::Help, Action::Actions}) {
        if (report && (action == Action::Clear || action == Action::Quit)) continue;
        for (const auto &item : all)
            if (item.action == action) labels << item.hint();
    }
    if (editing && !report)
        for (const auto &item : all)
            if (item.action == Action::Newline) labels << item.hint();
    return labels;
}

QString topicSummary(const Backend &engine, const QString &topic) {
    const auto entry = Terminal::paletteHelp(engine, topic);
    if (entry.note.isEmpty()) return entry.usage;
    static const QRegularExpression sentenceEnd(R"([.!?](?=\s))");
    const auto end = sentenceEnd.match(entry.note);
    return end.hasMatch() ? entry.note.left(end.capturedEnd()) : entry.note;
}

QStringList helpText(const Backend &engine, const QString &topic) {
    if (topic == "/session") {
        QString text;
        QTextStream out(&text);
        CliSessions::help(out);
        out.flush();
        return text.trimmed().split('\n');
    }
    const auto entry = Terminal::lookupHelp(engine, topic);
    if (entry.usage.isEmpty()) return {QObject::tr("Unknown help topic: %1").arg(topic)};
    QStringList lines{entry.usage};
    if (!entry.note.isEmpty()) lines << entry.note.split('\n');
    if (!entry.example.isEmpty()) lines << QObject::tr("Example") + "  " + entry.example;
    return lines;
}

QString Menu::title() const {
    if (page == Page::Actions) return QObject::tr("Actions");
    if (page == Page::Shortcuts) return QObject::tr("Keyboard shortcuts");
    return QObject::tr("Help");
}

void Menu::open(Page target, bool fromReport, bool hasDraft) {
    editing = hasDraft;
    page = target;
    report = fromReport;
    filter.clear();
    search();
}

void Menu::search() {
    items.clear();
    selected = 0;
    if (page == Page::Topic || page == Page::None) return;
    auto query = filter.trimmed();
    if (query.startsWith('^')) query.replace(0, 1, "Ctrl+");
    QList<Binding> prefixes, substrings;
    for (const auto &item : bindings(report, page == Page::Actions)) {
        if (page == Page::Actions && editing && item.command.startsWith("/mode ")) continue;
        if (page == Page::Actions && (item.action == Action::None || item.action == Action::Actions ||
            item.action == Action::Help))
            continue;
        if (query.isEmpty() || !item.key.compare(query, Qt::CaseInsensitive) ||
            !item.label.compare(query, Qt::CaseInsensitive))
            items.append(item);
        else if (item.key.startsWith(query, Qt::CaseInsensitive) || item.label.startsWith(query, Qt::CaseInsensitive))
            prefixes.append(item);
        else if ((item.hint() + "  " + item.context).contains(query, Qt::CaseInsensitive))
            substrings.append(item);
    }
    items += prefixes;
    items += substrings;
}

void Menu::navigate(Key key, int height) {
    if (key == Key::Home || key == Key::End) {
        // Reports clamp the offset after wrapping at the current terminal width.
        selected = key == Key::Home ? 0 : page == Page::Topic ? INT_MAX : qMax(0, int(items.size()) - 1);
        return;
    }
    const int step = key == Key::PageUp || key == Key::PageDown ? height : 1;
    const int delta = key == Key::Up || key == Key::PageUp ? -step : step;
    if (page == Page::Topic) selected = qMax(0, selected + delta);
    else selected = qBound(0, selected + delta, qMax(0, int(items.size()) - 1));
}
}
