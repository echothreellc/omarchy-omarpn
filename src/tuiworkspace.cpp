#include "tuiworkspace.h"
#include "terminalinput.h"
#include <cwchar>

namespace Tui {
void Draft::set(const QString &line) {
    text = line.toStdWString();
    for (auto &c : text)
        if (!c || wcwidth(c) < 0) c = L' ';
    cursor = text.size();
}

void Draft::edit(Event event, bool overwrite) {
    switch (event.key) {
    case Key::Text:
        if (overwrite && cursor < text.size()) text[cursor++] = event.character;
        else text.insert(cursor++, 1, event.character);
        break;
    case Key::Left: if (cursor) --cursor; break;
    case Key::Right: if (cursor < text.size()) ++cursor; break;
    case Key::Home: cursor = 0; break;
    case Key::End: cursor = text.size(); break;
    case Key::Backspace: if (cursor) text.erase(--cursor, 1); break;
    case Key::Delete: if (cursor < text.size()) text.erase(cursor, 1); break;
    case Key::Cancel: *this = {}; break;
    default: break;
    }
}

Workspace::Workspace(Backend &engine, Terminal::Workspace &commands, bool full, bool fresh)
    : engine(engine), commands(commands), full(full), fresh(fresh) {
    refresh();
}

void Workspace::refresh() {
    const auto name = commands.sessions.name();
    view.session = fresh ? QObject::tr("(fresh)") : name.isEmpty() ? QObject::tr("(unnamed)") : name;
    const auto display = engine.display();
    view.stack = engine.rows(full);
    view.frozen = engine.programDisplay().visibleLines();
    view.mask = engine.programDisplay().mask;
    view.modes = QString("%1  %2  [%3]").arg(engine.angleUnit(), display.value("base").toString())
                                         .arg(view.stack.size());
    view.wordSize = display.value("wordSize").toString() + " bit";
    view.memory = engine.memory(full);
    view.results.clear();
    const auto results = engine.results(full);
    for (auto i = qMax<qsizetype>(0, results.size() - 8); i < results.size(); ++i)
        view.results.append(results[i].expression + "  →  " + results[i].value);
}

void Workspace::recall(int step) {
    const auto &lines = commands.sessions.history().lines;
    if (historyIndex < 0) {
        if (step > 0 || lines.isEmpty()) return;
        saved = draft;
        historyIndex = lines.size();
    }
    historyIndex = qMax(0, historyIndex + step);
    if (historyIndex == lines.size()) {
        draft = saved;
        historyIndex = -1;
    } else draft.set(QString::fromUtf8(lines[historyIndex]));
}

QString Workspace::submission() {
    auto line = QString::fromStdWString(draft.text).trimmed();
    draft = {};
    historyIndex = -1;
    if (line.isEmpty()) return {};
    if (!pending.isEmpty()) {
        if (line == ":cancel") { pending.clear(); return {}; }
        if (line == ":back") { draft.set(pending.takeLast()); return {}; }
        if (line == ":show") { view.report = pending; return {}; }
    } else {
        const auto first = line.simplified().section(' ', 0, 0);
        if (line.startsWith(':') || line.startsWith('!') || first == "help" ||
            first == "results" || first == "history") return line;
    }
    const bool extend = line.endsWith('\\');
    pending.append(extend ? line.chopped(1).trimmed() : line);
    if (extend) return {};
    line = pending.join(' ').trimmed();
    if (Terminal::incomplete(line)) return {};
    pending.clear();
    return line;
}

void Workspace::present(const Terminal::Reply &reply, QTextStream &output) {
    const auto &result = reply.evaluation;
    if (!result.ok()) {
        if (!result.path.isEmpty()) {
            output << result.path;
            if (result.line) output << ':' << result.line;
            output << ": ";
        }
        if (!result.token.isEmpty()) output << result.token << ": ";
        output << result.error;
        if (result.path.isEmpty() && !result.completed.isEmpty())
            output << "  " << QObject::tr("Completed: %1").arg(result.completed);
        return;
    }
    using Terminal::Action;
    if (reply.action == Action::Help) {
        if (reply.topic.isEmpty()) view.menu.open(Page::Shortcuts, false);
        else view.report = helpText(engine, reply.topic);
    } else if (reply.action == Action::Results) {
        for (const auto &row : reply.results)
            view.report << QString("%1  %2  →  %3").arg(row.number).arg(row.expression, row.value);
        if (view.report.isEmpty()) output << QObject::tr("No matching results");
    } else if (reply.action == Action::History) {
        const auto &history = commands.sessions.history();
        for (int i = reply.historyStart; i < history.lines.size(); ++i)
            view.report << QString::number(history.first + i) + "  " + QString::fromUtf8(history.lines[i]);
    } else if (result.report == "stack") {
        const auto rows = engine.rows(reply.stored);
        if (rows.isEmpty()) output << QObject::tr("Empty stack");
        for (int level = rows.size(); level >= 1; --level) {
            if (reply.level && reply.level != level) continue;
            const auto label = level == 1 ? "X 1" : level == 2 ? "Y 2" : QString::number(level);
            view.report << label + "  " + rows[rows.size() - level];
        }
    } else if (result.report == "regs") {
        const auto regs = engine.memory(reply.stored);
        for (int i = 0; i < regs.size(); ++i) view.report << QString("ABCDEF").mid(i, 1) + " = " + regs[i];
    } else if (result.report == "vars") {
        const auto vars = engine.variables(reply.stored);
        view.report << QObject::tr("Variables");
        for (auto it = vars.cbegin(); it != vars.cend(); ++it)
            view.report << it.key() + " = " + it.value().toString();
    } else if (result.report == "status") {
        const auto display = engine.display();
        view.report = {view.modes + "  " + view.wordSize,
                       QObject::tr("Significant digits") + " = " + engine.options().value("significant").toString(),
                       QObject::tr("Observations") + " = " + display.value("observations").toString(),
                       QObject::tr("Fit model") + " = " + display.value("fitModel").toString()};
    }
}

void Workspace::help() {
    auto &menu = view.menu;
    menu.topic.clear();
    if (view.report.isEmpty()) {
        const auto line = QString::fromStdWString(draft.text);
        const auto cursor = QString::fromWCharArray(draft.text.data(), draft.cursor).size();
        for (auto span : Terminal::classify(engine, line)) {
            if (cursor < span.start || cursor > span.start + span.length) continue;
            const auto token = line.mid(span.start, span.length);
            if (token == ":session" || !Terminal::lookupHelp(engine, token).usage.isEmpty()) {
                menu.topic = helpText(engine, token);
                break;
            }
        }
    }
    menu.open(menu.topic.isEmpty() ? Page::Shortcuts : Page::Topic, !view.report.isEmpty());
}

Binding Workspace::browse(Event event, int height) {
    auto &menu = view.menu;
    const auto key = event.key;
    if (key == Key::Escape || key == Key::Cancel || key == Key::Quit) {
        if (menu.filter.isEmpty()) menu = {};
        else { menu.filter.clear(); menu.search(); }
    } else if (key == Key::Tab || key == Key::Help || key == Key::Actions) {
        const bool actions = key == Key::Actions || (key == Key::Tab && menu.page == Page::Shortcuts);
        menu.open(actions ? Page::Actions : Page::Shortcuts, menu.report);
    } else if (key == Key::Up || key == Key::Down || key == Key::PageUp || key == Key::PageDown) {
        menu.navigate(key, height);
    } else if (key == Key::Enter && menu.page == Page::Actions && !menu.items.isEmpty()) {
        const auto item = menu.items[menu.selected];
        menu = {};
        return item;
    } else if (menu.page != Page::Topic && (key == Key::Text || key == Key::Backspace)) {
        if (key == Key::Text) menu.filter += QString::fromWCharArray(&event.character, 1);
        else if (!menu.filter.isEmpty()) menu.filter.chop(menu.filter.back().isLowSurrogate() ? 2 : 1);
        menu.search();
    }
    return {};
}

bool Workspace::input(Event event, Screen &screen, QTextStream &output, QString &messages) {
    const int pageSize = screen.pageSize();
    auto key = event.key;
    QString line;
    const bool editing = !pending.isEmpty() || !draft.text.empty();
    if (view.menu.page != Page::None) {
        const auto item = browse(event, pageSize);
        switch (item.action) {
        case Action::Shortcuts: view.menu.open(Page::Shortcuts, !view.report.isEmpty()); return true;
        case Action::Redraw: screen.repaint(); return true;
        case Action::ToggleMemory: view.hideMemory = !view.hideMemory; return true;
        case Action::Previous: key = Key::Up; break;
        case Action::Next: key = Key::Down; break;
        case Action::Run: key = Key::Enter; break;
        case Action::Clear:
        case Action::Back: key = Key::Escape; break;
        case Action::Quit: return editing && !screen.confirm(QObject::tr("Discard draft? [y/N]"));
        case Action::Command: line = item.command; key = Key::Enter; break;
        default: return true;
        }
    } else if (key == Key::Help) {
        help();
        return true;
    } else if (key == Key::Actions) {
        view.menu.open(Page::Actions, !view.report.isEmpty());
        return true;
    }
    if (!view.report.isEmpty()) {
        if (key == Key::Escape || key == Key::Cancel || key == Key::Enter) {
            view.report.clear();
            view.scroll = 0;
        } else if (key == Key::Up || key == Key::PageUp)
            view.scroll = qMax(0, view.scroll - (key == Key::Up ? 1 : pageSize));
        else if (key == Key::Down || key == Key::PageDown)
            view.scroll += key == Key::Down ? 1 : pageSize;
        return true;
    }
    if (key == Key::Quit) return editing;
    if (key == Key::Escape) {
        if (editing && !screen.confirm(QObject::tr("Discard draft? [y/N]"))) return true;
        key = Key::Cancel;
    }
    if (key == Key::Up || key == Key::Down) recall(key == Key::Up ? -1 : 1);
    else if (key == Key::Cancel) {
        pending.clear();
        historyIndex = -1;
        draft = {};
        view.continuation = 0;
        view.message.clear();
    } else if (key == Key::Enter) {
        if (line.isEmpty()) line = submission();
        view.continuation = pending.isEmpty() ? 0 : pending.size() + 1;
        if (line.isEmpty()) return true;
        output.seek(0);
        messages.clear();
        const auto reply = commands.submit(line);
        if (reply.action == Terminal::Action::Quit) return false;
        refresh();
        if (!reply.evaluation.ok()) view.frozen.clear();
        present(reply, output);
        output.flush();
        view.message = messages.simplified();
        if (messages.trimmed().contains('\n')) {
            view.report = messages.trimmed().split('\n');
            view.message.clear();
        }
    } else draft.edit(event);
    return true;
}
}
