# OmaRPN contributor guide

OmaRPN is a scientific RPN calculator for Omarchy. The desktop app (`omarpn`),
CLI (`omarpn-cli`) and TUI (`omarpn-tui`) share `omarpn_core`. Both terminal
clients use `omarpn_terminal`. Start with the [README](README.md) and the
[CLI](docs/manual/cli.md) and [TUI](docs/manual/tui.md) manuals. See
[DEVELOPMENT.md](docs/development/DEVELOPMENT.md) for build dependencies, testing, and releases.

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
- `src/terminal.cpp` and `src/terminalinput.cpp` share interactive commands,
  evaluation, completion and highlighting. Keep filesystem access in the
  frontend libraries. Use `src/transfer.cpp` for terminal imports and exports.
- `src/cli.cpp` owns CLI option handling and output. `src/shellcompletion.cpp`
  serves the shell completion protocol for both terminal clients.
- `src/tui.cpp` runs the event loop. Route actions through `src/tuiworkspace.cpp`,
  edit drafts in `src/tuieditor.cpp` and keep ncurses input, drawing and
  terminal restoration in `src/tuiscreen.cpp`. Keep shortcuts, available actions
  and footer hints aligned in `src/tuimenu.cpp`.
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
  legends visible and update the [desktop manual](docs/manual/desktop.md) when mappings change.
- `src/theme.cpp`, `src/translator.cpp`, and `src/floating.cpp` handle desktop integration.
  Scope floating requests to this process at startup. Respect later manual tiling.
  Avoid changing the user's Hyprland configuration.
- Add translatable UI text with `qsTr()` or `tr()` and update every catalog in
  `src/i18n/`. The TUI and desktop share `src/catalogs.qrc`. Register new
  desktop assets in `src/resources.qrc`.

## Adding commands

- Check proposed names, aliases and key assignments against HP 48G/GX conventions.
  Flag potential conflicts to the user before implementing them. Keep `e` for
  exponent entry, `euler` for the constant, `fact` for factorial and `regs` for
  register inspection. Leave `mem` unassigned. The CLI uses `!` for history expansion.
- For commands modeled on an existing calculator, follow the
  [command verification guide](docs/development/DEVELOPMENT.md#command-verification).
  Cite the reference page in regression tests and document intentional
  extensions in help. Check operand order, result levels and error recovery.
- Keep CLI requests scoped to the CLI and shared engine. Flag any proposed GUI
  changes before adding buttons, shortcuts or menus.
- Register commands in the appropriate list in `src/program.cpp` or in
  `Backend::statisticsKeys`. Check parsing, Tab completion and reserved variable
  names together. Optional quotes around a name must never bypass keyword checks.
- Add interactive `/help <command>` in `src/clihelp.h` and update the relevant manual chapter.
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

- Preserve bare `/` for division and the TUI palette's 500 ms pause. Tab opens
  completion immediately. Check the CLI and TUI for matching suggestions and
  preserve case when inserting names. Keep `/quit` and Ctrl+D at an empty prompt.
- At an idle prompt Enter duplicates X and Backspace drops X. Repeated Backspace
  while erasing a draft must stop before touching the stack. Keep the shared
  guard and test both clients.
- Check F11 inspection, cell widths, resize recovery below 40 × 10 and terminal
  restoration after cancellation. Isolate the clipboard in tests. SSH uses a
  selectable fallback. Use the login session for live checks. Avoid starting
  a second Hyprland portal under a test compositor.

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

## Model requests and retrieval

- Keep CLI and TUI behavior aligned. Use `src/llm.cpp` and `src/llmtransport.cpp`
  for provider requests, `src/unitdecision.cpp` for classification and
  `src/solver.cpp` for proposed calculations. Keep startup, completion, help,
  settings changes and status checks local.
- Keep question consent separate from model listing and diagnostic approval.
  Store only the credential environment variable name. On provider or URL
  changes, including reloads, clear the binding and auxiliary models and
  tell the user what changed. Test country and currency sharing independently.
  See [model settings and privacy](docs/manual/models.md).
- Treat model output and local RPN edits as untrusted. Capture a
  `Restricted::Target` before submitting the request. Evaluate with the Story
  profile in isolation and preview only a single valid real result. On explicit
  approval, check `accept` on the original target. Test cancellation, stale
  replies and repeated acceptance. See [restricted calculations](docs/development/DEVELOPMENT.md#restricted-calculations).
- Keep the reviewed operations in `src/restricted.cpp` separate from worked
  examples in `src/knowledge.json`. In `src/retrieval.cpp` and `src/vectorcache.cpp`,
  preserve compatible caches across upgrades and protect active catalogs
  during eviction. Keep verification read-only. Test interrupted builds,
  damaged entries and repair of a healthy cache without provider calls.

## Documentation

Use “Mac” for the computer and “macOS” for the operating system. Omit
specific Mac models and personal-use references from project documentation,
proposals and commit messages.

Keep the README focused on capabilities, screenshots and launch commands
(desktop, TUI, CLI), installation, the Omarchy launcher, a first calculation,
manual links and credits. Put detailed examples, settings and troubleshooting
in [the manual](docs/manual/README.md) and contributor workflows in
[docs/development](docs/development/DEVELOPMENT.md). When moving a guide,
check incoming links, relative links, the source archive and the CMake install.

## Proposal milestones

Commit each completed milestone separately. Start the commit subject with the
proposal, phase and milestone separated by periods, followed by a short summary.
For example, use `LLM.1.1A Define restricted operation profiles`.

## Verification

Run commands from the repository root. Keep generated files under `build/`.

| Command | Purpose |
| --- | --- |
| `bin/build` | Build desktop, CLI and TUI executables |
| `bin/test` | Rebuild and run shared terminal, CLI, TUI, completion, headless and offscreen Qt tests |
| `bin/sanitize` | Run the suites with address, leak and undefined behavior checks |
| `bin/numeric-test` | [Compare mathematical results](docs/development/DEVELOPMENT.md#numerical-differential-testing) against independent references |
| `bin/coverage` | Run GCC coverage and enforce 100% line coverage for `backend.cpp`, `decimal.cpp`, `program.cpp`, `algebra.cpp`, `restricted.cpp`, and `keypad.cpp` |
| `/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml` | Check QML changes |
| `omarchy agent look app --keys "3 Return 4 +" -- ./build/omarpn` | Preview a calculation offscreen without loading the saved session |

Add engine and GUI regressions in `tests/omarpn_tests.cpp`, shared terminal
checks in `tests/terminal_tests.cpp`, CLI cases in `tests/cli.sh` and TUI
pseudo-terminal cases in `tests/tui.py`. Check shell integrations with
`tests/completion.py` and `tests/shell_completion.py`. For a CLI-only build, follow the
[headless build instructions](docs/development/DEVELOPMENT.md#building-another-frontend).
Full assistant testing needs [sqlite-vec](docs/manual/models.md#retrieval-diagnostics).
Run `build/omarpn_llm_driver --check-vec` after building. Check that
`llm-conversation-cli` and `llm-conversation-tui` actually ran in the test,
coverage and sanitizer suites. Native package jobs intentionally omit the
extension to exercise recovery. Keep coverage thresholds intact.

Run `bin/test` after code changes
and `bin/coverage` when changing math or backend behavior. Inspect
`build/coverage/coverage.txt` for file-level results. Line coverage alone does not
establish numerical correctness.

For UI changes, exercise the real window with QtTest keys and clicks. Check the
416 × 620 default, the 292 × 440 minimum, and a taller window. Extra height should
reveal more stack levels. Check shifted legends in both light and dark themes.

Use `tests/llm_tests.cpp` for shared model behavior, `tests/knowledge.cpp` for
bundled examples and `tests/llm.py` for both terminal clients. Isolate config,
state and cache directories. Use loopback providers in automated tests.
Live [solver evaluations](docs/development/llm-evaluation.md) are opt-in and
stay outside CI. List cases offline with `bin/llm-test --quality --list`.

Hyprland event tests use temporary Unix sockets and model tests use loopback
sockets. If the sandbox blocks them, rerun with socket access when permitted.
Report any tests still blocked separately and leave the assertions intact.
Offscreen tests cannot confirm placement on a live compositor.

## Releases

Follow the [release checklist](docs/development/releasing.md) in order.
Keep each request scoped to the authorized phase.

- [**Phase 0**](docs/development/releasing.md#phase-0--release-readiness-review)
  freezes scope, checks usability, consistency and upgrades, reviews the
  previous retrospective and screenshots, and records readiness for Phase A.
- **Phase A** prepares the version, roadmap, installation links and preflight.
- **Phase B** opens the PR early and runs local qualification alongside
  native CI. Record evidence and resolve failures before merging.
- **Phase C** merges the reviewed head, verifies main and tags the verified
  commit. The tag publishes automatically. Check the protected container
  deployment, published assets and anonymous pulls. Record the signed index
  digest and release revision together. After verification, write the
  [release retrospective](docs/development/releasing.md#write-the-release-retrospective)
  on the next development branch and link it from the roadmap.

Update [ROADMAP.md](ROADMAP.md) with every release before tagging. Move completed
items under the new version, link its GitHub release, and keep unfinished work open.
