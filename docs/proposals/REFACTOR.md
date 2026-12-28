# OmaRPN source organization and refactoring

**Proposed · Unscheduled** · [Roadmap](../../ROADMAP.md#source-organization-and-maintainability) · [All proposals](README.md)

Start after the current [macOS qualification work](CROSS_PLATFORM.md).
Audit the architecture, then make the source tree reflect the responsibilities
that already exist. Decide which internals to change once the audit shows
where a routine change costs the most or risks a regression.

A contributor fixing terminal completion should be able to find the shared
implementation, see which clients use it and run the relevant tests. A change
to one mathematical operation should be verifiable independently of session
storage and screen drawing. Use these tasks to judge the result.

## Scope and constraints

Keep the existing executables, build options, installation paths, command
syntax, output, shortcuts, resource URLs and saved data compatible. Preserve
Omarchy as the primary platform, both native Arch packages and the headless
builds. Keep new features and behavior fixes in separate changes.

Each milestone gets a separate, independently revertible commit. Use subjects
such as `REFACTOR.1.2 Reorganize sources by responsibility`. Keep each commit
buildable. If a move breaks a consumer, fix the paths in that milestone or
revert the move before extracting code. Avoid unrelated formatting changes.

## Phase 1 — Establish boundaries and reorganize sources

### 1.1 Audit and baseline

- [ ] Record the revision, toolchain, build options and test results under
  `docs/development/`. Map CMake targets, include dependencies, shared headers,
  resource consumers and platform-specific calls. Include optional MCP builds.
- [ ] Trace a command from parsing through execution, help, completion and
  highlighting. Trace a session from CLI save to TUI restore and an assistant
  proposal from consent to acceptance. Identify duplicated decisions and
  intentional differences between clients.
- [ ] Measure clean build time and incremental rebuilds after touching a core
  header and a TUI implementation file. Record the commands, parallelism and
  environment so later comparisons use equivalent conditions.
- [ ] Rank findings by frequency of change, affected clients, regression risk
  and effort. Give each candidate a concrete example, test plan and reason
  to proceed or leave it alone. Agree on ownership of ambiguous headers
  before moving them.

**Exit when** the baseline is reproducible, existing failures are identified
and every source has a proposed home. File length alone does not justify a split.

### 1.2 Move sources by responsibility

Keep filenames and target membership stable. Move headers with their
implementations. The following examples show the intended ownership.

| Directory | Responsibilities and examples |
| --- | --- |
| `src/core/` | Backend, decimal arithmetic, programs, algebra, restricted evaluation and keypad |
| `src/desktop/` | Desktop entry point, view, desktop sessions, theme, floating behavior and resources |
| `src/desktop/qml/` | Main window, key reference, array inspector and Matrix Writer |
| `src/terminal/` | Shared input, configuration, shell completion, transfers, array grid and `clisessions.cpp` |
| `src/cli/` | CLI entry point, libedit integration, command help and HP 48 support |
| `src/tui/` | Event loop, workspace, editor, panels, menus, screen and other TUI sources |
| `src/assistant/` | Providers, transport, prompts, solver, unit decisions, retrieval, vector cache and knowledge resources |
| `src/i18n/` | Shared translator, catalogs and `catalogs.qrc` for the desktop and TUI |
| `src/mcp/` | Existing MCP server and its build definitions |

Keep project-wide files such as `version.h` at the source root. The assistant
continues to build as part of `omarpn_terminal`. Shared session code stays
available to both clients regardless of its historical filename.

- [ ] Update target source lists, includes, test fixtures, scripts, CI,
  packaging, source archives, contributor instructions and documentation links
  in the same commit. Search tracked files for old paths, including QML lint
  commands and the standalone solver test target.
- [ ] Preserve Qt resource aliases for QML, the icon template, translations
  and knowledge data. Check both embedded and filesystem access to
  `knowledge.json`.
- [ ] Update `bin/coverage` for nested object directories. Confirm that every
  previously reported source still appears and all six enforced files pass.
- [ ] Run the full verification below from clean build directories. Check
  the diff with rename detection and explain every edit beyond path changes.

**Exit when** the same targets, test inventory, resources and installed files
are present and the move introduces no behavior changes.

### 1.3 Simplify build definitions and includes

Group source lists by owner. Use target-scoped include paths and explicit
cross-directory includes such as `"core/backend.h"`. Keep GUI, ncurses and
provider dependencies out of the engine. Introduce a separate library only
when the audit identifies a dependency or independent build it would improve.
Compare the build graph and rebuild measurements with 1.1.

### 1.4 Review names

Consider removing redundant prefixes where the directory supplies enough
context. Check ambiguous basenames in editor searches, diagnostics, coverage
and platform builds. Keep names that help distinguish clients. Record the
convention in the contributor guide and apply any renames separately from
logic changes.

### 1.5 Organize tests

Group tests by the components they exercise when that makes a suite easier
to find or run. Start with one suite. Keep cross-client scenarios together
and share fixtures only where setup is genuinely common. Preserve CTest
names, discovery, direct script invocation and temporary directory isolation.
Compare collected cases and skipped tests before extending the pattern.

## Phase 2 — Reduce repeated decisions

Proceed only with findings supported by 1.1. For each extraction, add
regressions for existing behavior first, then move one responsibility and
show which duplicated decision or dependency was removed.

- **2.1 Command metadata.** Pilot one command family. Check whether parsing,
  reserved names, completion, highlighting and help can share names and
  aliases. Keep restricted operation approvals explicit and independent of
  discovery. Adding a command must never implicitly authorize it for model use.
- **2.2 Shared terminal behavior.** Pick a duplicated CLI and TUI action.
  Share its state transition while retaining client-specific input, rendering
  and terminal restoration. Exercise both clients through pseudo-terminals.
- **2.3 Platform boundaries.** Isolate an observed platform difference near
  the relevant filesystem, process or terminal call. Verify native Omarchy
  behavior and the affected port before expanding the pattern.

## Phase 3 — Simplify complex components

| Milestone | Candidate change | Evidence required |
| --- | --- | --- |
| 3.1 Backend | Extract session encoding and validation while keeping state changes and rollback under one owner. | Older sessions, undo and redo, LAST X, complete typed values and rejected restores preserve state. |
| 3.2 Arithmetic | Separate formatting or one mathematical domain if the audit finds an independently testable boundary. | Independent numerical references, domain failures and follow-up calculations agree at full precision. Preserve at least 512 working bits and 64 significant stored digits. |
| 3.3 TUI | Extract one panel renderer or layout calculation from `tuiscreen.cpp`. | Resize, cell widths, F11 inspection, cancellation and terminal restoration pass. Keep ncurses lifecycle under one owner. |
| 3.4 Assistant | Review dependencies between transport, retrieval and proposal review. Extract only where ownership is unclear. | Consent, stale replies, repeated acceptance, cancellation and compatible cache reuse behave as before. |

These milestones can ship independently. Stop after a pilot if the change
adds indirection without simplifying the example from the audit.

## Phase 4 — Verify and close

Run focused checks and `bin/test` after each code milestone. Run coverage for
engine changes and numerical comparisons for arithmetic changes. Use the
full checks for the source move and final qualification. Follow the
[development guide](../development/DEVELOPMENT.md) for build variants.

- [ ] Run `bin/build`, `build/omarpn_llm_driver --check-vec`, `bin/test`,
  `bin/sanitize`, `bin/coverage` and `bin/numeric-test`. Inspect
  `build/coverage/coverage.txt` for 100% line coverage of backend, decimal,
  program, algebra, restricted and keypad. Verify both assistant conversation
  suites actually ran in test, sanitizer and coverage builds.
- [ ] Check clean desktop, headless CLI, TUI and MCP builds. Compare CLI
  JSON and keypad snapshots, shell completions and session round trips with
  baseline fixtures. Use isolated config, state and cache directories and
  loopback providers.
- [ ] Lint the relocated QML files. Exercise desktop keys and clicks at
  292 × 440, 416 × 620 and a taller size in light and dark themes. Check
  translation loading in both clients and verify floating and manual tiling
  in a live Omarchy session.
- [ ] Check the source archive, staged install, both native Arch package
  builds and supported macOS configurations. Record any unavailable checks
  separately from passes.
- [ ] Compare build times, dependency boundaries and the original maintenance
  tasks with 1.1. Document remaining risks and deferred findings. Close the
  proposal when the selected changes are verified and the contributor guide
  matches the shipped tree.
