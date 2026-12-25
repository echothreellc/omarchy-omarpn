#include "tuipanel.h"
#include "tuiworkspace.h"

namespace Tui {
void Panel::open(const QString &name, const Backend &engine) {
    *this = {};
    id = name;
    if (id == "F3") {
        title = QObject::tr("Base");
        const auto mode = engine.display();
        status = mode.value("base").toString() + "  ·  " + mode.value("wordSize").toString() + " bit";
        choices = {{"B", "BIN  ·  2", "bin"}, {"O", "OCT  ·  8", "oct"},
                   {"D", "DEC  ·  10", "dec"}, {"H", "HEX  ·  16", "hex"},
                   {"S", "X → STWS  (1–64 bit)", "stws"}, {"R", "RCWS → X", "rcws"}};
    }
    filterChoices();
    updatePreview(engine);
}

void Panel::filterChoices() {
    selected = 0;
    matches.clear();
    QList<Choice> prefixes, parts;
    for (const auto &item : choices) {
        if (filter.isEmpty() || !item.key.compare(filter, Qt::CaseInsensitive))
            matches.append(item);
        else if (item.key.startsWith(filter, Qt::CaseInsensitive))
            prefixes.append(item);
        else if ((item.key + " " + item.label).contains(filter, Qt::CaseInsensitive))
            parts.append(item);
    }
    matches += prefixes;
    matches += parts;
}

void Panel::navigate(const Event &event, int height, const Backend &engine) {
    const auto key = event.key;
    const int last = qMax(0, int(matches.size()) - 1);
    if (key == Key::Home) selected = 0;
    else if (key == Key::End) selected = last;
    else if (key == Key::Up || key == Key::PageUp)
        selected = qMax(0, selected - (key == Key::Up ? 1 : height));
    else if (key == Key::Down || key == Key::PageDown)
        selected = qMin(last, selected + (key == Key::Down ? 1 : height));
    else if (key == Key::Text || key == Key::Backspace) {
        const auto ch = QString::fromWCharArray(&event.character, 1);
        if (searchable) {
            if (key == Key::Text) filter += ch;
            else if (!filter.isEmpty()) filter.chop(filter.back().isLowSurrogate() ? 2 : 1);
            filterChoices();
        } else if (key == Key::Text) {
            for (int i = 0; i < matches.size(); ++i)
                if (!matches[i].key.compare(ch, Qt::CaseInsensitive)) selected = i;
        }
    } else return;
    updatePreview(engine);
}

void Panel::apply(Backend &target, const Choice &item) {
    target.press(item.action, item.payload);
}

void Panel::updatePreview(const Backend &engine) {
    invalid = false;
    preview.clear();
    if (matches.isEmpty()) return;
    const auto &item = current();
    if (item.action.isEmpty()) return;
    Backend copy;
    const auto options = engine.options();
    for (auto it = options.cbegin(); it != options.cend(); ++it) copy.configure(it.key(), it.value());
    if (!copy.restore(engine.save())) {
        invalid = true;
        preview = QObject::tr("Cannot read session");
        return;
    }
    apply(copy, item);
    invalid = !copy.error().isEmpty();
    if (invalid) preview = copy.error();
    else if (id == "F3") {
        const auto mode = copy.display();
        preview = mode.value("base").toString() + "  ·  " + mode.value("wordSize").toString() + " bit";
        if (copy.hasX()) preview += "   X  " + copy.rows().last();
    }
    else if (copy.hasX()) preview = "X  " + copy.rows().last();
}

void Workspace::panelInput(Event event, Screen &screen, QTextStream &output, QString &messages) {
    auto &p = view.panel;
    const auto key = event.key;
    if (key == Key::Escape || key == Key::Cancel || key == Key::Quit) {
        p = {};
        return;
    }
    if (key != Key::Enter) {
        p.navigate(event, screen.panelHeight(), engine);
        return;
    }
    if (p.matches.isEmpty() || p.invalid) return;
    const auto item = p.current();
    if (item.action.isEmpty()) return;
    if (!item.confirmation.isEmpty() && !screen.confirm(item.confirmation)) return;
    Panel::apply(engine, item);
    if (!engine.error().isEmpty()) {
        p.preview = engine.error();
        p.invalid = true;
        return;
    }
    p = {};
    engine.resetProgramDisplay();
    refresh();
    output.seek(0);
    messages.clear();
    commands.sessions.persist();
    output.flush();
    view.message = messages.simplified();
}
}
