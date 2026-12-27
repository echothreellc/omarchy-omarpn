#include "tuiworkspace.h"
#include "tuiprogram.h"
#include <algorithm>
#include <cwctype>

namespace Tui {
namespace {
enum class Pane { Source, Stack, Locals, Frames, Display };

struct Inspection {
    Pane pane = Pane::Source;
    int frame;
    View view;
    QVariantList locals;

    void cycle(const Backend &copy, const QList<Backend::DebugFrame> &frames, bool reverse) {
        view = {};
        constexpr int count = int(Pane::Display) + 1;
        pane = Pane((int(pane) + (reverse ? count - 1 : 1)) % count);
        if (pane == Pane::Source) return;
        const auto &selected = frames.at(frame);
        view.session = QObject::tr("Debug") + "  ·  " + (selected.name.isEmpty() ? "eval" : selected.name);
        auto &panel = view.panel;
        panel.id = "debug";
        panel.status = view.session + "    Tab  →";
        if (pane == Pane::Stack) {
            panel.title = QObject::tr("Test stack");
            const auto rows = copy.rows();
            for (int i = 0; i < rows.size(); ++i)
                panel.choices.append({QString::number(i + 1), rows.at(rows.size() - 1 - i), "inspect"});
        } else if (pane == Pane::Locals) {
            panel.title = QObject::tr("Locals");
            locals = copy.debugLocals(frame);
            for (const auto &entry : locals) {
                const auto fields = entry.toMap();
                panel.choices.append({fields["name"].toString() + " [" + fields["scope"].toString() + "]",
                                      fields["literal"].toString(), "inspect"});
            }
        } else if (pane == Pane::Frames) {
            panel.title = QObject::tr("Call frames");
            for (int i = frames.size() - 1; i >= 0; --i) {
                const auto &f = frames.at(i);
                panel.choices.append({"#" + QString::number(f.id), f.name.isEmpty() ? "eval" : f.name, "frame", f.source});
            }
        } else {
            panel.title = "LCD";
            const auto &lines = copy.programDisplay().lines;
            for (int i = 0; i < lines.size(); ++i)
                panel.choices.append({QString::number(i + 1), lines.at(i), "info", lines.at(i)});
        }
        panel.filterChoices();
        if (pane == Pane::Frames) panel.selected = frames.size() - 1 - frame;
        panel.updatePreview(copy);
    }

    void inspect(const Backend &copy) {
        auto &panel = view.panel;
        const int index = panel.selected;
        const auto fields = pane == Pane::Stack ? copy.inspectLevel(index + 1) : locals.at(index).toMap();
        auto &cursor = view.inspector.emplace();
        cursor.caption = panel.title + "  ·  " + panel.current().key;
        cursor.level = index + 1;
        cursor.result = fields;
        cursor.expanded = true;
        if (fields.contains("cells")) cursor.array = fields;
    }

    void detail(Event event, Screen &screen) {
        auto &cursor = *view.inspector;
        const auto key = event.key;
        if (key == Key::Escape || key == Key::Enter) {
            view.inspector.reset();
            return;
        }
        if (key == Key::PageDown) ++cursor.scroll;
        if (key == Key::PageUp) cursor.scroll = qMax(0, cursor.scroll - 1);
        const auto &array = cursor.array;
        if (!array.isEmpty()) {
            const int dr = (key == Key::Down) - (key == Key::Up);
            const int dc = (key == Key::Right) - (key == Key::Left);
            cursor.row = qBound(0, cursor.row + dr, array["rows"].toInt() - 1);
            cursor.column = qBound(0, cursor.column + dc, array["columns"].toInt() - 1);
            if (dr || dc) cursor.scroll = 0;
        } else if (key == Key::Up || key == Key::Down)
            cursor.scroll = qMax(0, cursor.scroll + (key == Key::Up ? -1 : 1));
        if (key == Key::Text) {
            const auto ch = std::towlower(event.character);
            if (ch == 'y') screen.copyText((array.isEmpty() ? cursor.result : cursor.cell())["literal"].toString());
            if (!array.isEmpty() && (ch == 'a' || ch == 't'))
                screen.copyText(array[ch == 'a' ? "literal" : "table"].toString());
        }
    }
};
}

Terminal::TestRun Workspace::debug(SourceView &source, Screen &screen) {
    using R = Terminal::Resume;
    using Revision = QPair<QString, QString>;
    const auto edit = source.change();
    const Revision root{source.name, Backend::checkDefinition(edit).canonical};
    QMap<Revision, QMap<int, int>> breaks;
    breaks.insert(root, source.breaks);
    const auto hit = [&](const Backend::DebugFrame &frame) {
        const auto it = breaks.constFind({frame.name, frame.source});
        return it != breaks.cend() && std::find(it->cbegin(), it->cend(), frame.instruction) != it->cend();
    };
    const auto pause = [&](const Backend &copy, const QList<Backend::DebugFrame> &frames,
                           const QString &error, bool caught) {
        Inspection inspection{Pane::Source, int(frames.size() - 1), {}, {}};
        for (;;) {
            const auto &frame = frames.at(inspection.frame);
            const Revision revision{frame.name, frame.source};
            View stopped;
            auto &code = stopped.source.emplace();
            if (revision == root) {
                code.name = source.name;
                code.buffer.text = source.buffer.text;
                code.baseline = code.buffer.text;
            } else code.load(frame.name.isEmpty() ? "eval" : frame.name, frame.source);
            code.paused = true;
            code.breaks = breaks.value(revision);
            const auto text = QString::fromStdWString(code.buffer.text);
            const Terminal::SourceMap map(frame.source, text, frame.sites);
            const auto range = map.ranges.value(frame.instruction, {0, 0});
            code.pc = text.left(range.start).toStdWString().size();
            code.pcEnd = text.left(range.end).toStdWString().size();
            code.buffer.moveTo(code.pc);
            const bool current = inspection.frame == frames.size() - 1;
            code.status = error.isEmpty() || !current ? QObject::tr("Line %1").arg(1 + text.left(range.start).count('\n')) :
                          (caught ? "iferr  ·  " : "") + error;
            if (!current) code.status.prepend(QObject::tr("Caller") + "   ");
            code.status += "   #" + QString::number(frame.id) + "    Tab  " + QObject::tr("Inspect");
            bool draw = true;
            while (true) {
                if (draw && !screen.draw(inspection.pane == Pane::Source ? stopped : inspection.view, code.buffer, copy)) return R::Stop;
                auto event = program.next();
                if (event.key == Key::External) event.key = Key::Escape;
                const auto key = event.key;
                draw = key != Key::Idle;
                if (key == Key::Close || key == Key::Error || key == Key::Quit ||
                    key == Key::Interrupt) return R::Stop;
                if (screen.small()) continue;
                if (inspection.view.inspector) {
                    inspection.detail(event, screen);
                    continue;
                }
                if (key == Key::Tab || key == Key::BackTab) {
                    inspection.cycle(copy, frames, key == Key::BackTab);
                    continue;
                }
                if (inspection.pane != Pane::Source) {
                    auto &panel = inspection.view.panel;
                    if (key == Key::Escape) inspection.pane = Pane::Source;
                    else if (key == Key::Enter && !panel.matches.isEmpty()) {
                        if (inspection.pane == Pane::Frames) {
                            inspection.frame = frames.size() - 1 - panel.selected;
                            inspection.pane = Pane::Source;
                            break;
                        }
                        if (panel.current().action == "inspect") inspection.inspect(copy);
                    } else if (key == Key::Up || key == Key::Down || key == Key::PageUp || key == Key::PageDown ||
                               key == Key::Home || key == Key::End)
                        panel.navigate(event, screen.panelHeight(), copy);
                    continue;
                }
                if (key == Key::Escape) return R::Stop;
                const auto ch = key == Key::Text ? std::towlower(event.character) : 0;
                if (!current && key == Key::Enter) {
                    inspection.frame = frames.size() - 1;
                    break;
                }
                if (key == Key::Enter || ch == 's') return R::Into;
                if (ch == 'n') return R::Over;
                if (ch == 'o') return R::Out;
                if (ch == 'c') return R::Continue;
                if (key == Key::Up || key == Key::Down)
                    code.buffer.vertical(screen.sourceWidth(), key == Key::Up ? -1 : 1);
                if (ch == 'b' || key == Key::Breakpoint) {
                    const auto layout = code.buffer.layout(screen.sourceWidth());
                    toggleBreakpoint(code, map, layout.rows[layout.current].line);
                    breaks[revision] = code.breaks;
                    if (revision == root) source.breaks = code.breaks;
                }
            }
        }
    };
    return Terminal::runCopy(engine, edit, [&](Backend &copy) { program.attach(copy); },
                             Terminal::debugger(pause, hit));
}
}
