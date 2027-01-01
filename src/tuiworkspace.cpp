#include "tuiworkspace.h"
#include <QRegularExpression>
#include <QScopeGuard>
#include <climits>
#include <cwctype>

namespace Tui {
Workspace::Workspace(Backend &engine, Terminal::Workspace &commands, bool full, bool fresh, const Terminal::Config &config, Program &program)
    : program(program), engine(engine), commands(commands), full(full), fresh(fresh), config(config) {
    refresh();
}

void Workspace::refresh() {
    const auto name = commands.sessions.name();
    view.session = fresh ? QObject::tr("(fresh)") : name.isEmpty() ? QObject::tr("(unnamed)") : name;
    const auto display = engine.display();
    view.stack = engine.rows(full);
    view.frozen = engine.programDisplay().visibleLines();
    view.mask = engine.programDisplay().mask;
    view.notation = draft.recalled.value_or(commands.mode);
    const auto angle = view.notation == Terminal::Mode::Functional ? "RAD" : engine.angleUnit();
    view.angle = Terminal::entryModes.key(view.notation).toUpper() + " " + angle;
    view.base = display.value("base").toString();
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
    } else {
        draft.set(QString::fromUtf8(lines[historyIndex]));
        draft.recalled = commands.historyMode(historyIndex, commands.mode);
    }
}

QString Workspace::submission() {
    historyIndex = -1;
    auto lines = QString::fromStdWString(draft.text).split('\n');
    const auto last = lines.last().trimmed();
    if (lines.size() > 1 && (last == "/show" || last == "/back" || last == "/cancel")) {
        lines.removeLast();
        if (last == "/show") {
            view.reportScheme.clear();
            view.reportTitle = QObject::tr("Prompt");
            view.report = lines;
        }
        if (last == "/cancel") draft.set({});
        else {
            const size_t start = draft.text.rfind(L'\n') + (last == "/show" ? 1 : 0);
            draft.replace(start, draft.text.size(), {});
        }
        return {};
    }
    const bool extend = last.endsWith('\\');
    for (auto &line : lines) {
        line = line.trimmed();
        if (line.endsWith('\\')) line = line.chopped(1).trimmed();
    }
    const auto line = lines.join(' ').trimmed();
    if (!Terminal::isSlashCommand(line) && !line.startsWith('!') &&
        (extend || (view.notation == Terminal::Mode::Rpn && Terminal::incomplete(line)))) {
        draft.edit({Key::Newline});
        return {};
    }
    draft.set({});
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
        view.reportTitle = QObject::tr("Help");
        if (reply.topic.isEmpty()) view.menu.open(Page::Shortcuts, false);
        else view.report = helpText(engine, reply.topic);
    } else if (reply.action == Action::Results) {
        view.reportTitle = QObject::tr("Results");
        for (const auto &row : reply.results)
            view.report << QString("%1  %2  →  %3").arg(row.number).arg(row.expression, row.value);
        if (view.report.isEmpty()) output << QObject::tr("No matching results");
    } else if (reply.action == Action::History) {
        view.reportTitle = QObject::tr("History");
        const auto &history = commands.sessions.history();
        for (int i = reply.historyStart; i < history.lines.size(); ++i)
            view.report << QString::number(history.first + i) + "  " + QString::fromUtf8(history.lines[i]);
    } else if (result.report == "stack") {
        view.reportTitle = QObject::tr("Stack");
        const auto rows = engine.rows(reply.stored);
        if (rows.isEmpty()) output << QObject::tr("Empty stack");
        for (int level = rows.size(); level >= 1; --level) {
            if (reply.level && reply.level != level) continue;
            const auto label = level == 1 ? "X 1" : level == 2 ? "Y 2" : QString::number(level);
            view.report << label + "  " + rows[rows.size() - level];
        }
    } else if (result.report == "regs") {
        view.reportTitle = QObject::tr("Memory");
        const auto regs = engine.memory(reply.stored);
        for (int i = 0; i < regs.size(); ++i) view.report << QString("ABCDEF").mid(i, 1) + " = " + regs[i];
    } else if (result.report == "vars") {
        view.reportTitle = QObject::tr("Variables");
        const auto vars = engine.variables(reply.stored);
        if (vars.isEmpty()) view.report << QObject::tr("No matches");
        for (auto it = vars.cbegin(); it != vars.cend(); ++it)
            view.report << it.key() + " = " + it.value().toString();
    } else if (result.report == "status") {
        view.reportTitle = QObject::tr("Status");
        const auto display = engine.display();
        view.report = {QString("%1  %2  [%3]  %4").arg(view.angle, view.base).arg(view.stack.size()).arg(view.wordSize),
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
        for (auto span : Terminal::classify(engine, line, view.notation)) {
            if (cursor < span.start || cursor > span.start + span.length) continue;
            const auto token = line.mid(span.start, span.length);
            if (token == "/session" || !Terminal::lookupHelp(engine, token).usage.isEmpty()) {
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
    } else if (key == Key::Tab || key == Key::BackTab || key == Key::Help || key == Key::Actions) {
        const bool actions = key == Key::Actions ||
            ((key == Key::Tab || key == Key::BackTab) && menu.page == Page::Shortcuts);
        menu.open(actions ? Page::Actions : Page::Shortcuts, menu.report, !draft.text.empty());
    } else if (key == Key::Up || key == Key::Down || key == Key::PageUp || key == Key::PageDown ||
               key == Key::Home || key == Key::End) {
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

void Workspace::search(Event event) {
    // The editor remains untouched until the user explicitly accepts a match.
    const auto key = event.key;
    if (key == Key::Escape || key == Key::Cancel || key == Key::Quit || key == Key::Interrupt) {
        view.search.reset();
        return;
    }
    const auto &lines = commands.sessions.history().lines;
    const bool initial = !view.search;
    if (initial) view.search.emplace();
    auto &state = *view.search;
    if (key == Key::Enter) {
        if (state.index < 0) return;
        draft.replace(0, draft.text.size(), state.match.toStdWString());
        draft.recalled = commands.historyMode(state.index, commands.mode);
        view.search.reset();
        view.review = true;
        historyIndex = -1;
        return;
    }
    const bool newer = key == Key::Down || key == Key::Next;
    const bool browsing = newer || key == Key::Search || key == Key::Up || key == Key::Previous;
    if (!browsing) {
        if (key == Key::Paste)
            for (auto &c : event.paste) if (c == L'\n') c = L' ';
        const auto old = state.query.text;
        state.query.edit(event);
        if (state.query.text == old) return;
    }
    const auto query = QString::fromStdWString(state.query.text);
    const int step = newer ? 1 : -1;
    const bool advance = !initial && browsing && state.index >= 0;
    const int start = advance ? state.index + step : int(lines.size()) - 1;
    for (int i = start; i >= 0 && i < lines.size(); i += step) {
        const auto line = QString::fromUtf8(lines[i]);
        if (!line.contains(query, Qt::CaseInsensitive)) continue;
        state.index = i;
        state.match = line;
        state.label = commands.sessions.history().label(i);
        return;
    }
    if (!advance) {
        state.index = -1;
        state.match.clear();
    }
}

bool Workspace::paletteReady() {
    if (view.panel.id == "Alt+S" && browserRefresh.elapsed() >= 1000) {
        sessionPreview(true);
        return true;
    }
    if (!paletteDelay.isValid() || paletteDelay.elapsed() < 500) return false;
    paletteDelay.invalidate();
    updatePalette(true);
    return view.palette || !view.message.isEmpty();
}

static View::Palette argumentPalette(const QString &line, bool fresh) {
    const auto space = line.lastIndexOf(' ');
    if (space < 0) return View::NoPalette;
    const auto before = line.left(space).simplified();
    const auto command = before.section(' ', 0, 0);
    if (before == "/llm" || before == "/llm capabilities" || before == "/llm inspect" || before == "/llm retrieval") return View::ModelCommands;
    if (before == "/config") return View::ConfigCommands;
    if (before == "/config get" || before == "/config unset") return View::ConfigKeys;
    if (before == "/config set") return View::ConfigSet;
    if (before.startsWith("/config set ") && before.count(' ') == 2) {
        const auto name = before.section(' ', 2);
        if (!Terminal::Config::registry().value(name).values().isEmpty() || (!fresh && name == "default_session"))
            return View::ConfigValues;
    }
    if (command == "/help") return View::HelpTopics;
    if (Terminal::fileArgument(line) >= 0) return View::Files;
    if (before == "/import" || before == "/export" || before == "/export object") return View::Transfer;
    if (before == "/full" && (space + 1 == line.size() || !line.at(space + 1).isDigit()))
        return View::FullTargets;
    if (before == "/mode") return View::EntryModes;
    if (before == "/session") return View::SessionCommands;
    if (!fresh && (before == "/session use" || before == "/session delete")) return View::Sessions;
    return View::NoPalette;
}

void Workspace::updatePalette(bool immediate) {
    if (draft.cursor != draft.text.size()) return;
    const auto start = draft.text.rfind(L'\n') + 1;
    const auto slash = draft.text.find_first_not_of(L" \t", start);
    if (slash == draft.text.npos || draft.text[slash] != L'/') return;
    const auto space = draft.text.find_first_of(L" \t", slash);
    const bool arguments = space != draft.text.npos;
    if (arguments && (start || !argumentPalette(QString::fromStdWString(draft.text), fresh))) return;
    if (!immediate) {
        paletteDelay.start();
        return;
    }
    if (arguments) {
        complete();
        return;
    }
    const auto prefix = QString::fromStdWString(draft.text.substr(slash));
    if (prefix == "/") view.candidates.append("/");
    view.candidates += Terminal::commandMatches(engine, prefix, start != 0);
    if (view.candidates.isEmpty()) return;
    view.palette = View::Commands;
    view.submitPalette = view.candidates.first() == prefix;
    view.candidate = 0;
    prefixStart = slash;
    prefixEnd = draft.cursor;
}

void Workspace::complete() {
    const auto left = QString::fromWCharArray(draft.text.data(), draft.cursor);
    const auto current = left.section('\n', -1);
    const bool continuing = current.size() != left.size();
    // Keep enclosing input-list flags visible across lines. A continuation
    // command, however, starts at the beginning of its physical line.
    auto context = current.trimmed().startsWith('/') ? current : left;
    context.replace('\n', ' ');
    const auto palette = continuing ? View::NoPalette : argumentPalette(context, fresh);
    const auto result = Terminal::completeInteractive(engine, context, continuing, fresh, view.notation);
    if (result.candidates.isEmpty()) {
        view.message = QObject::tr("No matches");
        return;
    }
    view.message.clear();
    prefixStart = draft.cursor - context.mid(result.start, result.length).toStdWString().size();
    prefixEnd = draft.cursor;
    if (result.files) {
        const auto end = draft.text.find_first_of(L"/\n", draft.cursor);
        prefixEnd = end == draft.text.npos ? draft.text.size() : end;
        view.palette = View::Files;
    } else {
        view.palette = palette;
        if (palette == View::HelpTopics) prefixEnd = draft.text.size();
    }
    if (view.palette) {
        view.submitPalette = result.candidates.first() == context.mid(result.start) && draft.cursor == draft.text.size();
    }
    const bool expression = view.notation != Terminal::Mode::Rpn && !context.trimmed().startsWith('/');
    while (expression && prefixEnd < draft.text.size() &&
           (iswalnum(draft.text[prefixEnd]) || draft.text[prefixEnd] == L'_')) ++prefixEnd;
    while (!expression && !result.files && prefixEnd < draft.text.size() && !iswspace(draft.text[prefixEnd]) &&
           draft.text[prefixEnd] != L'{' && draft.text[prefixEnd] != L'}') ++prefixEnd;
    view.candidates = result.candidates;
    view.candidate = 0;
    if (!view.palette && view.candidates.size() == 1) acceptCompletion();
}

void Workspace::acceptCompletion() {
    auto word = view.candidates[view.candidate].toStdWString();
    const auto before = QString::fromStdWString(draft.text.substr(0, prefixStart)).section('\n', -1);
    if (!word.empty() && prefixEnd < draft.text.size() && (word.back() == L'[' || word.back() == L'(') &&
        draft.text[prefixEnd] == word.back()) ++prefixEnd;
    const bool takesArgument = view.palette != View::Files &&
        Terminal::completionNeedsSpace(before + view.candidates[view.candidate]);
    if (takesArgument && (prefixEnd == draft.text.size() || !iswspace(draft.text[prefixEnd])))
        word += L' ';
    const bool nextDirectory = view.palette == View::Files && word.back() == L'/';
    if (view.palette == View::Files && nextDirectory && prefixEnd < draft.text.size() && draft.text[prefixEnd] == L'/')
        ++prefixEnd;
    draft.replace(prefixStart, prefixEnd, word);
    const bool follow = nextDirectory || (view.palette && takesArgument);
    view.palette = View::NoPalette;
    if (follow) updatePalette(false);
    view.candidates.clear();
}

void Workspace::finishEdit(QTextStream &output, QString &messages) {
    engine.resetProgramDisplay();
    refresh();
    output.seek(0);
    messages.clear();
    commands.sessions.persist();
    output.flush();
    view.message = messages.simplified();
}

void Workspace::gridInput(Event event, Screen &screen, QTextStream &output, QString &messages) {
    auto &g = *view.grid;
    const auto key = event.key;
    g.error.clear();
    if (key == Key::Escape || key == Key::Cancel || key == Key::Quit) {
        if (g.editor) g.editor.reset();
        else view.grid.reset();
        return;
    }
    if (g.editor) {
        if (key != Key::Enter && key != Key::Tab && key != Key::BackTab && key != Key::Actions) {
            if (key == Key::Paste && event.paste.find_first_of(L"\n\t") != std::wstring::npos) {
                g.error = QObject::tr("Finish editing the cell before pasting rows");
                return;
            }
            if (key != Key::Newline) g.editor->edit(event);
            return;
        }
        if (!g.store(QString::fromStdWString(g.editor->text))) {
            g.error = QObject::tr("Invalid cell (%1, %2)").arg(g.row + 1).arg(g.column + 1);
            return;
        }
        g.editor.reset();
        if (key == Key::Enter) return;
    }
    switch (key) {
    case Key::Paste: g.error = g.paste(QString::fromStdWString(event.paste)); break;
    case Key::Enter: g.editor.emplace().set(g.cell()); break;
    case Key::Text: {
        const auto ch = event.character;
        bool ok = true;
        if (ch == 'r' || ch == 'R' || ch == 'c' || ch == 'C') {
            ok = g.change(ch == 'r' || ch == 'R', ch == 'r' || ch == 'c');
        } else if (ch == 'z') {
            QString size;
            if (!screen.ask(g.vector ? QObject::tr("Columns") : QObject::tr("Rows × columns"), size)) return;
            static const QRegularExpression shape(R"(^([0-9]+)(?:\s*[xX×]\s*|\s+)([0-9]+)$)");
            const auto match = shape.match(size);
            ok = g.vector ? g.resize(1, size.toInt()) :
                 match.hasMatch() && g.resize(match.captured(1).toInt(), match.captured(2).toInt());
        } else g.editor.emplace().edit(event);
        if (!ok) g.error = QObject::tr("Invalid array dimensions");
        break;
    }
    case Key::Left: g.move(0, -1); break;
    case Key::Right: g.move(0, 1); break;
    case Key::Up: g.move(-1, 0); break;
    case Key::Down: g.move(1, 0); break;
    case Key::PageUp: g.move(-screen.panelHeight(), 0); break;
    case Key::PageDown: g.move(screen.panelHeight(), 0); break;
    case Key::Tab: g.advance(1); break;
    case Key::BackTab: g.advance(-1); break;
    case Key::Actions:
        engine.press(g.destination, g.literal());
        if (!engine.error().isEmpty()) {
            g.error = engine.error();
            return;
        }
        view.grid.reset();
        finishEdit(output, messages);
        break;
    default: break;
    }
}

bool Workspace::input(Event event, Screen &screen, QTextStream &output, QString &messages) {
    const auto syncNotation = qScopeGuard([&] {
        if (view.notation != draft.recalled.value_or(commands.mode)) refresh();
    });
    if (event.key == Key::WheelUp || event.key == Key::WheelDown) {
        if (view.grid || (view.source && view.source->test.isEmpty()) ||
            (!view.source && !view.inspector && view.menu.page == Page::None &&
             view.panel.id.isEmpty() && view.report.isEmpty())) return true;
        const bool up = event.key == Key::WheelUp;
        if (view.inspector && !view.inspector->array.isEmpty())
            event.key = up ? Key::PageUp : Key::PageDown;
        else event.key = up ? Key::Up : Key::Down;
    }
    const bool filtering = view.palette && (view.palette == View::Files || view.palette == View::HelpTopics ||
                                            event.key != Key::Text || event.character != L' ');
    const bool pending = paletteDelay.isValid();
    paletteDelay.invalidate();
    const bool browsing = view.inspector && !view.inspector->expanded && view.inspector->plain.isEmpty();
    const int pageSize = browsing ? screen.stackPageSize() : screen.pageSize(view.menu.page);
    auto key = event.key;
    QString line;
    const bool editing = !draft.text.empty();
    auto scroll = [&](int &offset) {
        if (key == Key::Home) offset = 0;
        else if (key == Key::End) offset = INT_MAX;
        else if (key == Key::Up || key == Key::PageUp)
            offset = qMax(0, offset - (key == Key::Up ? 1 : pageSize));
        else if (key == Key::Down || key == Key::PageDown)
            offset += key == Key::Down ? 1 : pageSize;
    };
    if (view.grid) {
        gridInput(event, screen, output, messages);
        return true;
    }
    if (view.source) {
        sourceInput(event, screen, output, messages);
        return true;
    }
    if (!view.inspector && !view.panel.id.isEmpty()) {
        panelInput(event, screen, output, messages);
        return true;
    }
    if (view.inspector) {
        auto &selection = *view.inspector;
        const bool result = !selection.result.isEmpty();
        const int depth = result || !selection.plain.isEmpty() ? 1 : view.stack.size();
        if (key == Key::Escape || key == Key::Cancel || key == Key::Quit || key == Key::Inspect) {
            // Browser copy can open selectable text directly, without an underlying inspector.
            if (!selection.plain.isEmpty() && (!view.panel.isBrowser() || result)) {
                selection.plain.clear();
                selection.scroll = 0;
                return true;
            }
            if (!result && key == Key::Escape && !selection.array.isEmpty()) {
                selection.expanded = false;
                selection.array.clear();
                selection.scroll = 0;
                return true;
            }
            view.inspector.reset();
            return true;
        }
        if (!depth) return true;
        const auto ch = key == Key::Text ? std::towlower(event.character) : 0;
        if (selection.plain.isEmpty() && (ch == L'y' || (!selection.array.isEmpty() && (ch == L'a' || ch == L't')))) {
            const auto &array = selection.array;
            const auto text = array.isEmpty() ? (result ? selection.result : engine.inspectLevel(selection.level)).value("literal").toString()
                            : ch == L'y' ? selection.cell().value("literal").toString()
                            : array.value(ch == L't' ? "table" : "literal").toString();
            if (!screen.copyText(text)) {
                screen.nativeSelection();
                selection.plain = text;
                selection.scroll = 0;
            }
            return true;
        }
        if (selection.plain.isEmpty() && !selection.array.isEmpty()) {
            const auto &array = selection.array;
            // The detail pane may be only two lines high, even on a full grid.
            if (key == Key::PageUp) selection.scroll = qMax(0, selection.scroll - 1);
            else if (key == Key::PageDown) ++selection.scroll;
            else if (key == Key::Text && event.character == L' ') {
                if (result) { view.inspector.reset(); return true; }
                selection.expanded = false;
                selection.array.clear();
            } else {
                const int dr = (key == Key::Down) - (key == Key::Up);
                const int dc = (key == Key::Right) - (key == Key::Left);
                if (!dr && !dc) return true;
                selection.row = qBound(0, selection.row + dr, array.value("rows").toInt() - 1);
                selection.column = qBound(0, selection.column + dc, array.value("columns").toInt() - 1);
                selection.scroll = 0;
            }
            return true;
        }
        if ((!selection.plain.isEmpty() || selection.expanded) &&
            (key == Key::Home || key == Key::End || key == Key::Up || key == Key::Down ||
             key == Key::PageUp || key == Key::PageDown)) {
            scroll(selection.scroll);
            return true;
        }
        if (result || !selection.plain.isEmpty()) return true;
        selection.error.clear();
        if (key == Key::Text && event.character == L' ') {
            selection.expanded = !selection.expanded;
            if (selection.expanded) {
                const auto fields = engine.inspectLevel(selection.level);
                if (fields.contains("cells")) {
                    selection.array = fields;
                    selection.row = selection.column = selection.firstRow = selection.firstColumn = 0;
                }
            }
            selection.scroll = 0;
            return true;
        }
        if (key == Key::Enter || ch == L'r' || ch == L'd') {
            if (ch == L'd' && !screen.confirm(QObject::tr("Delete level %1?").arg(selection.level)))
                return true;
            using Action = Backend::StackAction;
            const auto action = ch == L'd' ? Action::Delete : ch == L'r' ? Action::Roll : Action::Pick;
            if (!engine.changeLevel(action, selection.level)) {
                selection.error = engine.error();
                return true;
            }
            view.inspector.reset();
            finishEdit(output, messages);
            return true;
        }
        if (selection.expanded) return true;
        if (key == Key::Home) selection.level = depth;
        if (key == Key::End) selection.level = 1;
        if (key == Key::Up || key == Key::PageUp)
            selection.level = qMin(depth, selection.level + (key == Key::Up ? 1 : pageSize));
        if (key == Key::Down || key == Key::PageDown)
            selection.level = qMax(1, selection.level - (key == Key::Down ? 1 : pageSize));
        return true;
    }
    if (view.search) { search(event); return true; }
    if (!view.candidates.isEmpty()) {
        // Exact commands and an untouched slash submit normally. A chosen
        // suggestion replaces the prefix and waits for a separate submission.
        if ((key == Key::Enter && !(view.palette && view.submitPalette)) ||
            (view.palette && key == Key::Tab)) {
            acceptCompletion();
            return true;
        }
        if (key == Key::Up || key == Key::Down || key == Key::Tab || key == Key::BackTab ||
            key == Key::PageUp || key == Key::PageDown) {
            const int count = view.candidates.size();
            const int step = key == Key::PageUp || key == Key::PageDown ? 5 : 1;
            const int delta = key == Key::Up || key == Key::PageUp || key == Key::BackTab ? -step : step;
            view.candidate = (view.candidate + delta % count + count) % count;
            view.submitPalette = view.palette == View::Commands && view.candidates[view.candidate] == "/";
            return true;
        }
        view.candidates.clear();
        view.palette = View::NoPalette;
        if (key == Key::Escape || key == Key::Cancel || key == Key::Quit) return true;
    }
    if (view.menu.page != Page::None) {
        const auto item = browse(event, pageSize);
        switch (item.action) {
        case Action::Native: screen.nativeSelection(); return true;
        case Action::Panel: openPanel(item.key); return true;
        case Action::Inspect: view.inspector.emplace(); return true;
        case Action::Shortcuts: view.menu.open(Page::Shortcuts, !view.report.isEmpty()); return true;
        case Action::Redraw: screen.repaint(); return true;
        case Action::ToggleMemory: view.hideMemory = !view.hideMemory; return true;
        case Action::UndoEdit: draft.edit({Key::UndoEdit}); return true;
        case Action::RedoEdit: draft.edit({Key::RedoEdit}); return true;
        case Action::WordLeft: draft.edit({Key::WordLeft}); return true;
        case Action::WordRight: draft.edit({Key::WordRight}); return true;
        case Action::External: externalEditor(screen); return true;
        case Action::Search: search({Key::Search}); return true;
        case Action::Complete: complete(); return true;
        case Action::Newline: draft.edit({Key::Newline}); return true;
        case Action::Previous: key = Key::Previous; break;
        case Action::Next: key = Key::Next; break;
        case Action::Run:
            if (!editing) return true;
            key = Key::Enter;
            break;
        case Action::Clear:
        case Action::Back: key = Key::Escape; break;
        case Action::Quit: return editing && !screen.confirm(QObject::tr("Discard draft?"));
        case Action::Command: line = item.command; key = Key::Enter; break;
        default: return true;
        }
    } else if (key == Key::Help) {
        help();
        return true;
    } else if (key == Key::Actions) {
        view.menu.open(Page::Actions, !view.report.isEmpty(), editing);
        return true;
    }
    if (!view.report.isEmpty()) {
        if (key == Key::Escape || key == Key::Cancel || key == Key::Enter) {
            view.report.clear();
            view.scroll = 0;
        } else scroll(view.scroll);
        return true;
    }
    if (key == Key::Panel) {
        openPanel(event.character >= 'A' ? "Alt+" + QString::fromWCharArray(&event.character, 1)
                                         : "F" + QString::number(event.character));
        return true;
    }
    if (key == Key::Inspect) { view.inspector.emplace(); return true; }
    if (key == Key::External) { externalEditor(screen); return true; }
    if (key == Key::Search) { search(event); return true; }
    if (key == Key::Tab) {
        if (pending) updatePalette(true);
        else complete();
        if (view.palette && view.candidates.size() == 1) acceptCompletion();
        return true;
    }
    if (key == Key::Quit) return editing;
    if (key == Key::Backspace && backspace.suppress(editing)) return true;
    if (key == Key::Enter || key == Key::Cancel) backspace.reset();
    view.review = false;
    if (key == Key::Escape) {
        if (draft.first() != draft.last()) { draft.moveTo(draft.cursor); return true; }
        if (draft.text.find(L'\n') != std::wstring::npos &&
            !screen.confirm(QObject::tr("Discard draft?"))) return true;
        key = Key::Cancel;
    }
    if (key == Key::Up || key == Key::Down) {
        const int step = key == Key::Up ? -1 : 1;
        if (!draft.vertical(screen.draftWidth(), step)) recall(step);
    } else if (key == Key::Previous || key == Key::Next) recall(key == Key::Previous ? -1 : 1);
    else if (key == Key::Cancel) {
        historyIndex = -1;
        draft.set({});
        view.message.clear();
    } else if (key == Key::Enter || (key == Key::Backspace && !editing)) {
        if (line == "/ask" || (line.isEmpty() && QString::fromStdWString(draft.text).trimmed() == "/ask")) {
            if (line.isEmpty()) draft = {};
            askStory(screen, {});
            return true;
        }
        const auto recalled = line.isEmpty() ? draft.recalled : std::nullopt;
        if (line.isEmpty()) line = submission();
        if (editing && line.isEmpty()) return true;
        output.seek(0);
        messages.clear();
        const auto reply = line.isEmpty()
            ? commands.idle(key == Key::Backspace ? Terminal::IdleKey::Backspace : Terminal::IdleKey::Enter)
            : commands.submit(line, recalled);
        if (reply.action == Terminal::Action::Quit) return false;
        refresh();
        if (!reply.evaluation.ok()) view.frozen.clear();
        view.reportScheme.clear();
        view.reportTitle = QObject::tr("Report");
        present(reply, output);
        output.flush();
        view.message = messages.simplified();
        if (messages.trimmed().contains('\n')) {
            view.report = messages.trimmed().split('\n');
            if (reply.action == Terminal::Action::None && !reply.topic.isEmpty()) view.reportTitle = reply.topic;
            if (reply.action == Terminal::Action::LlmStatus) {
                view.reportTitle = QObject::tr("LLM Status");
                view.reportScheme = Terminal::Llm::endpoint(config.value("llm_url")).scheme();
                view.report.removeAll(QObject::tr("Unencrypted HTTP. Questions and any API key travel in clear text."));
            }
            view.message.clear();
        }
    } else {
        draft.edit(event);
        if (key == Key::Text || key == Key::Backspace) updatePalette(filtering);
    }
    return true;
}
}
