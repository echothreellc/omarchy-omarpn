#include "tuiworkspace.h"
#include "tuiprogram.h"

namespace Tui {
void SourceView::load(const QString &key, const QString &source) {
    name = key;
    original = source;
    QStringList lines;
    QString line;
    int depth = 0;
    const auto flush = [&] {
        if (!line.isEmpty()) lines.append(QString(depth * 2, ' ') + line);
        line.clear();
    };
    // Lists and quoted text stay opaque. CASE owns one END per
    // successful clause in addition to the END of the whole block.
    QStringList blocks;
    bool counter = false;
    for (const auto &word : Backend::tokenize(source)) {
        const bool branch = word == "then" || word == "else" || word == "repeat" || word == "until";
        const bool ends = word == ">>" || word == "end" || word == "next" || word == "step";
        const bool opens = word == "if" || word == "iferr" || word == "while" ||
                           word == "do" || word == "case" || word == "start" || word == "for";
        if (counter) {
            line += " " + word;
            flush();
            depth = blocks.size();
            counter = false;
            continue;
        }
        counter = word == "for";
        if (opens || branch || ends) flush();
        const bool clause = word == "then" && blocks.value(blocks.size() - 1) == "case";
        if (ends && !blocks.isEmpty()) blocks.removeLast();
        depth = qMax(0, int(blocks.size()) - int(branch && !clause));
        if (!line.isEmpty()) line += ' ';
        line += word;
        if (opens || word == "<<" || clause) blocks.append(word);
        if (branch || ends || word == "<<" || (opens && word != "for")) {
            flush();
            depth = blocks.size();
        }
    }
    flush();
    buffer.text = lines.join('\n').toStdWString();
    baseline = buffer.text;
    buffer.moveTo(0);
}

std::pair<size_t, size_t> SourceView::delimiters() const {
    const auto &text = buffer.text;
    const std::wstring left = L"([{«", right = L")]}»";
    std::vector<size_t> stack;
    bool quoted = false;
    for (size_t i = 0; i < text.size(); ++i) {
        auto c = text[i];
        if (quoted && c == L'\\') { ++i; continue; }
        if (c == L'"') quoted = !quoted;
        if (quoted) continue;
        const bool pair = (c == '<' || c == '>') && i + 1 < text.size() && text[i+1] == c;
        if (pair) c = c == '<' ? L'«' : L'»';
        if (left.find(c) != text.npos) stack.push_back(i);
        if (right.find(c) != text.npos && !stack.empty()) {
            const auto open = stack.back();
            stack.pop_back();
            const auto expected = left[right.find(c)];
            if (text[open] != expected && !(expected == L'«' && text[open] == '<')) continue;
            const auto cursor = buffer.cursor;
            if (cursor == open || cursor == i || cursor == i + 1 + pair ||
                (cursor == open + 1 && text[open] == '<') || (pair && cursor == i + 1))
                return {open, i};
        }
        if (pair) ++i;
    }
    return {text.npos, text.npos};
}

void SourceView::edit(Event event) {
    status.clear();
    const auto before = breaks.isEmpty() ? std::wstring{} : buffer.text;
    if (event.key == Key::Tab) buffer.replace(buffer.first(), buffer.last(), L"  ");
    else if (event.key == Key::Enter || event.key == Key::Newline) {
        const auto pos = buffer.first();
        const auto start = pos ? buffer.text.rfind(L'\n', pos - 1) + 1 : 0;
        const auto line = buffer.text.substr(start, pos - start);
        auto indent = line.substr(0, line.find_first_not_of(L' '));
        const auto words = Backend::tokenize(QString::fromStdWString(line));
        const auto last = words.value(words.size() - 1);
        if (last == "<<" || last == "«" || last == "then" || last == "else" || last == "repeat")
            indent += L"  ";
        buffer.replace(pos, buffer.last(), L"\n" + indent);
    } else buffer.edit(event);
    if (!breaks.isEmpty() && before != buffer.text) breaks.clear();
}

bool SourceView::validate() {
    const auto edit = change();
    const auto result = Backend::checkDefinition(edit);
    if (result.error.isEmpty()) return true;
    const auto prefix = edit.source.left(result.range.start);
    buffer.moveTo(prefix.toStdWString().size());
    buffer.moveTo(edit.source.left(result.range.end).toStdWString().size(), true);
    status = QObject::tr("Line %1").arg(1 + prefix.count('\n')) + "  " + result.error;
    return false;
}

Backend::DefinitionEdit SourceView::change() const {
    using Edit = Backend::DefinitionEdit;
    return {original.isEmpty() ? Edit::Create : Edit::Replace, name, original, name,
            QString::fromStdWString(buffer.text)};
}

void Workspace::selectProgram(const QString &name) {
    openPanel("Alt+P");
    auto &p = view.panel;
    for (int i = 0; i < p.matches.size(); ++i)
        if (p.matches[i].key == name) p.selected = i;
    p.updatePreview(engine);
}

void Workspace::programActions(Event event, Screen &screen) {
    auto &p = view.panel;
    using Edit = Backend::DefinitionEdit;
    if (event.key == Key::Tab) {
        p.tab = !p.tab;
        p.status = p.tab ? "N  " + QObject::tr("New") : "Tab  " + QObject::tr("Actions") + "    " + view.session;
        if (p.tab && !p.matches.isEmpty())
            p.status += "   R  " + QObject::tr("Rename") + "   C  " + QObject::tr("Copy");
        return;
    }
    const auto c = event.key == Key::Text ? QString::fromWCharArray(&event.character, 1).toLower() : QString();
    const bool create = c == 'n', remove = event.key == Key::Delete;
    if (!create && (p.matches.isEmpty() || (!remove && c != 'c' && c != 'r'))) return;
    const auto item = create ? Choice{} : p.current();
    const auto session = commands.sessions.name();
    QString target;
    if (remove) {
        if (!screen.confirm(QObject::tr("Delete %1? [y/N]").arg(item.key))) return;
    } else {
        if (!screen.ask(QObject::tr("New name"), target)) return;
        if (!Backend::definitionName(target) || engine.variables().contains(target)) {
            p.preview = Backend::definitionName(target) ? QObject::tr("Name already in use") :
                                                         QObject::tr("Invalid variable name");
            return;
        }
        if (create) {
            p.tab = 0;
            auto &source = view.source.emplace();
            source.session = session;
            source.name = target;
            source.editing = true;
            source.status = "<< … >>    '" + target + "(x)=…'";
            return;
        }
        if (c == 'r' && !screen.confirm(QObject::tr("Rename %1? References stay unchanged. [y/N]").arg(item.key))) return;
    }
    const auto result = commands.editDefinition(session, {remove ? Edit::Remove : c == 'c' ? Edit::Duplicate : Edit::Rename,
                                                           item.key, item.payload, target, {}});
    if (!result.error.isEmpty()) { p.preview = result.error; return; }
    refresh();
    selectProgram(target);
    if (!result.persisted) p.status = QObject::tr("Save pending");
}

void Workspace::toggleBreakpoint(SourceView &source, const Terminal::SourceMap &map, int line) {
    if (!map.firstOnLine.contains(line)) {
        source.status = QObject::tr("No instruction on this line");
        return;
    }
    if (!source.breaks.remove(line)) source.breaks.insert(line, map.firstOnLine[line]);
    source.status = QObject::tr("Breakpoint") + "  " + QString::number(line) +
                    (source.breaks.contains(line) ? "  ●" : "  ○");
}

void Workspace::sourceInput(Event event, Screen &screen, QTextStream &output, QString &messages) {
    auto &source = *view.source;
    auto &buffer = source.buffer;
    const auto key = event.key;
    if (!source.test.isEmpty()) {
        const auto step = screen.panelHeight() + 4;
        if (key == Key::Home) source.scroll = 0;
        if (key == Key::End) source.scroll = INT_MAX;
        if (key == Key::Down || key == Key::PageDown) source.scroll += key == Key::Down ? 1 : step;
        if (key == Key::Up || key == Key::PageUp) source.scroll -= key == Key::Up ? 1 : step;
        if (key == Key::Escape || key == Key::Quit || key == Key::Cancel || key == Key::Enter)
            source.test.clear();
        return;
    }
    if (key == Key::Breakpoint) {
        if (!source.validate()) return;
        const auto edit = source.change();
        const auto canonical = Backend::checkDefinition(edit).canonical;
        const auto layout = buffer.layout(screen.sourceWidth());
        toggleBreakpoint(source, {canonical, edit.source, engine.debugSites(canonical)}, layout.rows[layout.current].line);
        return;
    }
    if (key == Key::Search || key == Key::Debug) {
        if (!source.validate()) return;
        const auto run = key == Key::Debug ? debug(source, screen) :
            Terminal::runCopy(engine, source.change(), [&](Backend &copy) { program.attach(copy); });
        source.status.clear();
        source.scroll = 0;
        if (!run.error.isEmpty()) source.test.append(run.error);
        source.test += run.display;
        if (run.stack.isEmpty()) source.test.append(QObject::tr("Empty stack"));
        for (int i = 0; i < run.stack.size(); ++i) {
            const QString level = i == 0 ? "X 1" : i == 1 ? "Y 2" : QString::number(i + 1);
            source.test.append(level + "  " + run.stack.at(run.stack.size() - 1 - i));
        }
        return;
    }
    const bool sessions = key == Key::Panel && event.character == 'S';
    if (sessions && fresh) {
        source.status = QObject::tr("Session management unavailable with --fresh");
        return;
    }
    const bool leaving = sessions || key == Key::Escape || key == Key::Quit || key == Key::Cancel;
    bool save = source.editing && key == Key::Actions;
    if (leaving && source.dirty()) {
        QString answer;
        if (!screen.ask(QObject::tr("S Save / D Discard / Enter Cancel"), answer)) return;
        save = answer.toLower() == "s";
        if (!save && answer.toLower() != "d") return;
    }
    if (save) {
        if (!source.validate()) return;
        const auto result = commands.editDefinition(source.session, source.change());
        if (!result.error.isEmpty()) { source.status = result.error; return; }
        source.original = engine.program(source.name);
        source.baseline = buffer.text;
        source.status = !result.persisted ? QObject::tr("Save pending") :
                        fresh ? QObject::tr("(fresh)") : QObject::tr("Saved");
        refresh();
        selectProgram(source.name);
        if (!result.persisted) {
            view.panel.status = source.status;
            return;
        }
        if (!leaving) return;
    }
    if (leaving) {
        if (source.original.isEmpty()) selectProgram({});
        view.source.reset();
        if (sessions) openPanel("Alt+S");
        return;
    }
    if (key == Key::Up || key == Key::Down || key == Key::PageUp || key == Key::PageDown) {
        const int step = key == Key::Up || key == Key::Down ? 1 : screen.panelHeight();
        const int direction = key == Key::Up || key == Key::PageUp ? -1 : 1;
        if (!buffer.vertical(screen.sourceWidth(), direction * step))
            buffer.moveTo(direction < 0 ? 0 : buffer.text.size());
    } else if (source.editing) source.edit(event);
    else if (key == Key::Text && (event.character == 'e' || event.character == 'E')) source.editing = true;
    else if (key == Key::Home) buffer.moveTo(0);
    else if (key == Key::End) buffer.moveTo(buffer.text.size());
    else if (key == Key::Text && (event.character == 'r' || event.character == 'R')) {
        const auto name = source.name;
        view.source.reset();
        view.panel = {};
        messages.clear();
        output.seek(0);
        const auto reply = commands.submit(name);
        refresh();
        present(reply, output);
        output.flush();
        view.message = messages.simplified();
        historyIndex = -1;
    }
}
}
