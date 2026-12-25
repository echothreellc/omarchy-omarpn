#include "tuiworkspace.h"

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
    for (const auto &word : Backend::tokenize(source)) {
        if (word == ">>") {
            flush();
            depth = qMax(0, depth - 1);
        }
        if (!line.isEmpty()) line += ' ';
        line += word;
        if (word == "<<") {
            flush();
            ++depth;
        }
    }
    flush();
    buffer.text = lines.join('\n').toStdWString();
    buffer.moveTo(0);
}

void Workspace::sourceInput(Event event, Screen &screen, QTextStream &output, QString &messages) {
    auto &source = *view.source;
    auto &buffer = source.buffer;
    const auto key = event.key;
    if (key == Key::Escape || key == Key::Quit || key == Key::Cancel) {
        view.source.reset();
        return;
    }
    if (key == Key::Up || key == Key::Down || key == Key::PageUp || key == Key::PageDown) {
        const int step = key == Key::Up || key == Key::Down ? 1 : screen.panelHeight();
        const int direction = key == Key::Up || key == Key::PageUp ? -1 : 1;
        if (!buffer.vertical(screen.sourceWidth(), direction * step))
            buffer.moveTo(direction < 0 ? 0 : buffer.text.size());
    } else if (key == Key::Home) buffer.moveTo(0);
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
