#pragma once

#include <QStringList>

class Backend;

namespace Tui {
enum class Key;
enum class Page { None, Topic, Shortcuts, Actions };
enum class Action {
    None, Panel, Native, Inspect, Help, Shortcuts, Actions, Previous, Next, Run, Clear, Redraw, ToggleMemory,
    Quit, Back, Command, UndoEdit, RedoEdit, WordLeft, WordRight, Newline, Complete, Search, External
};

struct Binding {
    Action action;
    QString key, label, context;
    QString command = {};
    QString hint() const;
};

struct Menu {
    Page page = Page::None;
    QList<Binding> items;
    QStringList topic;
    QString filter;
    int selected = 0;
    bool report = false, editing = false;

    void open(Page target, bool fromReport, bool hasDraft = false);
    void search();
    void navigate(Key key, int height);
    QString title() const;
};

QStringList storyHints(bool session, int width);
QStringList hints(bool editing, bool report);
QString topicSummary(const Backend &engine, const QString &topic);
QStringList helpText(const Backend &engine, const QString &topic);
}
