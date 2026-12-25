# Full-screen terminal calculator

**Design proposal · Not implemented.** Track progress in the
[terminal roadmap](../../ROADMAP.md#terminal-experience). Build **`omarpn-tui` as a separate executable from phase 1**.
Keep `omarpn-cli` as the interactive shell and batch calculator. Both
terminal programs use the same calculator engine, commands and sessions.

Plan the TUI after [advanced statistics](ADVANCED_STATISTICS.md). From
phase 1, expose the statistics commands available in the shared engine
through typed input. Add the [F5 analysis view](#statistics-f5) in phase 4
and the [dataset grid](#matrix-writer) in phase 8. Complex arrays are
independent of this work because ΣDAT contains real observations.

Keep the stack in view while entering calculations, looking up a value or
editing a program. A user working in a narrow Hyprland tile should be able
to finish the same calculation as someone with a whole monitor available.
The most important screen elements are the current input, X, Y and any
error that needs attention.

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

Starting from the same eight levels, press **F2**, **↑**, **↑** instead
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
gaps, borders and focus indication for the window. Inside it, use a
single thin rule between regions, one column of breathing room at the
edges, short headings and a quiet footer. Leave unused stack rows empty
above the values so the bottom of the stack stays put. Avoid a second
outer frame, a splash screen, a permanent keypad or decorative graphics.

| Element | Terminal treatment | Cue without color |
| --- | --- | --- |
| Surface and ordinary values | Default background and foreground | Right-aligned values |
| Application name and pane headings | Blue, bold for active focus | Active pane label and a visible cursor or selection |
| X and Y | Bold green X, cyan Y, as in the CLI | Fixed `X 1` and `Y 2` labels |
| Secondary metadata | Normal text with subdued rules | Stable placement and whitespace |
| Selected item | Reverse video on the terminal's own colors | Leading `›` and reverse video |
| Commands, numbers, names and units | Cyan, green, yellow and magenta using CLI token roles | Original text, delimiters and unit suffixes |
| Errors and warnings | Red or yellow on the default background | Explicit error text and offending token |
| Shortcut hints | Cyan key names, plain descriptions | Key followed by action |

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

- **Header.** Show the active session, angle, base, word size and total
  stack depth. On narrow screens drop word size first, then shorten the
  session label. Keep `(fresh)` distinct from `(unnamed)`.
- **Stack.** Preserve the CLI's three-column level labels and descending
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

Start in calculation mode. Printable keys always type at the prompt there.
Keep **↑/↓** for command history, **Ctrl+R** for reverse search, **Tab** for
completion, **Ctrl+L** for redraw and familiar line-editing keys. **Enter**
submits the same RPN text as the CLI. Preserve the distinction between
submitting a line and evaluating the calculator's `enter` operation.

Continue nested programs, open quoted expressions and explicit trailing
backslashes. Reuse `:show`, `:back` and `:cancel`. Submit a completed draft
once and save one history entry. Preserve the existing undo boundaries
of individual commands and named program calls. On a command error show
which operations completed before the failing token so editing a retry
does not accidentally repeat them.

| Key in calculation mode | Proposed view | Primary action |
| --- | --- | --- |
| F1 | Help | Explain the token under the cursor or list available actions |
| F2 | Stack | Browse levels and inspect the stored value |
| F3 | Memory | Recall, store or manage a variable |
| F4 | Programs | Run, inspect or edit a definition |
| F5 | Statistics | Inspect ΣDAT, select columns and a model, and run analyses |
| F6 | Units | Search units and preview a conversion |
| F7 | History | Search commands or calculation results |
| F8 | Sessions | Inspect and switch workspaces |
| F9 | Settings | Inspect display preferences and calculator modes |
| F10 | Quit | Save and restore the terminal |

**Shortcut compatibility.** F5 and F6 match the desktop. F1–F4 are
TUI-specific. The desktop uses those keys for settings, second shift,
base and angle. Keep all desktop bindings intact. In the TUI, base and
angle remain available as typed commands and through F9. No calculator
keyword or keypad assignment is added.

Provide a searchable **Ctrl+P** action menu for terminals that intercept
function keys. Show the same actions in F1 help. Do not take over
**Super**, **Ctrl+Z** job control, **Ctrl+Y** yank or the terminal's copy
and paste shortcuts. Offer undo and redo through existing commands and
the action menu. Keyboard operation must cover every action.

**Esc** backs out one layer. Returning to the input restores its draft.
Opening a view never submits the draft. Use arrows and Page Up/Down
inside lists. Enable single-letter actions only in a focused browser,
outside filter fields. Confirm destructive actions with the object name
and a default of Cancel. Warn before discarding unsaved editor changes.

## Views and stack effects

### Stack and precision

F2 selects X initially. **↑** moves to the next deeper level. Home and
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

Use the terminal's normal text selection where possible. Offer clipboard
integration only when supported and explicitly invoked. If unavailable,
open a selectable plain-text view. Avoid sending clipboard escape sequences
automatically, particularly over SSH.

### Memory and units

F3 separates A–F from named variables. Show type and a value preview.
Enter recalls a copy. Store identifies the destination and confirms
replacement. Restrict purge to supported objects. Preserve register names
and the existing `regs` command.

F6 searches canonical symbols, aliases and categories. For `65_mph`,
selecting `m/s` previews `29.0576_m/s`. Enter commits conversion and Esc
cancels. Use the engine for preview and validation. Keep incompatible units
disabled with an explanation. Preview operations must leave LAST X,
LASTARG, statistics, memory and undo history intact.

### Statistics (F5)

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
- **Distributions.** Expose supported upper-tail commands with labeled
  stack arguments. These work even with an empty dataset. For `utpn`,
  show mean, variance and threshold in operand order.

Preview on an isolated calculator. Browsing, resizing and Esc must preserve
the live stack, LAST X, LASTARG, ΣDAT, selected columns, model and undo
history. Enter applies the selected command once with its normal stack
effects. For `lr`, check space for both results before pushing the intercept
to level 2 and the slope to X. A failed action leaves both levels intact.

### History, sessions and settings

F7 separates command history from stored results. Filter either list
without changing its numbering. Enter on a command loads editable text.
Enter on a result recalls its stored value. Label re-execution separately
because random values, time and variables can change. Keep both histories
bounded by the existing configuration.

F8 uses [CLI session management](SESSION_MANAGEMENT.md). Mark the active,
default, unnamed and locked sessions separately. Reuse create, switch,
copy, rename and delete semantics, including confirmation and `--full`
copies. Inspect inactive profiles without running startup scripts or
claiming they are unlocked based on a stale list. Recheck the lock when
switching. A failed switch leaves the current workspace intact. Resolve
pending edits before switching to avoid carrying a draft into another
session.

F9 distinguishes live calculator modes, per-launch display preferences and
startup defaults. Changing display precision never rounds stored values.
Keep the CLI config file user-managed. Show which setting controls each
default and avoid silently rewriting comments or unrelated settings.

### Running interactive programs

Give a running program a seven-line, 22-character LCD in the workspace.
Use the CLI's cyan border and keep a plain border when color is disabled.
Read `Backend::ProgramDisplay` directly. The CLI moves its cursor within
scrollback, while the TUI owns a curses window for the same display.

- Buffer `cllcd` and `disp` changes until a pause. At `wait`, `input` or
  `msgbox`, refresh the panel and clear any rows left from the previous turn.
  Repaint on resize without repeating a command or consuming a key.
- Give the program keyboard focus. Route `key` and `wait` through the same
  HP key mapping as the CLI. Keep poll, timed delay and blocking reads
  distinct. Keep the screen responsive during delays.
- Put prompts and acknowledgements below the LCD. Honor the [input list
  options](../../README.md#interactive-programs) from `Backend::InputOptions`.
  Show the overwrite cursor when requested and preserve the draft on a
  syntax retry. Keep responses out of shell history. On cancellation or failure, restore workspace focus and
  show the diagnostic. On success, honor the `freeze` mask until the next
  submission. One game invocation produces at most one history entry.

Test with [Echo Hunt](../examples/echohunt.rpn) and
[Blackjack](../examples/blackjack.rpn). Scan twice, resize during a wait,
then quit. Verify the final frame stays visible and the command editor
receives the next key. Also test a cancelled text prompt and a timed redraw.

### Program editor and debugger

F4 shows named RPN programs and algebraic functions in the active session.
Start with read-only browsing and running. Add an editor with line numbers,
matching delimiters, indentation and localized validation errors.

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

The later debugger needs a resumable execution interface in the engine.
Show the current instruction, call frames, locals and test stack. Step,
continue and stop must share normal recursion and instruction limits.
Use an isolated copy for debugging. Never replay a program from the start
to simulate stepping, since that would repeat side effects and redraw
random inputs. Running on the live stack remains a separate explicit
action with normal rollback and undo semantics.

### Matrix Writer

Share one grid between [matrix editing](VECTORS_AND_MATRICES.md) and
F5’s **Edit data** action. Reuse the engine’s array parser, one-based
coordinates and precision rules. Arrows select a cell, Enter edits, Tab
advances and Esc cancels. Keep row and column headers visible while
scrolling. Use the shared CSV/TSV reader for pasted rows.

Edit a draft of ΣDAT. Validate every row, the rectangular shape and the
real-cell restriction before committing one undoable edit. Identify the
row and column of an invalid cell. Apply the engine’s column-selection
rules when the width changes. Canceling preserves the original observations,
column selections and model. Until TUI phase 8, use typed commands or the F5
data actions to update ΣDAT.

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

Introduce `omarpn_terminal` as an internal static CMake target linked to
`omarpn_core`. Keep it usable in tests without a terminal, display server
or desktop session. Neither libedit nor ncursesw belongs in this library.

| Responsibility | Existing source | Shared behavior |
| --- | --- | --- |
| Calculator semantics | [Backend](../../src/backend.h) and [program evaluator](../../src/program.cpp) | Keep arithmetic, types, program execution, rollback, undo grouping and serialization in `omarpn_core` for all three frontends. |
| Configuration | [Config in cli.cpp](../../src/cli.cpp) | Share parsing, validation, defaults and command-line precedence. The shell handles prompt formatting and automatic output depth. The TUI uses its viewport. |
| Command execution | [CLI evaluation and reports](../../src/cli.cpp) | Evaluate one submitted command, identify requested reports and update history and results once. Return structured values and diagnostics to the caller. |
| Automation | [Script and startup handling](../../src/cli.cpp) | Share file and line diagnostics, startup order, `:run` rollback and script evaluation limits. |
| Sessions and history | [CliSessions and History](../../src/clisessions.cpp) | Share session names, storage paths, locks, switching, retention limits, history expansion and persistence. |
| Input assistance | [Completion and draft handling](../../src/cli.cpp), [token colors](../../src/clieditor.cpp) | Return completion candidates, replacement ranges, token roles and continuation state. Keep escape codes and screen coordinates in the renderer. |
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

### Extraction order

1. Move configuration, help lookup, completion and token classification
   into pure functions. Pass the current names, session and draft context
   explicitly. Today `complete()` in `cli.cpp` uses editor globals, while
   `paint()` in `clieditor.cpp` combines classification with ANSI rendering.
2. Separate the `evaluate`, `runScript` and `startup` closures from printing.
   Record the failing token and script location in the result. Preserve
   partial progress for ordinary command lines and whole-script rollback
   for `:run`. Test both paths before switching the CLI over.
3. Remove direct `CliEditor::remember`, `resetHistory` and `read` calls
   from `CliSessions`. Notify the frontend after history changes. Return
   deletion confirmation requests to the caller. Recheck the target and
   lock when the user confirms. A cancelled dialog leaves files untouched.
4. Link the existing CLI and the first TUI executable against these shared
   services. Keep all existing CLI tests passing during extraction. Add a
   noninteractive fixture that submits identical command sequences through
   both adapters and compares stored values, errors and history counts.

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
Bracketed paste inserts a draft for review before execution. Avoid mouse
capture in the initial release so ordinary terminal selection works.

### Build and distribution

Ship `/usr/bin/omarpn`, `/usr/bin/omarpn-cli` and `/usr/bin/omarpn-tui`
in the same Arch package on x86-64 and ARM64. Add ncurses as a runtime
dependency when the TUI ships. Link libedit directly to the CLI and
ncursesw directly to the TUI. Neither terminal executable requires Qt
Quick or a running graphical session.

Propose `OMARPN_BUILD_TUI` as a separate CMake option. On a fresh configure,
default it to the value of `OMARPN_BUILD_GUI` to preserve the documented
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
| 1 | Separate `omarpn-tui` executable, shared terminal library, screen lifecycle, live stack, input, [program display](#running-interactive-programs), help and resize | Compute `3 4 +`, run Echo Hunt, resize and quit with shell state restored |
| 2 | Editing, completion, highlighting, multiline drafts and reverse search | Define and recall a multiline program as one history entry |
| 3 | Stack browser, full precision, copy and indexed operations | Pick, roll and undo without changing hidden digits |
| 4 | Memory, statistics, units and settings | Preview conversions and a fit without changing live state, then commit both `lr` results once |
| 5 | Result history and session browser | Switch and reopen a named CLI session with the correct histories and locks |
| 6 | Program browser and editor | Save a valid definition, reject a broken edit and preserve the original |
| 7 | Debugger | Step through nested calls on an isolated stack with execution limits |
| 8 | Matrix Writer and dataset grid | Edit a rectangular array, cancel a ΣDAT paste and undo a completed dataset edit |

For the first release, prioritize **phases 1–3**, with the remaining
views accessible through existing typed commands where available. Show
only implemented actions in the footer and help. Decide the release number
after keyboard and resize testing on both architectures.

## Verification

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
  Compare typed commands with F5, including a canceled preview, a constant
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
