# OmaRPN contributor guide

OmaRPN is a scientific RPN calculator for Omarchy. The desktop app (`omarpn`)
and terminal client (`omarpn-cli`) share `omarpn_core`. Read
[README.md](README.md) for CLI syntax, keypad mappings and precision limits. See
[DEVELOPMENT.md](DEVELOPMENT.md) for build dependencies, testing, and releases.

Omarchy is the primary platform. When a portability change conflicts with the
Omarchy experience, adapt the port. Preserve theme and language integration,
keyboard and touch controls, Hyprland behavior, and both native Arch packages.

## Where to make changes

- `src/decimal.cpp` handles MPFR calculations and decimal formatting. Keep arithmetic
  out of QML. Preserve at least 512 bits of working precision and 64 significant
  decimal digits in stored results. Display precision (1–20 significant digits in Automatic mode) affects presentation only.
- `src/backend.cpp` owns number entry, stack operations, memory, statistics,
  undo/redo and session serialization. Put shared calculator behavior here.
- `src/program.cpp` tokenizes RPN input and executes programs. `src/algebra.cpp`
  parses quoted expressions and function definitions. Both use the shared
  backend for arithmetic, rollback, and execution limits.
- `src/cli.cpp` owns shell commands, reports, completion candidates and terminal output.
- `src/clieditor.cpp` owns libedit integration and live syntax highlighting. Keep
  ANSI sequences out of input buffers, history and the shared engine.
- `src/desktopsession.cpp` owns desktop profile locking, autosave and restore.
  Preserve swipe groups with `saveWithHistory()` and keep previews isolated.
- `src/clisessions.cpp` manages interactive sessions, command history and locks.
  Keep session files isolated from batch modes and `--fresh`.
- `src/keypad.cpp` owns shift modes, key interpretation, and display snapshots.
  Keep the engine independent of Qt GUI and desktop services.
- `src/Main.qml` owns layout and shortcuts. Route clicks and keyboard input
  through `src/calculatorview.cpp` using the same physical key IDs. Keep the lavender left and cyan right
  legends visible and update the README when mappings change.
- `src/theme.cpp`, `src/translator.cpp`, and `src/floating.cpp` handle desktop integration.
  Scope floating requests to this process at startup. Respect later manual tiling.
  Avoid changing the user's Hyprland configuration.
- Add translatable UI text with `qsTr()` or `tr()` and update every catalog in
  `src/i18n/`. Register new bundled files in `src/resources.qrc`.

## Adding commands

- Check proposed names, aliases and key assignments against HP 48G/GX conventions.
  Flag potential conflicts to the user before implementing them. Keep `e` for
  exponent entry, `euler` for the constant, `fact` for factorial and `regs` for
  register inspection. Leave `mem` unassigned. The CLI uses `!` for history expansion.
- For commands modeled on an existing calculator, follow the
  [command verification guide](DEVELOPMENT.md#command-verification).
  Cite the reference page in regression tests and document intentional
  extensions in help. Check operand order, result levels and error recovery.
- Keep CLI requests scoped to the CLI and shared engine. Flag any proposed GUI
  changes before adding buttons, shortcuts or menus.
- Register commands in the appropriate list in `src/program.cpp` or in
  `Backend::statisticsKeys`. Check parsing, Tab completion and reserved variable
  names together. Optional quotes around a name must never bypass keyword checks.
- Add `help <command>` in `src/clihelp.h` and document the command in the README.
  Show operand order and verify examples against the executable. In inline stack
  examples, x is on the right. The `stack` report labels x as level 1.

## Calculator behavior to protect

- Level 1 is x and level 2 is y. Test operand order with subtraction, division,
  powers, and roots. Enter duplicates x when entry is idle. SPC never duplicates.
- Preserve the complete `Backend::Value` when copying or recalling an operand,
  including exact fractions, units and word type. Display text can be rounded.
  `pick` copies a level and `roll` moves it. Both consume the depth before counting.
- LAST X records the original x before a successful calculation or conversion.
  Recall, stack manipulation (including `clear`), memory and mode changes leave it
  intact. Undo, redo and session restore include LAST X.
- An invalid operation must preserve the entire calculator state and undo history.
  Test recovery as well as the error message. For new persistent state, update
  `Backend::State`, change detection in `execute()`, and `save()`/`restore()`
  together. Validate restored values and test round trips and older sessions.
- Use independently calculated reference values for numerical tests. Include
  boundary cases such as cancellation, domain errors, and angles near poles.
  Check full precision through copy or a follow-up calculation when display
  rounding could hide a regression.

## Terminal behavior

- For every new command, literal type, or syntax change, audit live CLI highlighting,
  Tab completion, command help, README examples, and raw history preservation.
  Reuse the shared tokenizer, literal parser, and command registries where possible.
  Add interactive `script` regressions in `tests/cli.sh` for valid and malformed
  input, completion where applicable, and history free of ANSI escape sequences.
  Verify that disabling highlighting leaves input and execution unchanged.

- Keep interactive state separate from the desktop session. Use `--fresh` for
  manual experiments or a temporary absolute `XDG_STATE_HOME` to test persistence.
  One-shot arguments, pipes, `--json` and `--keys` must stay isolated.
- Isolate tests from personal settings with a temporary `XDG_CONFIG_HOME`.
  `--fresh` still loads interactive defaults and runs `startup.rpn`. Use `--no-config`
  to skip both files or `--no-startup` to skip only the script.
- Preserve machine output. `--json` emits a final snapshot. `--keys` accepts
  keypad actions and emits one snapshot per input line or one final snapshot
  for command-line arguments. Keep prompts and ANSI escapes out of both.
  Honor `--no-color`, `NO_COLOR` and dumb terminals.
- Command history and calculator undo are independent. Keep the configured number of commands (100 by default),
  skip consecutive duplicates and save raw lines without numbers. Numbers advance
  as entries fall off and restart at 1 when loading the file. Preserve concurrent
  history merging and private file permissions.

## Verification

Run commands from the repository root. Keep generated files under `build/`.

| Command | Purpose |
| --- | --- |
| `bin/build` | Build `build/omarpn` and `build/omarpn-cli` |
| `bin/test` | Rebuild and run CLI, headless and offscreen Qt tests |
| `bin/numeric-test` | [Compare mathematical results](DEVELOPMENT.md#numerical-differential-testing) against independent references |
| `bin/coverage` | Run GCC coverage and enforce 100% line coverage for `backend.cpp`, `decimal.cpp`, `program.cpp`, `algebra.cpp`, and `keypad.cpp` |
| `/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml` | Check QML changes |
| `omarchy agent look app --keys "3 Return 4 +" -- ./build/omarpn` | Preview a calculation offscreen without loading the saved session |

Add engine and GUI regressions in `tests/omarpn_tests.cpp` and CLI regressions in
`tests/cli.sh`. Use the existing `script` pseudo-terminal tests for interactive
behavior. For a CLI-only build, follow the
[headless build instructions](DEVELOPMENT.md#building-another-frontend).
Run `bin/test` after code changes
and `bin/coverage` when changing math or backend behavior. Inspect
`build/coverage/coverage.txt` for file-level results. Line coverage alone does not
establish numerical correctness.

For UI changes, exercise the real window with QtTest keys and clicks. Check the
416 × 572 default, the 292 × 440 minimum, and a taller window. Extra height should
reveal more stack levels. Check shifted legends in both light and dark themes.

The Hyprland event tests bind temporary Unix sockets. If the environment blocks
those calls, report the affected tests separately and leave the assertions intact.
Offscreen tests cannot confirm placement on a live compositor.

## Releases

Follow the [release checklist](docs/RELEASING.md).

Update [ROADMAP.md](ROADMAP.md) with every release before tagging. Move completed
items under the new version, link its GitHub release, and keep unfinished work open.
