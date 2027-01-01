#pragma once
#include "notation.h"

#include "backend.h"
#include "arraygrid.h"
#include "tuimenu.h"
#include "tuipanel.h"
#include "tuieditor.h"
#include <QElapsedTimer>
#include <optional>
#include <termios.h>

struct screen;
namespace Terminal::Llm { struct QuestionDestination; }

namespace Tui {
struct Search {
    Draft query;
    int index = -1;
    QString match, label;
};

struct Inspector : Terminal::GridCursor {
    QString caption;
    QVariantMap result;
    QString expression;
    int level = 1;
    int bottom = 1;
    QString error;
    QString plain;
    bool expanded = false;
    QVariantMap array;
    QVariantMap cell() const {
        return array.value("cells").toList().at(row * array.value("columns").toInt() + column).toMap();
    }
    int scroll = 0;
};

struct SourceView {
    QString name, original, session, status;
    Backend::DefinitionEdit change() const;
    Draft buffer;
    std::wstring baseline;
    QStringList test;
    int scroll = 0;
    QMap<int, int> breaks; // source line -> first executable ordinal
    bool paused = false;
    size_t pc = std::wstring::npos, pcEnd = std::wstring::npos;
    bool editing = false;
    bool dirty() const { return baseline != buffer.text; }
    std::pair<size_t, size_t> delimiters() const;
    void edit(Event event);
    bool validate();
    void load(const QString &key, const QString &source);
};

struct GridView : Terminal::ArrayGrid {
    QString title, error, destination = "paste";
    std::optional<Draft> editor;
};

struct View {
    std::optional<GridView> grid;
    std::optional<SourceView> source;
    std::optional<Inspector> inspector;
    std::optional<Search> search;
    bool review = false;
    Menu menu;
    Panel panel;
    QStringList candidates;
    enum Palette { NoPalette, Commands, Files, Transfer, SessionCommands, Sessions, FullTargets, EntryModes, HelpTopics, ModelCommands, ConfigCommands, ConfigKeys, ConfigSet, ConfigValues };
    Palette palette = NoPalette;
    bool submitPalette = false;
    int candidate = 0;
    Terminal::Mode notation = Terminal::Mode::Rpn;
    QString session, angle, base, wordSize, message;
    QStringList stack, memory, results;
    QString reportTitle, reportScheme;
    QStringList report, frozen;
    int mask = 0;
    int scroll = 0;
    bool hideMemory = false;
};

QString valueType(const QVariantMap &fields, const View &view);

// The executable owns one terminal for its lifetime. All curses and signal
// handling stays here, including while the process is stopped by the shell.
class Screen {
public:
    Screen() = default;
    Screen(const Screen &) = delete;
    Screen &operator=(const Screen &) = delete;
    ~Screen();

    bool open(bool color, bool highlight);
    Event next(int timeout = 75);
    bool program(const Backend::ProgramDisplay &lcd, const QString &prompt,
                 const Draft *answer, bool overwrite, bool confirming = false);
    void nativeSelection();
    bool copyText(const QString &text);
    bool small() const;
    bool draw(View &view, const Draft &draft, const Backend &engine, bool question = false);
    Event questionEvent(View &view, Draft &input, const Backend &engine, bool retrieval);
    int panelHeight(bool browser = false) const;
    int stackPageSize() const;
    int pageSize(Page page) const;
    int draftWidth() const;
    int sourceWidth() const;
    void repaint();
    bool runEditor(const QString &executable, const QStringList &arguments);
    bool ask(const QString &message, QString &answer, bool cancellable = true, bool confirming = false);
    bool confirm(const QString &message);
    bool confirmModel(const QString &message);
    bool freshInput();
    bool pendingInput() const;
    enum class StoryMode { Normal, Waiting, Diagnostic, Consent, Edit, Setup };
    struct Answer {
        QString message;
        bool valid = false;
        bool emphasized = false;
    };
    Event storyEvent(const QString &body, const QStringList &footer, int &scroll,
                     const Draft *input = nullptr, StoryMode mode = StoryMode::Normal,
                     const Backend *engine = nullptr, const QStringList &dimmed = {},
                     const Answer *feedback = nullptr,
                     const Terminal::Llm::QuestionDestination *destination = nullptr);

private:
    struct Pointer {
        int x = 0, y = 0, endX = 0, endY = 0;
        int clicks = 0;
        bool down = false;
        QElapsedTimer lastClick;
    } pointer;
    bool native = false, tracking = false, wheelOnly = false;
    bool copyFailed = false;
    void track(bool enable, bool onlyWheel = false);
    Event mouseEvent();
    QString selectedText(bool highlight);
    bool finish();
    // Localized bindings change with the language, not with every keystroke.
    QStringList promptHints, editingHints, reportHints;
    QString clipboard;
    QElapsedTimer copied;
    screen *terminal = nullptr;
    std::optional<termios> shellMode;
    bool restoreShell() const;
    bool highlightInput = false;
    bool pasteSupported = false;
    bool pasting = false;
    std::wstring pasted;
    bool resize();
    void pasteMode(bool enabled);
};
}
