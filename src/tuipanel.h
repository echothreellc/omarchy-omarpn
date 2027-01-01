#pragma once
#include "tuieditor.h"
#include "backend.h"

namespace Terminal { struct Config; }

namespace Tui {
struct Choice {
    QString key, label, action;
    QString payload = {}, confirmation = {};
};

struct Panel {
    QByteArray identity;
    QString id, title, status, filter, preview;
    QList<Choice> choices, matches;
    int selected = 0, tab = 0;
    bool searchable = false, invalid = false;
    bool isBrowser() const { return id == "Alt+H" || id == "Alt+R"; }

    QList<QStringList> observations;
    int column = 0;
    void statistics(const Backend &engine);
    void memory(const Backend &engine);
    void open(const QString &name, const Backend &engine, const Terminal::Config &config);
    void filterChoices();
    void navigate(const Event &event, int height, const Backend &engine);
    void updatePreview(const Backend &engine);
    const Choice &current() const { return matches.at(selected); }
    static void apply(Backend &target, const Choice &item);
};
}
