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
}

void Workspace::sourceInput(Event event, Screen &screen, QTextStream &output, QString &messages) {
    auto &source = *view.source;
    auto &buffer = source.buffer;
    const auto key = event.key;
    if (key == Key::Escape || key == Key::Quit || key == Key::Cancel) {
        if (source.dirty() && !screen.confirm(QObject::tr("Discard draft? [y/N]"))) return;
        view.source.reset();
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
