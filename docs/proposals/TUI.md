# Full-screen terminal calculator

**Phases 1–9 complete.** See the [program editor guide](../manual/programs.md#editing-definitions-in-the-tui), [debugger guide](../manual/programs.md#debugging-in-the-tui) and
[Matrix Writer guide](../manual/matrices.md#tui-matrix-writer).
[Structured array inspection](#phase-3f-structured-array-inspection) is available in all three clients.

The [full-screen terminal calculator](../../README.md#full-screen-terminal-calculator)
shares commands and sessions with `omarpn-cli`. It supports a responsive
stack, reports, interactive programs, searchable F1 help and Ctrl+O actions.
The multiline editor supports highlighting, completion, reverse history
search and external editing. F11 opens the stack inspector for full-precision
copying and indexed operations. F12 includes saved preferences. Alt+H,
Alt+R and Alt+S open history, results and sessions. The CLI remains the shell and batch
calculator. Track terminal work in the [terminal roadmap](../../ROADMAP.md#terminal-experience).

Statistics are available through typed commands and the
[F8 analysis view](#statistics-f8). The observation table is read-only.
Choose **Edit data** to open the [dataset grid](#matrix-writer). Complex arrays are
independent of this work because ΣDAT contains real observations.

Keep the stack in view while entering calculations, looking up a value or
editing a program. A user working in a narrow Hyprland tile should be able
to finish the same calculation as someone with a whole monitor available.
The most important screen elements are the current input, X, Y and any
error that needs attention.

## Design principle: CLI familiarity

An experienced `omarpn-cli` user should be able to complete a calculation
session in `omarpn-tui` without learning a new shortcut. Start with focus
at the prompt. Keep typed commands available even when a dedicated view
exists. Accept `/quit` or Ctrl+D at an empty prompt to exit.

Let users discover extra features as they work. Show relevant shortcuts
in the footer, explain them in F1 help and offer actions through Ctrl+O.
When a familiar key behaves differently, show its current effect before
the user presses it. For example, show **Enter Review** during reverse
search and **Enter Submit** after accepting a match.

## How the TUI differs from the CLI

Use `omarpn-cli` for a scrolling transcript, quick shell calculations and
automation. Choose `omarpn-tui` to keep the stack visible while revising a
draft or inspecting a value. The first release targets phases 1–3.

| Task | Current CLI | Proposed TUI |
| --- | --- | --- |
| Check a previous result | Scroll back through printed output or request a stack report | Browse the live stack with F11 and expand a level in place |
| Revise a multiline command | Edit the current continuation line and use `/back` to replace earlier lines | Move directly to any line, undo individual edits or open the draft in an external editor |
| Browse history | ↑ / ↓ or default Emacs-style Ctrl+P / Ctrl+N | Ctrl+P / Ctrl+N always browse history at the prompt. Arrows move within multiline drafts first |
| Find a shortcut | Editing keys depend on libedit and user bindings | Search [F1 keyboard shortcuts](#keyboard-shortcuts-and-action-menu) by key or action. Ctrl+O opens the action menu |
| Recall a Ctrl+R match | Enter runs the match | Enter loads it for review. Press Enter again to run it |
| Copy a value | Select terminal output, using `--full` for stored precision | Drag to copy visible text or press Y in the stack browser for the stored value |
| Inspect memory, statistics or programs | Type commands and read reports | Keep typed commands and add dedicated views in later phases |
| Run unattended | Accept arguments, pipes, files, `--json` and `--keys` | Require an interactive terminal and direct batch users to the CLI |

Both interfaces support syntax highlighting, Tab completion, history
search and [multiline input](../manual/cli.md#multiline-editing). They share
RPN syntax, arithmetic precision, calculator undo and saved terminal
sessions. Close a named session in one interface before opening it in
the other. The desktop profile stays separate.

## A calculation in two tiles

### 100 × 24 · Catppuccin

![Dark terminal with eight stack levels, memory, three recent results and a pending calculation](../mockups/tui-workspace.svg)

The `work` session has 3 in Y and 4 in X. The last three results explain
how the values arrived. The pending command `square swap square + sqrt`
is still editable. Pressing **Enter** produces 5 in X, promotes the stored
third to Y and changes the depth from eight to seven. The results pane
appends one expression. The command line clears and retains focus.

### 60 × 16 · Catppuccin Latte

![Light terminal inspecting level 3 with a reverse-video selection and all 64 digits of one third](../mockups/tui-inspect.svg)

Starting from the same eight levels, press **F11**, **↑**, **↑** instead
of submitting the command. The inspector shows the third at its stored
precision. Four older levels are above the visible area. Narrowing the
window hides the auxiliary panes and preserves the selection and draft.
**Esc** returns to the exact cursor position in the pending command.

These illustrations use the foreground, background and semantic colors
from the stock Omarchy Catppuccin and Catppuccin Latte palettes. The
running application would use the terminal's palette. The diagrams are
reference layouts, independent of the user's actual font and cell size.

## Omarchy visual language

Use the existing terminal as the frame. Let Hyprland provide placement,
gaps, borders and focus indication for the window. Give Stack, Memory and Results rounded
borders with short headings inset into the top edge, following the
[omarchy-vpn dashboard](https://github.com/limehawk/omarchy-vpn).
Separate the editor with a cyan box that expands around the draft.
Use the same inset titles for reports, help, shortcuts and actions.
Keep the filter in a separate editor box and align shortcut keys and
descriptions in columns when space permits. Keep a quiet footer below the editor. Leave unused stack rows empty
above the values so the bottom of the stack stays put. Avoid a second
outer frame, a splash screen, a permanent keypad or decorative graphics.

| Element | Terminal treatment | Cue without color |
| --- | --- | --- |
| Surface and ordinary values | Default background and foreground | Right-aligned values |
| Application name and pane headings | Bold blue name, bold default-color headings | Inset titles and a visible cursor or selection |
| X and Y | Bold green X, cyan Y, as in the CLI | Fixed `X 1` and `Y 2` labels |
| Secondary metadata | Normal text with subdued rules | Stable placement and whitespace |
| Selected item | Reverse video on the terminal's own colors | Leading `›` and reverse video |
| Commands, numbers, names and units | Cyan, green, yellow and magenta using CLI token roles | Original text, delimiters and unit suffixes |
| Errors and warnings | Red or yellow on the default background | Explicit error text and offending token |
| Shortcut hints | Bold blue key names, muted descriptions with bullet separators | Key followed by action |

- Start with the terminal's default color pair and ANSI color indices.
  Do not read RGB values from a live theme file, set the terminal palette
  or paint an opaque background. When the terminal updates its palette,
  existing indexed colors should follow. **Ctrl+L** forces a full repaint.
- Keep the terminal font, line spacing and opacity. No Nerd Font dependency.
  Use single-cell rules and arrows where supported. Fall back to `-`, `|`,
  `>` and `...` for chrome. Preserve mathematical input and copy text.
- Honor `NO_COLOR`, `--no-color` and `color = never`. Keep bold and reverse
  video when available. `highlight = off` disables token colors alone.
  Never rely on dim text for values, errors or active commands.
- Use translated UI labels and help from the existing catalogs. Keep
  calculator keywords, unit case and portable numeric syntax stable.
  Measure translated strings in terminal cells and shorten the hint list
  before truncating an action.
- Leave the Omarchy installation, theme templates, terminal settings,
  Hyprland rules, bar and global shortcuts untouched.

### Launch and placement

Run in the current terminal by default. Full screen means the terminal's
alternate screen, including when that terminal occupies half a monitor.

```sh
omarpn-tui
omarpn-tui --session work
omarpn-tui --fresh --no-config
omarpn-tui --no-color
```

Once implemented, an optional Omarchy launcher could use the installed
`omarpn` icon and the user's default terminal. Prefer a tiled window.

```sh
omarchy tui install "OmaRPN TUI" "omarpn-tui" tile omarpn
```

This is a proposed opt-in user action. Package installation should leave
the existing desktop launcher and global bindings alone.

Require interactive stdin and stdout and a usable terminal with cursor
addressing. On a pipe or `TERM=dumb`, report how to start the ordinary CLI
and exit before locking a session. Reject incompatible combinations with
`--json`, `--keys`, `--file`, `--list-sessions` or positional calculations.
Keep the existing semantics of `--full`, `--no-startup` and session flags.

## Layout and resizing

| Available cells | Default arrangement |
| --- | --- |
| Below 40 columns or 10 rows | Show the minimum size, preserve the draft and session, allow resize or quit |
| 40–79 columns | Single stack pane. Browsers replace it temporarily. Inspection splits vertically when space allows. |
| 80–95 columns | Stack plus an optional inspector. Open one browser at a time. |
| 96 columns or more, at least 20 rows | Stack on the left, memory or the last selected browser on the right |
| At least 24 rows and 80 columns | Allow a shallow recent-results pane below the stack |
| At least 120 × 40 | Expand the stack and results. Give the program editor room for an adjacent stack preview. |

Reserve the header, input and context-sensitive footer first. In short
windows collapse recent results, then the side pane, then decorative
rules. Keep X and Y visible during ordinary calculation whenever present.
Use roughly 60% of a wide window for the stack, with at least 32 columns
for the side pane. A user can hide it to inspect long values.

- **Header.** Show the active session beside the application name. Keep `(fresh)` distinct from `(unnamed)`.
- **Stack.** Show total depth beside the title. Reserve fixed positions for
  angle, base and word size on the right, even at 40 columns. Preserve the CLI's three-column level labels and descending
  order. Use all available rows up to 100 levels. The prompt's `stack_depth`
  controls scrolling output only. Reserve a row for `⋮  N more` when
  necessary, counting hidden levels after reserving the row. In a scrolled
  view show the visible range and total, such as `12–21 of 38`.
- **Values.** Right-align the value and suffix as a unit. Keep signs,
  exponents and units legible. If the whole value cannot fit, mark clipping
  explicitly and offer horizontal scrolling or wrapped inspection. Never
  pass shortened text back to the engine.
- **Input.** Use a small `›` marker with a real terminal cursor. The header
  already carries session and mode information. Keep the configurable CLI
  prompt unchanged outside the TUI. Grow to a few rows for a draft before
  scrolling within it. Include the current line number for long programs.
- **Feedback.** Put errors directly above input until acknowledged or
  corrected. A transient copy confirmation can use the footer. Avoid
  dialogs during ordinary calculations.

On resize, recompute geometry from the current terminal dimensions.
Preserve selected objects, cursor, scroll offsets, draft, search and focus.
A resize must never evaluate input, switch sessions or add an undo step.

## Input and navigation

### Command editor

#### Phase 2 milestones

Each milestone has its own commit and acceptance check. The editor belongs to
the TUI. The CLI keeps libedit and both clients share the terminal services.

| Milestone | Scope | Acceptance check |
| --- | --- | --- |
| 2A | Draft, cursor, selection, insertion, deletion, word movement, cut/yank and edit undo/redo | Restore a selection and redo its replacement without changing calculator undo or command history |
| 2B | Hard lines, soft wrapping, vertical movement, scrolling, continuation and bracketed paste | Resize a multiline draft, undo a paste including its final newline in one step, and submit once |
| 2C | Semantic highlighting from shared token roles | Compare colored, monochrome and highlighting-disabled input and verify identical raw history |
| 2D | Contextual Tab completion and candidate browsing | Complete a command, variable, program and unit, cancel suggestions and accept a choice without execution |
| 2E | Reverse incremental history search | Preview matches, cancel to the original cursor or accept for review, then submit separately |
| 2F | External editing with VISUAL and EDITOR | Test editor precedence, failure recovery, private file cleanup, terminal restoration and one-step undo |

For the end-to-end check, write a multiline program, edit it externally,
review and submit it once, then recall and revise it through reverse search.
Verify the stack stays unchanged while editing.

#### Editing behavior

Use a multiline editor at the calculation prompt.
Keep it below the live stack so the operands stay visible while typing.
Use thin rules and subdued theme colors around the draft. Keep the
terminal background transparent and the cursor visible without color.

```text
  Y 2                                             3
  X 1                                             4
  ─────────────────────────────────────────────────
  › <<
      3 square 4 square +
      sqrt
    >> ▏
  ─────────────────────────────────────────────────
  Enter Submit   Shift+Enter Newline   Alt+E Edit
```

Start with one row. Grow for explicit newlines and soft wraps, then
scroll within the draft to follow the cursor. Never store soft wraps,
prompt markers or highlighting in the draft or history. Reuse CLI token
colors and completion candidates as the user types. Keep editing usable
with highlighting disabled. Support [mouse selection and automatic
copying](#highlight-to-copy) in the draft from phase 3.

| Key | Editor behavior |
| --- | --- |
| Enter | Duplicate X at an empty prompt, submit a complete draft or continue incomplete input |
| Backspace | Remove X at an empty prompt or erase a character in the draft. Repeats after editing are ignored until a 750 ms pause |
| Shift+Enter | Insert a newline even when the draft is complete |
| Alt+E | Open the external editor at the ordinary prompt |
| ↑ / ↓ | Move by display row. Browse older or newer history at the top or bottom |
| Ctrl+P / Ctrl+N | Recall the previous or next history entry from any draft row |
| Ctrl+R | Search history backward and preview matches without executing them |
| Ctrl+A / Ctrl+E | Move to the start or end of the logical line |
| Ctrl+← / Ctrl+→ | Move by word |
| Shift+← / Shift+→ | Select text for replacement, deletion or cutting |
| Ctrl+_ | Undo an edit. Ctrl+O also offers Undo edit and Redo edit |
| Ctrl+W | Cut the preceding word |
| Ctrl+U / Ctrl+K | Cut to the start or end of the logical line |
| Ctrl+Y | Yank the last cut into the draft |
| Tab | Complete the token at the cursor or show candidates |
| Ctrl+L | Redraw the screen |
| Esc or Ctrl+G | Dismiss suggestions, cancel a search, clear one line or confirm discarding a multiline draft |

When the terminal sends the same sequence for Shift+Enter and Enter,
show **Insert newline** in Ctrl+O and advertise that fallback in the
footer. Also expose word movement there if modified arrows are unavailable.
While a suggestion or search match is highlighted, Enter accepts it into
the draft. Require a separate Enter to submit.

Save the unfinished draft and cursor before browsing history. Restore
both when moving past the newest entry or canceling a search. Edit recalled
commands as copies. Provide **Undo edit** and **Redo edit** in Ctrl+O,
independent of calculator undo, redo and command history. Treat a bracketed
paste as one edit, including any trailing newline. Never submit on paste.

#### External editor

On Alt+E, write the draft to a private temporary file and launch
`$VISUAL`, falling back to `$EDITOR`. If neither is set, keep the draft
and explain how to configure one. Release mouse capture and restore normal
terminal modes before handing over the terminal. On return, restore TUI
modes, recheck the window size and redraw.

Import a successful edit as one undoable change for review. Never run it
or add it to history on return. Preserve the original draft and cursor
if launch, editing or reading fails. Remove the temporary file on every
managed return path. The implementation uses a mode 0600 file in a
private directory. Imported CRLF and CR line endings become LF, and tabs
become spaces. Invalid UTF-8 and unsupported control characters leave the
original draft intact.

### Submission and navigation

Submit the same RPN text as the CLI. Keep submission distinct from
evaluating the calculator's `enter` operation.

Continue nested programs, open quoted expressions and explicit trailing
backslashes. Reuse `/show`, `/back` and `/cancel`. Submit a completed draft
once and save one history entry. Preserve the existing undo boundaries
of individual commands and named program calls. On a command error show
which operations completed before the failing token so editing a retry
does not accidentally repeat them.

### Function keys

Match the [desktop shortcuts](../manual/desktop.md#keyboard) in calculation
mode. Reserve each key until its view ships. The CLI keeps its typed
commands and libedit bindings. A program reading keys owns its input.

| Key | View | Action | Phase |
| --- | --- | --- | --- |
| F1 | Help | Explain the current token and offer searchable shortcuts | 1 |
| F2 | Reserved | The desktop uses this for 2nd shift | — |
| F3 | Number base | Choose B, O, D or H for the base, S or R for word size | 4 |
| F4 | Angle mode | Choose D, R or G for degrees, radians or gradians | 4 |
| F5 | Units | Search units and preview a conversion | 4 |
| F6 | Complex | Enter components with E, insert i with I or select the coordinate display | 4 |
| F7 | Matrix | Open matrix operations and the Matrix Writer | 8 |
| F8 | Statistics | Inspect ΣDAT, select columns and a model, and run analyses | 4 |
| F9, F10 | Reserved | Leave open for future views | — |
| F11 | Stack Inspector | Browse levels starting at x and inspect the stored value | 3 |
| F12 | Settings | Inspect display preferences and calculator modes | 4 |

### Slash command palette

Share the [slash commands](../manual/cli.md#slash-commands) with the CLI.
A standalone slash or matching prefix starts a 500 ms idle timer.
Restart the timer on edits, cancel it on submission and filter immediately
once the palette is visible. Tab requests completion without waiting.

List `/  Division` first. Enter on a bare slash always divides unless
the user selects another item. A complete typed command runs on Enter.
Choosing a suggestion inserts it for review. Require a separate Enter
to run the inserted command. Esc dismisses the palette without changing
the draft. Keep the palette closed for inline division, fractions, units,
ordinary paths and bracketed paste. On continuation lines offer division
and the three draft controls.

After `/run `, the same delay opens a file palette. Tab requests immediate
completion. Show directories with a trailing slash and keep the parent
path intact. Selecting a file fills the draft. A separate Enter runs it.
An exact typed path runs on Enter even if the palette is visible.

After these commands, type a space and pause for 500 ms or press Tab.

| Command | Suggestions |
| --- | --- |
| `/session` | Session commands. Only `help` is available with `--fresh`. |
| `/session use`, `/session delete` | Existing session names, except with `--fresh`. Deletion still requires confirmation. |
| `/full` | `regs`, `results`, `stack` and `vars`. Type a level number to inspect it directly. |
| `/help` | Calculator operations and slash commands with short descriptions or usage syntax. Saved programs and functions are labeled. |

Palette, shortcut and action searches ignore case. Exact names appear
first, then names starting with the query, then names containing it.
The `/help` palette also searches descriptions, usage and examples after
name matches. Try `/help square root`. File suggestions preserve the
directory path and insert the filename with its original spelling.

Type to filter. Enter accepts a suggestion for review. If you've typed
an exact match, Enter runs it directly.

### Keyboard shortcuts and action menu

| Prompt shortcut | Action |
| --- | --- |
| Alt+M | Browse registers and named variables |
| Alt+P | Browse programs and algebraic functions |
| Alt+S | Manage sessions |
| Ctrl+R | Search history and preview a match |
| Ctrl+O | Open the action menu |
| Ctrl+D | Quit at an empty prompt |

Use `/quit` for an explicit exit in both terminal clients. Preserve
terminal flow control and offer Quit in the action menu.
Expose Alt actions there too for terminals that intercept Meta keys.
Distinguish an Esc-prefixed Alt sequence from a standalone Esc before
canceling a draft. Apply the same draft safeguards to every exit path.

Reserve **Ctrl+P** and **Ctrl+N** for previous and next command history
at the prompt, matching the CLI’s default Emacs-style editing. These keys
bypass movement within a multiline draft. Keep CLI and desktop bindings
unchanged.

- **F1** opens help for the token under the cursor and offers a
  **Keyboard shortcuts** tab. Open that tab directly when there is no
  token. Put **OmaRPN introduction** first in F12 Settings and link it to
  the F1 guide. In the shortcut list, put the current
  view’s bindings first, followed by other views.
- Type to filter by key, action or view. Match case-insensitively and
  accept both `Ctrl+P` and `^P`. Show the key, action and applicable
  context together. A search for `copy` should find **Y** in the stack
  browser. A search for `Enter` should distinguish submission, accepting
  a search match and duplicating a stack value.
- Use arrows or Page Up/Down to browse results. Help is read-only.
  **Esc** clears a nonempty filter first, then returns to the original
  view with its draft, cursor and selection intact.
- **Ctrl+O** opens a searchable menu of actions available in the current
  context. **Enter** invokes the highlighted action with its usual
  confirmations. Include **Keyboard shortcuts** for terminals that
  intercept F1. Offer **Actions** from F1 if Ctrl+O is unavailable.

Build the reference, menu and context-sensitive footer hints from the
same binding list. Show only implemented features. Keep the footer short,
prioritizing the active view’s main action and how to return. While a
program owns input, preserve its key handling.

Do not take over
**Super**, **Ctrl+Z** job control, **Ctrl+Y** yank or the terminal's copy
and paste shortcuts. Offer undo and redo through existing commands and
the action menu. Keyboard operation must cover every action.

**Esc** backs out one layer. Returning to the input restores its draft.
Opening a view never submits the draft. Use arrows and Page Up/Down
inside lists. Enable single-letter actions only in a focused browser,
outside filter fields. Confirm destructive actions with the object name
and a default of Cancel. Warn before discarding unsaved editor changes.

### Optional Touch Mode

After the first release, prototype tap input on touchscreen hardware with
Foot and another Omarchy terminal. Check whether each terminal reports
taps as mouse clicks with usable cell coordinates through ncursesw.

Offer **Touch Mode** through the Ctrl+O action menu. Leave it off by
default so ordinary terminal selection works. Explain the selection
tradeoff when enabling it. Keep every action available from the keyboard
and provide a tappable way to turn the mode off.

- Enlarge tap targets for stack rows, footer actions, menus and dialogs.
  Tapping a stack row selects that level without changing the stack or draft.
- Offer a collapsible keypad with the desktop key mappings and lavender
  left and cyan right shift legends. Collapse it when space runs short
  to keep the input and active stack level visible.
- In Touch Mode, dragging scrolls instead of selecting text. Keep this
  behavior consistent for fingers and mice when the terminal reports both
  as mouse events. Test drag scrolling and swipe to undo where terminals report
  motion reliably. Keep explicit controls for both actions and require
  no multitouch gestures.

## Views and stack effects

### Stack and precision

#### Phase 3 milestones

| Milestone | Deliverable | Acceptance check |
| --- | --- | --- |
| 3A | F11 stack browser and action menu entry | Navigate a full stack, resize and return to the original draft and cursor |
| 3B | Expandable precision inspector | Distinguish rounded and stored text, including fractions, units and words |
| 3C | Atomic pick, roll and confirmed delete | Preserve typed operands and LAST X, undo once, handle a full stack |
| 3D | Y copies stored text | Verify clipboard success, failure and selectable fallback without changing the stack |
| 3E | Mouse selection and native mode | Check visible text, numbers, lines, cancellation, SSH and terminal restoration |
| 3F | [Structured array inspection](#phase-3f-structured-array-inspection) | Inspect a cell across all three frontends and copy its stored value without changing the stack |

F11 selects X initially. **↑** moves to the next deeper level. Home and
End select the deepest level and X respectively. Space expands the
inspector. Show type, displayed value and wrapped stored text. Include
fraction labels, unit suffixes, word base and width where applicable.

| Action | Effect |
| --- | --- |
| Enter | Duplicate the selected value using `pick` |
| R | Move it to X using `roll` |
| Y | Copy its full stored representation |
| D | Delete the selected level after confirmation |
| Esc | Leave the stack and undo history untouched |

Viewing, scrolling and copying have no stack effect. Implement an indexed
mutation as one engine transaction. Pushing the index as an ordinary
user entry would cost an extra undo step and fail on a full stack. A full
stack must reject duplication but still allow a valid move. Arbitrary
level deletion needs shared backend support and regression tests.

#### Phase 3F. Structured array inspection

**Complete.** Matrices and vectors have a read-only grid in the desktop and
terminal stack inspectors, with aligned tables in interactive CLI reports.
Keep bracket notation available for copying, serialization and interchange.

**Shared model.** Extend the backend inspection API with shape, type and
row-major cells. Supply both formatted and stored values directly from
the engine. Use one-based coordinates. Show vectors as one numbered row
with a single element index and preserve their vector type on copy.
Inspection, navigation and copying leave the draft, stack, LAST X and
undo/redo history untouched.

**TUI.** F11 shows a compact grid preview for the selected array. Space
opens the grid at the first cell. Use the existing rounded frames and
reverse video for the selection. Brackets below mark the selected cell.

```text
╭─ Matrix · Level 3 ──────────────────────── 3 × 4 ─╮
│           1           2           3           4   │
│  1     1.25        3.14           0          -2   │
│  2        8       [1/3]          12        0.25   │
│  3       -4           0           1           6   │
╰───────────────────────────────────────────────────╯
╭─ Cell [2,2] ─────────────────────────── Fraction ─╮
│ Exact      1/3                                    │
│ Decimal    0.333333333333333333333333333333333333 │
│            3333333333333333333333333333           │
╰───────────────────────────────────────────────────╯
 ↑↓←→ Navigate   Y Copy cell   Esc Back
```

Arrow keys move the selection. Keep headers visible, accent the selected
row and column labels, and show visible ranges when scrolling in either
direction. Right-align numbers in automatically sized columns. Abbreviate
long values only in the grid. Wrap the stored value in the cell pane and
allow scrolling for full precision. For fractions show the exact form and
decimal equivalent. Keep the selected cell visible through resizes.

Inside the grid, Y copies the stored cell, A copies the whole array, T copies
the table as TSV and Esc returns to the same stack level. In the stack
browser, Y still copies the entire array.
Keep pick, roll and delete in the browser so grid navigation cannot
mutate the stack.

**Desktop.** Use the same grid and cell detail in the existing Stack
Inspector dialog. Support tap to select, swipe to scroll and keyboard
navigation. Keep the selection and copy controls accessible at 292 × 440.
Offer **Copy cell**, **Copy matrix** (or **Copy vector**) and **Copy as table**
in both graphical and terminal inspectors. Whole-array copy uses the
full-precision RPN literal. Table copy uses tab-separated stored cells
and one line per row, without headers or layout padding.

**Interactive CLI.** Keep ordinary stack rows compact. On an explicit
`stack` request, label stack level, type and dimensions above a
numbered table. Split wide tables into column groups with repeated row
labels. Preserve full-precision literal output and all existing formats
for scripts, one-shot commands, pipes, `--json` and `--keys`.

| Milestone | Deliverable | Acceptance check |
| --- | --- | --- |
| 3F.1 | Shared backend inspection model | Verify shape, coordinates, exact fractions and hidden digits against stored operands |
| 3F.2 | TUI preview and expanded grid | Navigate both axes, resize to 40 × 10 and return to the draft |
| 3F.3 | Desktop grid and cell detail | Select by touch and keyboard at minimum, default and tall window sizes |
| 3F.4 | Interactive CLI reports | Check alignment and compare batch and machine output byte for byte |
| 3F.5 | Cell, array and TSV copy | Round-trip the literal, verify TSV order and exercise clipboard fallback |
| 3F.6 | Cross-frontend regression tests | Cover vectors, rectangular and large arrays, long values, navigation, resizing and unchanged undo history |

The [Matrix Writer](#matrix-writer) shares the inspector’s viewport and
cursor. The inspector stays read-only while the editor owns a draft.

#### Highlight-to-copy

Highlight-to-copy is enabled in local Wayland sessions when the display
socket, `wl-copy` and terminal mouse tracking are available. It works
independently of Touch Mode. **Ctrl+O → Native selection** releases
capture for the rest of the session. A failed write also releases capture.

| Gesture | What gets copied |
| --- | --- |
| Drag across text | Highlight as the pointer moves and copy the visible selection on release |
| Double-click a number | The entire displayed number, including its sign and exponent |
| Triple-click a line | The whole displayed line without layout padding |
| Y in the stack browser | The full stored value, including digits hidden by rounding |

Keep the clipboard unchanged on a single click, empty selection or
canceled drag. Copy plain text without styling or pane borders. Show
**Copied** briefly in the footer only after the clipboard write succeeds.
On failure, report it and offer native selection.

Use native selection by default over SSH or when mouse tracking or the
Wayland clipboard is unavailable. If Y cannot write to the clipboard,
open the full value in a selectable plain-text view. Never send clipboard
escape sequences automatically.

### Phase 4 milestones

| Milestone | Scope |
| --- | --- |
| 4A | Shared boxed selection, independent preview and confirmation |
| 4B | F3 base and word size |
| 4C | F4 angle and F6 complex coordinates and entry |
| 4D | Alt+M registers and named variables |
| 4E | F5 searchable unit conversion |
| 4F | F8 observations, measures, fits and distributions |
| 4G | F12 shortcuts, display options and defaults |
| 4H | Cross-view tests, documentation and release checks |

### Memory and units

Alt+M separates A–F from named variables. Show type and a value preview.
Enter recalls a copy. Store identifies the destination and confirms
replacement. Restrict purge to supported objects. Preserve register names
and the existing `regs` command.

F5 searches canonical symbols, aliases and categories. For `65_mph`,
selecting `m/s` previews `29.0576_m/s`. Enter commits conversion and Esc
cancels. Use the engine for preview and validation. Keep incompatible units
disabled with an explanation. Preview operations must leave LAST X,
LASTARG, statistics, memory and undo history intact.

### Statistics (F8)

Read the active session’s ΣDAT matrix and saved analysis settings from
the engine. Each row is an observation. Show the row and column counts,
one-based independent and dependent column numbers, and current fit.
In a narrow tile, scroll the observations horizontally with row numbers
visible. Keep the selected column numbers visible when the data scrolls.

For the [five-observation example](ADVANCED_STATISTICS.md#a-statistics-class-example),
a user can inspect the fit and preview a prediction before pushing it.

```text
Statistics       ΣDAT 5 × 2
X column 1       Y column 2
Model            Linear
Mean             [3 77]
Median           [3 75]
Covariance       16.25
Intercept        57.5
Slope            6.5
Predict Y at 6   96.5
```

- **Data.** Inspect observations, append or remove rows, and recall an
  independent copy with `rclsig`. Distinguish appending with `sig+` from
  replacing with `stosig`. Confirm before replacing or clearing ΣDAT.
  Stack `clear` leaves the data intact.
- **Measures.** Show descriptive statistics across all columns, regardless
  of the selected regression pair. Return a scalar for one column and a
  vector in column order for multiple columns. Explain unavailable measures,
  such as sample variance with fewer than two observations.
- **Relationships and fits.** Select X and Y columns for correlation,
  covariance, fitting and prediction. Offer the engine’s linear, exponential,
  logarithmic, power and best-fit choices. Show the selected model and
  explain invalid domains. Refresh results after data or settings change.
- **Plot (follow-up).** Once the [terminal plotting view](GRAPHICS.md#tui)
  is available, open it with the current columns and fit. Trace individual
  observations and compare models without leaving F8. Keep the numerical
  analysis view usable independently of plotting.
- **Distributions.** Expose supported upper-tail commands with labeled
  stack arguments. These work even with an empty dataset. For `utpn`,
  show mean, variance and threshold in operand order.

Preview on an isolated calculator. Browsing, resizing and Esc must preserve
the live stack, LAST X, LASTARG, ΣDAT, selected columns, model and undo
history. Enter applies the selected command once with its normal stack
effects. For `lr`, check space for both results before pushing the intercept
to level 2 and the slope to X. A failed action leaves both levels intact.

### Phase 5 milestones

See the [shared terminal preferences and browser proposal](TERMINAL_PREFERENCES.md)
for the command reference, persistence rules and verification plan.
Both clients use the [session validation and recovery rules](TERMINAL_PREFERENCES.md#session-validation-and-recovery)
from 5G–5I.

| Milestone | Scope | Acceptance check |
| --- | --- | --- |
| 5A | Shared settings registry, validation and safe persistence | Change one setting while preserving comments and concurrent edits. |
| 5B | Interactive CLI and TUI `/config` commands | Set, inspect, unset, reload and confirm reset across clients. |
| 5C | Completion, highlighting and contextual help | Complete keys, values and session names without writing the file. |
| 5D | F12 persistent preferences | Distinguish live changes from saved defaults and preview before saving. |
| 5E | Command history browser | Filter by text, preserve numbering and load an editable draft. |
| 5F | Results browser | Inspect, copy and recall stored values without re-execution. |
| 5G | Session browser and previews | Reject unsafe paths and refresh stale previews without running startup or changing files. |
| 5H | Session management and Set as default | Set a default without switching. Recover missing sessions without silent recreation. |
| 5I | Safety, integration, documentation and regression tests | Recheck locks and paths. Test external changes, failed writes, draft recovery and cross-client round trips. |

### History, sessions and settings

The History view separates command history from stored results. Ctrl+R
starts a reverse search in commands. Use the Results tab or Ctrl+O →
Results for stored values. Filter either list
without changing its numbering. Enter on a command loads editable text.
Enter on a result recalls its stored value. Label re-execution separately
because random values, time and variables can change. Keep both histories
bounded by the existing configuration.

Alt+S uses [CLI session management](SESSION_MANAGEMENT.md). Mark the active,
default, unnamed and locked sessions separately. Reuse create, switch,
copy, rename and delete semantics, including confirmation and `--full`
copies. Inspect inactive profiles without running startup scripts or
claiming they are unlocked based on a stale list. Recheck the lock when
switching. A failed switch leaves the current workspace intact. Resolve
pending edits before switching to avoid carrying a draft into another
session.

In F12 Settings, list available shortcut rows in function key order, as
on the desktop. Group display preferences below them, just above App
information. Distinguish live calculator modes, per-launch display
preferences and startup defaults. Changing display precision never rounds stored values.
Keep the CLI config file user-managed. Only explicit preference changes
may write it. Preserve comments and unrelated settings.

### Running interactive programs

Give a running program a seven-line, 22-character LCD in the workspace.
Use a rounded Program frame and a separate response box. On short
terminals, drop horizontal borders before sacrificing an LCD row.
Read `Backend::ProgramDisplay` directly. The CLI moves its cursor within
scrollback, while the TUI owns a curses window for the same display.

- Buffer `cllcd` and `disp` changes until a pause. At `wait`, `input` or
  `msgbox`, refresh the panel and clear any rows left from the previous turn.
  Repaint on resize without repeating a command or consuming a key.
- Give the program keyboard focus. Route `key` and `wait` through the same
  HP key mapping as the CLI. Keep poll, timed delay and blocking reads
  distinct. Keep the screen responsive during delays.
- Put prompts and acknowledgements below the LCD. Honor the [input list
  options](../manual/interactive.md#interactive-programs) from `Backend::InputOptions`.
  Show the overwrite cursor when requested and preserve the draft on a
  syntax retry. Keep responses out of shell history. On cancellation or failure, restore workspace focus and
  show the diagnostic. On success, honor the `freeze` mask until the next
  submission. One game invocation produces at most one history entry.

Test with [Echo Hunt](../examples/echohunt.rpn) and
[Blackjack](../examples/blackjack.rpn). Scan twice, resize during a wait,
then quit. Verify the final frame stays visible and the command editor
receives the next key. Also test a cancelled text prompt and a timed redraw.

### Program editor and debugger

Alt+P shows named RPN programs and algebraic functions in the active session.
Enter opens the viewer, E edits, Ctrl+O saves and Ctrl+R tests on a copy.
R in the viewer runs the saved name on the live stack. Ctrl+T starts the debugger.
While paused, Tab cycles through the test stack, locals, frames, LCD and
source. The sketch below combines these views.

```text
  PROGRAMS    hypotenuse    modified                 TEST STACK
  ─────────────────────────────────────────────────────────────
    1  <<                                            Y 2     3
    2    -> a b                                      X 1     4
    3    <<
    4      a square                                  LOCALS
    5      b square                                  a       3
    6      +                                         b       4
    7      sqrt
    8    >>
    9  >>
  ─────────────────────────────────────────────────────────────
  Save definition     Run copy     Step     Breakpoint     Esc
```

Validate the complete draft before replacing a saved definition. Keep the
previous definition on failure. Reconstruct indentation for display from
the canonical program text. Preserve quoted content and command case.
Make clear that the current serializer normalizes whitespace.

#### Shared architecture for Phases 6 and 7

Phase 6 delivers a complete editor and **Run copy** using the existing
evaluator. Phase 7 adds controlled pauses to that same evaluator. The
interfaces below are proposed internal C++ contracts. They introduce no
new RPN words, session format, shell options or desktop shortcuts.

| Owner | Responsibility | Boundary |
| --- | --- | --- |
| `omarpn_core` | Enumerate typed definitions, parse and validate source, apply one atomic edit, execute instructions and expose optional debug events | Owns values, name resolution, execution limits, rollback and undo. No files, terminal input or screen coordinates. |
| `omarpn_terminal` | Filter definitions, associate diagnostics with source, manage isolated runs and drive the debugger | Reusable in headless tests. Only explicit live actions reach the active workspace. |
| `omarpn-tui` | Alt+P, Ctrl+O, editor, focus, confirmation, test output and debug views | Reuse the panel renderer, a separate `Draft`, token styles, inspector and program I/O. Keep the calculator prompt intact. |

**Definition identity.** Start 6A with [Backend::program](../../src/program.cpp)
and the variable registry. Expose a read-only `Definition` with the exact
storage name, kind (RPN or algebraic), canonical source and, for functions,
declared name and ordered parameters. Read the stored type directly.
Exclude plain expressions and other variables. A recalled equation may have
been stored under an alias. Select and invoke by storage name. Display both
names when they differ. Preserve the alias on an ordinary edit.

**Source and diagnostics.** Keep three distinct representations.

1. The editor owns the exact multiline draft, selection, caret, edit undo
   and last saved baseline. Derive dirty state by comparing with that baseline.
2. The engine returns a parsed definition with canonical text, ordered token
   spans and diagnostics. Extend [the tokenizer](../../src/program.cpp) to
   retain offsets and keep `tokenize()` as its text-only projection. Track
   [algebraic terms](../../src/algebra.cpp) inside the quoted source too.
   Use half-open UTF-16 offsets into the input QString. Convert offsets to
   draft indices and terminal cells only in the TUI. Never locate a repeated
   token by searching for its text.
3. Execution refers to an immutable source revision and instruction ordinal.
   Retain the range of tokens consumed by each instruction, including grouped
   literals, bindings and multi-token operations. Map saved code to the
   formatted viewer and a test run to the frozen draft. Editing invalidates
   that draft's diagnostics, test output and breakpoint bindings.

Reuse the engine's delimiter normalization, name checks, program structure
and algebraic grammar. Accept exactly one program literal or quoted function
definition. Reject trailing commands, including slash commands. Validation
must never execute the body. Names resolved at call time can remain unresolved
until execution. Return a localized diagnostic with its range, including
an insertion point for a missing closer. If only a containing expression is
known, highlight that expression. Save canonical text in the current format.
Keep the user's layout while the editor stays open. Reopening reconstructs
indentation because the session stores no original line breaks.

**Editing and saving.** Give the editor its own buffer and undo history.
Enter inserts a newline. Backspace on an empty buffer has no stack effect.
Use the established boxed editor, line numbers, matching delimiters and
contextual actions. Show source and test stack side by side when they fit.
At narrow widths switch panes without losing selection or scroll position.
Esc returns to the previous view. On a dirty close, quit or session switch,
offer Save, Discard and Cancel. Cancel preserves both drafts and their cursors.

Use a typed `DefinitionEdit` operation for create, replace, duplicate, rename
and delete. Carry the expected original definition and active workspace
identity. Recheck both at commit time. Reject stale edits, reserved or invalid
names, and collisions with **any** stored object. Confirm deletion. For an
ordinary function rename or duplicate, change the parsed declaration name.
For an alias, change only the storage name. Never rewrite call sites, strings
or recursive references automatically. Warn that references may need edits.

Validate before mutation, then use the transaction and change detection in
[Backend::execute](../../src/backend.cpp). A rename inserts and removes
within one transaction. A successful change takes one calculator undo step.
A no-op or rejection takes none. No temporary stack slots, even at depth 100.
Preserve LAST X, operands, command history and results. Submit the change
through the workspace and use Phase 5 persistence and recovery. Distinguish
an invalid draft from a valid live change whose disk save is pending. Retrying
a disk save must never apply the edit twice. In `--fresh`, edits stay in memory.

#### Live runs and isolated runs

| Action | Source and initial state | Effect |
| --- | --- | --- |
| Run saved | Selected stored name and active calculator | Explicitly invoke the name once via the ordinary submission path. Preserve normal results, command history, rollback, undo and autosave. |
| Run copy | Valid frozen draft or saved definition and a new copy of the active calculator | Install the candidate in the copy before calling it so nested calls see the candidate. Show the resulting test stack or diagnostic. |
| Debug | Same setup as Run copy | Pause before the first executable instruction. Keep the copy alive until completion, error or Stop. |

Offer Run saved from the browser. A dirty editor offers Run copy, keeping
the distinction visible. Start each test from a fresh snapshot, including
full-precision values, modes, variables and registers. Use a separate
`Backend` restored from `save()` with display preferences applied explicitly.
Fail closed if restoration fails. A test owns no `CliSessions`, startup
script, history writer or file command dispatcher. Never merge test changes
into the live calculator. Release the copy and its callbacks on every exit.

Use [Tui::Program](../../src/tuiprogram.h) for test prompts, waits and LCD
output on the copy. Label test interaction and preserve queued input and
terminal-close handling. Replies stay out of command history. Time, random
draws and human input can differ between independent runs. Isolation protects
calculator state and saved files. It cannot undo a prompt already shown.

#### Debugger execution contract

The current [RPN loop](../../src/program.cpp) keeps scopes, counters, traps
and branch state on the C++ call stack. Algebraic calls recurse through
`evaluateAlgebraic()`. Keep those frames alive during a pause. Start with
an optional synchronous observer scoped to one isolated invocation. A
headless driver can return scripted decisions. The TUI driver services
resize, inspection and debugger input until it returns a decision. Never
re-enter evaluation, edit source or switch sessions inside the callback.
Ordinary execution has no observer and builds no debug snapshots.

- Emit call entry, before-instruction, return and error events with stable
  frame IDs, source revision, instruction range and depth. Capture read-only
  stack and scoped locals on demand, retaining exact values for inspection.
  Distinguish shadowed locals and show inline bindings in their owning frame.
  Skip inactive branches and treat a nested program literal as data until
  invoked. Give anonymous `eval` code its own read-only source view.
- Step into stops at the next executed instruction. Step over waits until
  the current frame advances or returns. Step out waits for its caller.
  Continue stops at the next breakpoint or termination. Consume a pause
  once, allowing a loop to hit the same location on its next iteration.
  Bind a line breakpoint to its first executable instruction and mark
  non-executable lines clearly. Breakpoints are local to the editor session.
- Keep the shared 10,000-instruction budget and depth guard of 32. Pausing,
  inspecting and resizing consume no instructions. Stop and terminal closure
  unwind through a non-catchable cancellation path. Preserve normal
  `iferr` rollback and handler dispatch for recoverable errors. Surface the
  failing frame before unwind and identify whether a handler takes over.
  Never replay earlier instructions to reconstruct a pause.

#### Phase 6 milestones

Implement in order and commit each milestone separately. Keep unfinished
actions out of menus, help and footers. Add localized labels, documentation
and regressions with each visible change.

| Milestone | Deliverable | Acceptance check |
| --- | --- | --- |
| 6A | Typed definition inventory and searchable Alt+P browser | Show programs, functions and aliases only. Rank case-insensitive prefixes before substrings. Preserve exact name selection and the prompt draft across filtering and resize. |
| 6B | Formatted read-only viewer and Run saved | Preserve quoted spaces and case. Verify a live call against typing the name, including failure and undo. |
| 6C | Separate multiline editor and source spans | Match delimiters, indent and undo edits without touching the prompt or stack. Test repeated tokens, Unicode, paste and narrow layouts. |
| 6D | Atomic create, edit, duplicate, rename and delete | Use existing validation from the first writable build. Test collisions, stale source, aliases, a full stack, canceled deletion and one-step undo. |
| 6E | Precise validation and error navigation | Locate broken nesting and malformed functions. Reject trailing input. Retain the draft and the original saved definition on failure. |
| 6F | Isolated Run copy and test stack | Run unsaved code, nested calls and interactive input. Compare live state, pending history and session files before and after success, failure and cancellation. |
| 6G | Recovery, integration and documentation | Exercise dirty exits, failed saves, session switching, restart in both clients, translations and terminal restoration. |

**Implementation.** [Definition discovery](../../src/algebra.cpp) uses the
algebra parser for signatures. [Validation and edits](../../src/backend.cpp)
use the existing transaction boundary. [Run copy](../../src/terminal.cpp)
creates a temporary calculator. [The TUI source view](../../src/tuisource.cpp)
owns the editor and routes interaction through the existing terminal event
queue. The [execution observer](../../src/program.cpp) reports a separate
frame ID for each call, the immutable source and instruction positions.
The [terminal debugger](../../src/terminal.cpp) decides when to pause.
The [paused view](../../src/tuidebug.cpp) maps those positions to the
draft, manages breakpoints and inspects the suspended calculator.

#### Phase 7 milestones

| Milestone | Deliverable | Acceptance check |
| --- | --- | --- |
| 7A | Optional execution observer and headless driver | Compare observed and unobserved execution, including nested functions, loops, errors and limits. |
| 7B | Pause, step into, over, out, continue and stop | Trace nested calls without replay. Count prompt callbacks and verify cancellation escapes `iferr`. |
| 7C | Source gutter, current instruction and breakpoints | Stop on repeated loop visits, skip inactive branches and invalidate stale bindings after edits. |
| 7D | Frame, locals, test stack and LCD inspection | Inspect shadowed bindings, exact fractions and arrays while paused. Preserve focus on resize. |
| 7E | Integration, recovery and documentation | Verify normal and debug runs agree for the same inputs. Exercise terminal closure, recursion limits, caught errors and unchanged live state. |

Use `<< 3 ^ >> cube sto << cube 2 * >> twiceCube sto 3 twiceCube` as a
shared fixture. Expect 54. With 3 on the live stack, edit `twiceCube` to
`<< cube 4 * >>` and choose Run copy. Expect 108 on the test stack and 3
on the live stack. Discard the edit and run the saved name to get 54.
Stepping into `cube` should show 3 on entry and 27 on return.
Use `'diff(a,b)=a-b' define 9 4 diff` to verify parameter order and a
result of 5.

### Matrix Writer

**Complete.** F7 opens the Matrix menu. F8’s **Edit data** action opens
the same [editable grid](../../src/arraygrid.cpp). Both reuse the
[inspector viewport](../../src/tuiscreen.cpp), exact values from
`Backend::readArray` and the [desktop spreadsheet reader](../../src/arraytable.h).
Arrow keys select a cell. Enter edits, Tab advances and Shift+Tab moves
back. Ctrl+O saves. Esc cancels a pending cell or discards the grid.

The [workspace](../../src/tuiworkspace.cpp) keeps edits away from the live
stack and ΣDAT until validation succeeds. A single backend action creates
an array, replaces X or updates the observations. Session persistence and
undo use the same path as other calculator edits. A resize keeps the
selection visible. Closing the terminal discards a pending draft.

#### Phase 8 milestones

| Milestone | Delivered | Acceptance check |
| --- | --- | --- |
| 8A | Shared editable grid and fixed headers | Navigate across row boundaries, inspect exact cells and scroll without moving headers |
| 8B | F7 Matrix Writer and operation previews | Create a vector or matrix, edit X and undo the change |
| 8C | Insert, delete and resize | Preserve the overlap, enforce vector shape and reject more than 1,024 cells |
| 8D | Atomic CSV and TSV paste | Reject ragged rows and invalid cells without changing the draft |
| 8E | F8 dataset editing | Cancel a paste or save in one step while retaining model and column selections |
| 8F | Recovery, shortcuts and documentation | Recover saved values and undo history after terminal closure, preserve prompt text and fit pasted observations |

## Architecture and packaging

Build three independent executables. Each owns its event loop and a local
calculator instance. The TUI links the engine through a shared terminal
library. It never spawns the CLI or parses its output.

```text
omarpn              omarpn-cli             omarpn-tui
Qt Quick            libedit                ncursesw
  │                    │                      │
  │                    └──────────┬───────────┘
  │                        omarpn_terminal
  │                               │
  └───────────────┬───────────────┘
             omarpn_core
          Qt Core · MPFR · GMP
```

### Shared terminal library

`omarpn_terminal` is an internal static CMake target linked to
`omarpn_core`. Keep it usable in tests without a terminal, display server
or desktop session. Neither libedit nor ncursesw belongs in this library.

| Responsibility | Existing source | Shared behavior |
| --- | --- | --- |
| Calculator semantics | [Backend](../../src/backend.h) and [program evaluator](../../src/program.cpp) | Keep arithmetic, types, program execution, rollback, undo grouping and serialization in `omarpn_core` for all three frontends. |
| Configuration | [Config](../../src/terminal.cpp) | Share parsing, validation, defaults and command-line precedence. The shell handles prompt formatting and automatic output depth. The TUI uses its viewport. |
| Command execution | [Evaluation and report requests](../../src/terminal.cpp) | Evaluate one submitted command, identify requested reports and update history and results once. Return structured values and diagnostics to the caller. |
| Automation | [Script and startup handling](../../src/terminal.cpp) | Share file and line diagnostics, startup order, `/run` rollback and script evaluation limits. |
| Sessions and history | [CliSessions and History](../../src/clisessions.cpp) | Share session names, storage paths, locks, switching, retention limits, history expansion and persistence. |
| Input assistance | [Completion, continuation and token roles](../../src/terminalinput.cpp) | Return completion candidates, replacement ranges, token roles and continuation state. Keep escape codes and screen coordinates in the renderer. |
| Help | [Command descriptions](../../src/clihelp.h) | Return usage, examples, notes and saved definitions to both the shell and the help browser. |

For example, when a user enters `65_mph 1_m/s convert`, both frontends submit
the same text. The command handler asks the engine to convert the value,
records one result and saves the session. The CLI prints `X 1  29.0576_m/s`.
The TUI redraws X and its results pane. Resizing or opening the inspector
only reads the existing state. A conversion preview runs on a copy and
never reaches the history or persistence path.

### Frontend boundaries

- **`omarpn-cli`** owns libedit, inline LCD redraws, ANSI escapes,
  the prompt, pipes, positional expressions, `--file`, `--json` and `--keys`.
  Preserve the current output and exit codes for scripts.
- **`omarpn-tui`** owns ncursesw, keyboard focus, the draft buffer, terminal
  cell widths, panels, dialogs and incremental redraws. Render shared token
  roles as curses attributes. A keypress that changes focus never reaches
  the calculator as a command.
- **`omarpn`** keeps Qt Quick, keypad handling and its own desktop profile.
  New operations such as atomic indexed stack deletion belong in the
  shared engine when they define calculator behavior.

### Phase 1A verification

The [terminal fixture](../../tests/terminal_tests.cpp) submits commands
directly through `Terminal::Workspace` and through the CLI in a pseudo-terminal.
It compares stored values, errors and histories. It also checks that a failed
ordinary command retains earlier steps, while a failed `/run` restores the
checkpoint including undo history. The [TUI tests](../../tests/tui.py) exercise both executables through a
pseudo-terminal, including the same named session across processes.
They check the LCD, resize, suspend and resume, action and help filters,
draft preservation, raw history and terminal restoration.

### Session ownership

Keep the existing `omarpn-cli` configuration and state directories as the
canonical locations for both terminal programs. Continue to honor
`--fresh`, `--no-config` and `--no-startup`. Run startup once after restoring
a session. Opening `omarpn-tui --session work` after closing
`omarpn-cli --session work` must restore the stack, modes, variables,
programs, statistics, command history, results and undo/redo timeline.

Only one process may write a session at a time. If `work` is already open,
offer another session, a fresh workspace or exit. Do not take over a lock
or silently create a divergent copy. The two executables can run side by
side in different sessions. Keep focus, panel widths and in-progress edits
out of the shared calculator snapshot.

### Terminal lifecycle

Use the alternate screen, restore cursor visibility and terminal modes on
every managed exit, and handle resize, suspend and resume in the event
loop. Route signals through a safe notification mechanism. Keep terminal
I/O out of signal handlers. Render pasted text and saved names as data.
Bracketed paste inserts a draft for review before execution. Capture mouse
events only for [highlight-to-copy](#highlight-to-copy) or
[Touch Mode](#optional-touch-mode). Touch Mode takes precedence while
active. Restore the previous selection mode when it closes. Choosing
native selection disables both. Release capture on suspend and exit,
including error exits.

### Build and distribution

Ship `/usr/bin/omarpn`, `/usr/bin/omarpn-cli` and `/usr/bin/omarpn-tui`
in the same Arch package on x86-64 and ARM64. Add ncurses as a runtime
dependency when the TUI ships. Link libedit directly to the CLI and
ncursesw directly to the TUI. Neither terminal executable requires Qt
Quick or a running graphical session.

`OMARPN_BUILD_TUI` is a separate CMake option. On a fresh configure,
it defaults to the value of `OMARPN_BUILD_GUI` to preserve the documented
CLI-only build. Discover ncursesw only when the TUI is enabled.

| Build | CMake options | Installed calculators |
| --- | --- | --- |
| Standard | Defaults | Desktop, CLI and TUI |
| Headless | `-DOMARPN_BUILD_GUI=OFF` | CLI |
| Both terminal interfaces | `-DOMARPN_BUILD_GUI=OFF -DOMARPN_BUILD_TUI=ON` | CLI and TUI |
| Desktop without curses | `-DOMARPN_BUILD_TUI=OFF` | Desktop and CLI |

Define both terminal targets before the current GUI-disabled early return
in [CMakeLists.txt](../../CMakeLists.txt). Test each build in a clean directory.
Verify the installed TUI in a pseudo-terminal and keep the CLI smoke test
without a display server.

## Delivery plan

Each phase should leave the ordinary CLI usable and its tests passing.

| Phase | Scope | Acceptance check |
| --- | --- | --- |
| 1 | Separate `omarpn-tui` executable, shared terminal library, screen lifecycle, live stack, input, [program display](#running-interactive-programs), [searchable shortcuts and action menu](#keyboard-shortcuts-and-action-menu), help and resize | Compute `3 4 +`, run Echo Hunt, resize and quit with shell state restored |
| 2 | [Command editor](#command-editor), external editing, completion, highlighting and reverse search | Edit a multiline draft externally, review it, submit once and recall one history entry |
| 3 | Stack browser, [structured array inspection](#phase-3f-structured-array-inspection), full precision, [highlight-to-copy](#highlight-to-copy) and indexed operations | Copy rounded text and full precision separately. Pick, roll and undo without changing hidden digits |
| 4 | Base, angle, units, complex numbers, statistics, memory and settings | Preview conversions and a fit without changing live state, then commit both `lr` results once |
| 5 | [Shared configuration, history, results and sessions](#phase-5-milestones) | Switch and reopen a named CLI session with the correct histories and locks |
| 6 | [Program browser and editor](#phase-6-milestones) | Save a valid definition, reject a broken edit and preserve the original |
| 7 | [Debugger](#phase-7-milestones) | Step through nested calls on an isolated stack with execution limits |
| 8 | Matrix Writer and dataset grid | Edit a rectangular array, cancel a ΣDAT paste and undo a completed dataset edit |
| 9 | [Polish and release readiness](#phase-9-milestones) | Verify keyboard navigation, translations, numerical parity and the package contents |
| 10 | [Scrollable panes](#phase-10-milestones) | Find hidden text and navigate to either end at 40 × 10 |

### Phase 9 milestones

| Milestone | Verification |
| --- | --- |
| 9A. Visual consistency | Panel and menu selection markers agree. The footer reflects the current action and hides unavailable choices. |
| 9B. Navigation | Use Shift+Tab in reverse, and Home and End in lists and wrapped reports. |
| 9C. Compact terminals | Check 40 × 10 in monochrome, including translated shortcuts, long filters, wide characters and resizing. |
| 9D. Client parity | Use the same F7 operations in the desktop and TUI. Check terminal Enter and Backspace against keypad state and undo history. |
| 9E. Help and manual | Search translated shortcuts and follow the [terminal walkthrough](../manual/tui.md). |
| 9F. Performance and packaging | Reuse localized hints until the language changes. Run the test, coverage and numerical suites. Verify that the native package contains all three clients. |

Before publishing, complete the [release checklist](../development/releasing.md),
including package checks on both architectures.

### Phase 10 milestones

**10A. Scroll indicators (complete).** Show hidden row counts, the visible
range and a proportional marker on existing pane borders. Preserve security
warnings, selection and editor keys. Check the first, middle and last page,
resize until everything fits, and verify monochrome and mouse navigation.

## Verification

- For the first release, run the same keyboard-only session in both
  interfaces with `--fresh --no-config`. Enter `3 4 +`, recall it with ↑,
  change `+` to `*` and submit. Type `undo` to restore `7 3 4`, then `redo`
  to restore 12 above 7. Type `/quit` and verify terminal restoration.
  Repeat the exit with Ctrl+D at an empty prompt. Require no function
  keys, action menu or mouse throughout.

- Check Ctrl+P and Ctrl+N from the middle of a multiline draft and verify
  that returning past the newest entry restores the draft and cursor.
  Check that Ctrl+O opens actions without moving through history.
- Check each implemented function key against the desktop table. Verify
  reserved keys leave drafts and state unchanged. Test Alt shortcuts and
  their menu equivalents, standalone Esc, and exit with flow control on
  and off. Verify the terminal settings are restored.
- Search F1 for `copy`, `^P` and `Enter`. Verify context labels, footer
  hints, no-match recovery and Esc behavior. Exercise both fallback paths
  with F1 or Ctrl+O unavailable. Confirm browsing help never runs an action.

- Drive the command editor through a pseudo-terminal with distinct and
  identical Enter and Shift+Enter sequences. Check wrapping, cursor motion,
  history boundaries, canceled searches and completion without submission.
  Paste several complete commands with a trailing newline and undo the
  paste in one edit. Check that stack and calculator undo remain unchanged.
- Use temporary editor scripts to test VISUAL precedence, EDITOR fallback,
  successful edits, failure after writing and cleanup. Check terminal and
  mouse restoration, draft recovery and zero execution until submission.
- With a test clipboard, check drag, double-click and triple-click results
  on rounded numbers, signed exponents and wide characters. Compare Y with
  the stored value. Verify canceled selections leave the clipboard intact,
  failed writes never show **Copied**, and SSH defaults to native selection.
- For Touch Mode, verify one action per tap before and after resizing,
  compare keypad and keyboard results, and check that disabling capture
  restores terminal selection. Test keyboard recovery when taps produce
  no events.
- Use deterministic screen snapshots at 40 × 10, 60 × 16, 80 × 24,
  100 × 24 and 120 × 40. Test empty, single-value and 100-level stacks,
  translated labels, wide characters, long exponents and clipped values.
- Drive the real executable through a pseudo-terminal. Check arrow keys,
  reverse search, Tab, multiline cancellation, paste, resizing while
  editing, suspend/resume, EOF and terminal restoration on error.
- Compare the same expressions through the CLI and TUI at stored precision.
  Include an exact fraction, `1e-63` after cancellation, a unit conversion,
  a failed program and undo/redo after reopening a session.
- Load the five-observation example from the CLI and reopen it in the TUI.
  Check `mean` → `[3 77]`, `lr` → `57.5 6.5` and `6 predy` → `96.5`.
  Compare typed commands with F8, including a canceled preview, a constant
  column and `lr` with only one free stack level. Reopen in the CLI and
  verify observations, column selections, model and undo history.
- Check a migrated one-column session, a rejected ragged paste and undo
  after a multicolumn edit. Verify that recall produces an independent copy.
- Verify lock contention between CLI and TUI, failed session switches,
  startup failure, read-only state directories and fresh-mode isolation.
- Exercise tiled and floating windows with Foot and at least one other
  Omarchy terminal. Check Catppuccin, Catppuccin Latte, Gruvbox, a custom
  palette and monochrome. Confirm keyboard focus without color and test
  switching themes while the calculator is open.
- Build and run the packaged executable on x86-64 and ARM64, including a
  headless test that confirms existing batch output stays byte-for-byte
  compatible.
