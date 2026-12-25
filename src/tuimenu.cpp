#include "tuimenu.h"
#include "tuiscreen.h"
#include "terminal.h"

namespace Tui {
QString Binding::hint() const {
    return key.isEmpty() ? label : key + "  " + label;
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
        {Action::Inspect, "F11", QObject::tr("Stack Inspector"), prompt},
        {Action::Run, "Enter", QObject::tr("Run"), prompt},
        {Action::Newline, "Shift+Enter", QObject::tr("Insert newline"), prompt},
        {Action::External, "Ctrl+G", QObject::tr("External editor"), prompt},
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
        {Action::Command, "stack", QObject::tr("Stack"), prompt, "stack"},
        {Action::Command, "status", QObject::tr("Status"), prompt, "status"},
        {Action::Command, "/results", QObject::tr("Results"), prompt, "/results"},
        {Action::Command, "/history", QObject::tr("History"), prompt, "/history"},
        {Action::Command, "regs", QObject::tr("Memory"), prompt, "regs"},
        {Action::Command, "vars", QObject::tr("Variables"), prompt, "vars"},
        {Action::ToggleMemory, {}, QObject::tr("Toggle memory pane"), prompt},
        {Action::Quit, "Ctrl+D", QObject::tr("Quit"), prompt},
        {Action::None, "/quit", QObject::tr("Quit"), prompt}
    };
    if (activeOnly) return common + (report ? navigation : input);
    common.append({Action::None, "Enter", QObject::tr("Duplicate X"), QObject::tr("Empty prompt")});
    common.append({Action::None, "Backspace", QObject::tr("Drop X"), QObject::tr("Empty prompt")});
    common.append({Action::None, {}, QObject::tr("Space  Inspect"), QObject::tr("Stack Inspector")});
    const auto inspector = QObject::tr("Stack Inspector");
    const auto grid = QObject::tr("Array grid");
    common.append({Action::None, "Y", QObject::tr("Copy cell"), grid});
    common.append({Action::None, "A", QObject::tr("Copy matrix") + " / " + QObject::tr("Copy vector"), grid});
    common.append({Action::None, "T", QObject::tr("Copy as table"), grid});
    common.append({Action::None, "Enter", "pick", inspector});
    common.append({Action::None, "R", "roll", inspector});
    common.append({Action::None, "Y", QObject::tr("Copy value"), inspector});
    common.append({Action::None, "D", QObject::tr("Delete"), inspector});
    const Binding cancel{Action::None, "Ctrl+G", QObject::tr("Cancel"), QObject::tr("Program")};
    return common + (report ? navigation + input : input + navigation) + QList<Binding>{cancel};
}

QStringList hints(bool editing, bool report) {
    const auto all = bindings(report, true);
    QStringList labels;
    for (Action action : {report ? Action::Back : Action::Run,
                          editing ? Action::Clear : Action::Quit, Action::Help, Action::Actions, Action::Redraw}) {
        if (report && (action == Action::Clear || action == Action::Quit)) continue;
        for (const auto &item : all)
            if (item.action == action) labels << item.hint();
    }
    if (editing && !report) labels.insert(2, "Ctrl+O  " + QObject::tr("Insert newline"));
    return labels;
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
    if (!entry.note.isEmpty()) lines << entry.note;
    if (!entry.example.isEmpty()) lines << QObject::tr("Example") + "  " + entry.example;
    return lines;
}

QString Menu::title() const {
    if (page == Page::Actions) return QObject::tr("Actions");
    if (page == Page::Shortcuts) return QObject::tr("Keyboard shortcuts");
    return QObject::tr("Help");
}

void Menu::open(Page target, bool fromReport) {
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
    for (const auto &item : bindings(report, page == Page::Actions)) {
        if (page == Page::Actions && (item.action == Action::None || item.action == Action::Actions ||
            item.action == Action::Help))
            continue;
        if ((item.hint() + "  " + item.context).contains(query, Qt::CaseInsensitive)) items.append(item);
    }
}

void Menu::navigate(Key key, int height) {
    const int step = key == Key::PageUp || key == Key::PageDown ? height : 1;
    const int delta = key == Key::Up || key == Key::PageUp ? -step : step;
    if (page == Page::Topic) selected = qMax(0, selected + delta);
    else selected = qBound(0, selected + delta, qMax(0, int(items.size()) - 1));
}
}
