#include "tuiworkspace.h"
#include "tuiprogram.h"
#include <cwctype>

namespace Tui {
Terminal::TestRun Workspace::debug(SourceView &source, Screen &screen) {
    using R = Terminal::Resume;
    using Revision = QPair<QString, QString>;
    const auto edit = source.change();
    const Revision root{source.name, Backend::checkDefinition(edit).canonical};
    QMap<Revision, QMap<int, int>> breaks;
    breaks.insert(root, source.breaks);
    const auto hit = [&](const Backend::DebugFrame &frame) {
        return breaks.value({frame.name, frame.source}).values().contains(frame.instruction);
    };
    const auto pause = [&](const Backend &copy, const QList<Backend::DebugFrame> &frames,
                           const QString &error, bool caught) {
        const auto &frame = frames.last();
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
        code.status = error.isEmpty() ? QObject::tr("Line %1").arg(1 + text.left(range.start).count('\n')) :
                      (caught ? "iferr  ·  " : "") + error;
        bool draw = true;
        while (true) {
            if (draw && !screen.draw(stopped, code.buffer, copy)) return R::Stop;
            const auto event = program.next();
            const auto key = event.key;
            draw = key != Key::Idle;
            if (key == Key::Close || key == Key::Error || key == Key::Quit ||
                key == Key::Interrupt || key == Key::Escape) return R::Stop;
            if (screen.small()) continue;
            const auto ch = key == Key::Text ? std::towlower(event.character) : 0;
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
    };
    return Terminal::runCopy(engine, edit, [&](Backend &copy) { program.attach(copy); },
                             Terminal::debugger(pause, hit));
}
}
