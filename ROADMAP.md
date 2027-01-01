# OmaRPN roadmap

Omarchy is the primary platform. Prioritize its desktop experience when planning
features and ports. Keep the compact keypad layout and visible stack depth as features are added.

Draw on HP 48G series conventions for command names, operand order and stack behavior where applicable.

## How we plan releases

Aim for small, independently useful releases. A user should be able to describe
the main improvement in one sentence.

- **Choose one headline capability.** Start with a task a user wants to
  complete. Agree on the smallest useful version of that task and how to
  verify it. Include a few related improvements when they fit.
- **Keep scope stable.** Once implementation starts, put new ideas in the
  topic lists below. Add work to the current release only when it fixes a
  regression, removes a blocker or replaces an item we explicitly defer.
- **Split early.** If a feature needs its own security review, extensive
  numerical qualification or a separate interface design, consider giving it
  a release of its own. Publish a useful subset once it meets its exit criteria.
- **Improve delivery continuously.** Pick a small number of pipeline fixes
  from the last retrospective. Keep the full release checks in place.
  Larger automation projects can span releases.
- **Finish the whole user experience.** Include tests, help and manual examples
  with each milestone. Preserve existing sessions and document compatibility
  changes. When implementation is complete, start the
  [Phase 0 readiness review](docs/development/releasing.md#phase-0--release-readiness-review).
  Record the decision and outstanding checks with the release scope before
  preparing the version and release notes.
- **Revisit the plan after shipping.** Before tagging, move shipped items to
  [Completed](#completed) and leave unfinished work open. After verification,
  link the retrospective, review feedback and confirm the next release scope.

Reserve 1.0.0 for a calculator whose core workflows, saved data and public
interfaces we are prepared to support long term. There is no target date.

## Proposed release sequence

Start with v0.11.0. Later versions describe a proposed order and can move
as we learn. The topic lists below track individual tasks. Only the core
scope agreed for a release determines when it is ready.

**Deferred from v0.10.0**

- [Temperature differences](docs/proposals/TEMPERATURE_DIFFERENCES.md) across the desktop, CLI and TUI.
- The focused story problem solver accuracy fix.
- [Interchangeable function cards](docs/proposals/FUNCTION_CARDS.md).
- A–F register management, including labels and individual clearing.

All four remain open for a future release.

### v0.11.0 — One calculator, three ways to calculate

**Scope frozen for January 1, 2027.** Limit further changes to release
preparation and fixes for defects in the agreed scope.

- **CLI and TUI.** Start in RPN by default or set [`entry_mode`](docs/manual/sessions.md#startup-configuration)
  for future launches. Use `--mode` for one launch or CLI batch input. Use [`/mode`](docs/manual/cli.md#entry-modes)
  to switch between RPN, ALG and FUN on one stack. Include mode-aware
  completion and help, typed [`INPUT` replies](docs/manual/interactive.md#returning-an-object)
  and `EVAL`, and one-draft recall from [History and Results](docs/manual/tui.md#history-and-results).
- **Complex linear algebra.** Include [complex vectors and matrices](#vectors-and-matrices)
  through phase 8F, including editing, storage, products, solves,
  decompositions and eigenpairs.
- **Local MCP.** Include [notation discovery and calculation tools](docs/manual/mcp.md)
  for RPN, algebraic and functional input, plus complex vector and matrix tools.
- **macOS.** Include the bundled cyan accent and window placement fixes.

**Accepted compatibility changes.** MCP clients must replace `calculate`
with `calculate_rpn` or refresh tool discovery. Older sessions and version 1
[session archives](docs/manual/terminal-transfer.md#whole-sessions) remain
readable. Entries without saved notation use the current mode. Older builds
cannot read version 2 archives or sessions containing results saved with
entry modes.

**Outside the public release.** Keep iPhone, iPad and Apple Watch builds
in private TestFlight. Defer desktop entry-mode switching, the Windows
port and the [refactoring proposal](docs/proposals/REFACTOR.md).
The desktop retains its RPN keypad.

**Ready when** both terminals can evaluate `(3 + 4) * 5` in ALG, continue
in RPN and replay a FUN expression without changing the default mode.
Check error recovery, upgrades from v0.10.0, MCP discovery and existing
RPN scripts. Verify complex solves by multiplication, test singular-system
recovery and repeat the [numerical checks](docs/development/DEVELOPMENT.md#numerical-differential-testing)
on the candidate.

**Phase 0 decision — ready for Phase A, January 1, 2027.** Reviewed
`32741c1` on Linux x86-64 against the published v0.10.0 package. The CLI
and TUI walkthrough covered mode switching, recovery and replay. All 48
local tests passed after the consistency fixes. The upgrade checks restored
desktop state offscreen, terminal sessions and a version 1 archive.
MCP discovery returned 12 tools. The visual review retained three desktop
screenshots and refreshed four terminal captures.

The maintainer reported that all macOS readiness checks passed on January 1,
2027, including Terminal.app acceptance. Confirm the TUI screenshots against
the Phase A build. Full candidate qualification and native CI remain pending.
After publication, repeat the [Homebrew upgrade](#cross-platform-support)
and [live Codex checks](#local-mcp-server) with the public formula.

### v0.12.0 — Connected calculator

**Goal.** Let an authorized remote client use a self-hosted calculator while
keeping local use private by default.

1. Follow [MCP phase 5](#local-mcp-server) for explicit network activation,
   authenticated access and HTTPS or an approved tunnel. Keep local stdio
   available independently.
2. Document Docker Compose and Podman deployment, gateway isolation, health
   checks and recovery. Test concurrent clients and failure handling.
3. Qualify ChatGPT access and start phase 6 opt-in agent trials with repeatable
   examples such as the Moon flight. Verify tool use, intermediate precision
   and independent result checks.

**Ready when** the deployment passes security review, rejects unauthorized
requests, isolates clients and recovers from interruption. Verify the documented
setup with a real client before claiming compatibility. Defer broader agent
trials, persistent calculators and program tracing as needed.

### v0.13.0 — Graphical calculator

**Goal.** Explore a dataset and its fitted curve alongside the RPN stack.

1. Implement [graphics phases 1–2](#graphics) with Stack, Graphics and Split
   modes, axes, scaling, navigation and tracing.
2. Deliver phase 3 with scatter plots and fitted regression curves. This
   also completes statistics phase 11. Share plot data with the CLI report,
   tabular export and interactive TUI view.
3. Add phase 4 plotting of algebraic expressions and stored functions if it
   fits. Ship statistical plotting first if function sampling needs more work.

**Ready when** a user can plot observations, trace the fit and return to the
unchanged stack. Check traced values against the engine and compare desktop,
CLI and TUI results. Leave probability shading, curve analysis, polar and
parametric plots for later.

### v0.14.0 — Advanced mathematics

Complex linear algebra moved into the v0.11.0 scope. Leave the next
advanced mathematics milestone open until a new goal is agreed.

**Future release candidates.** Evaluate [advanced statistics](#statistics),
[financial functions](#calculator-features) and the [desktop program editor](#user-defined-programs-and-functions)
as separate releases. Revisit their order after the preceding retrospectives.

## Next up — release pipeline

Use the [v0.9.0 timing reference](docs/development/releases/v0.9.0.md#ci-timings)
to track elapsed time, runner minutes and time to first failure. Keep the
[v0.8.0 baseline](docs/development/DEVELOPMENT.md#ci-timing-and-retries)
and the checks in the [release checklist](docs/development/releasing.md).

- [ ] **1. Reproduce CI locally.** Share pinned Arch image digests, dependency
  setup and test commands between local containers and GitHub Actions.
  Reproduce package extraction, including pacman’s documentation exclusions.
  Keep native x86_64 and ARM64 runners for release verification.
- [ ] **4. Publish verified artifacts.** Build both packages and the source
  archive once for a trusted release commit on `main`. Record the commit,
  workflow run and digests. Publish those exact files when the tag matches
  the verified commit and all checks pass. Stop on any mismatch and verify
  the published assets against the originals.
- [ ] **5. Automate the release.** Provide one command with a dry run that
  checks prerequisites, follows PR checks and required reviews, merges,
  tags the verified commit, monitors publication and verifies downloads.
  Support resuming after interruption without reusing a tag or replacing
  published assets.
- [ ] **7. Prebuild CI images.** Include build and test dependencies in pinned
  Arch images for both architectures. Share them with local CI and measure
  image download time against the current dependency setup.
- [ ] **9. Avoid duplicate compilation.** Share identical CLI and TUI object
  files with the LLM conversation fixtures. Keep fixture-specific solver
  code out of production binaries.
- [ ] **10. Evaluate Ninja.** Compare clean and incremental builds with Make
  on both architectures. Verify packaging, coverage and sanitizer builds
  before changing the default generator.
- [ ] **11. Cancel superseded PR runs.** Cancel older runs when a new commit
  lands on the same PR. Let other PRs, main builds and release tags finish.
- [ ] **12. Streamline documentation-only PRs.** Run focused checks for links,
  examples and packaged documentation on eligible changes. Keep the release
  gate intact and run the full suite when the impact is uncertain.
- [ ] **13. Check GHCR readiness before tagging.** Verify publishing rights,
  environment protection and public visibility. Flag missing API access
  separately from a missing package.
- [ ] **14. Record the signed image digest.** After verification, update the
  release record and manual examples with the version, commit and index digest.
- [ ] **15. Retain dependency evidence.** Archive matching sources, patches,
  recipes, notices, license declarations and both SBOMs outside `build/`.
- [ ] **16. Automate post-publication checks.** Verify attestations, hashes,
  README links and byte equality with tag artifacts. Exercise the install
  block with a harmless substitute and reject missing or altered checksums.
- [ ] **17. Detect skipped assistant tests.** Require both conversation suites
  in native test, coverage and sanitizer jobs. Keep package tests for
  installations without sqlite-vec.
- [ ] **18. Correct retry accounting.** Exclude jobs carried over from earlier
  attempts in `bin/ci-timings`. Test the v0.9.0 public image retry.
- [x] Investigate the intermittent decimal coverage miss. The
  [v0.10.0 reports](docs/development/releases/v0.10.0.md#lessons) showed
  inconsistent counts. Use atomic GCC profile updates for concurrent workers.
- [ ] Capture request timing if the TUI model redirect test repeats its
  original request under sanitizers. Keep the single-request assertion.
- [ ] Select retry artifacts by attempt and artifact ID when names repeat.

## Source organization and maintainability

- [ ] [Audit the architecture and reorganize sources by responsibility](docs/proposals/REFACTOR.md) after macOS qualification. Use the audit to prioritize further refactoring.

## Calculator features

- [ ] Let users view, rename and clear individual memory registers while keeping the A–F shortcuts.
- [ ] Add financial functions.
- [ ] Support [temperature readings and differences](docs/proposals/TEMPERATURE_DIFFERENCES.md)
  using the existing four scales. Preserve Δ on stored quantities and
  through conversions. Verify HP TDELTA and TINC before adding commands.
  Distinguish changes from readings in the desktop, CLI, TUI and `/ask`.

## Vectors and matrices

Follow the [eight-phase array proposal](docs/proposals/VECTORS_AND_MATRICES.md)
and the [suggested delivery order](docs/proposals/README.md#suggested-delivery-order-for-arrays-and-statistics).

### Phase 8. Complex vectors and matrices

- [x] [8A. Entry, storage and display](docs/proposals/VECTORS_AND_MATRICES.md#8a-entry-storage-and-display)
- [x] [8B. Complex vector arithmetic](docs/proposals/VECTORS_AND_MATRICES.md#8b-complex-vector-arithmetic)
- [x] [8C. Complex matrix arithmetic and transpose](docs/proposals/VECTORS_AND_MATRICES.md#8c-complex-matrix-arithmetic-and-transpose)
- [x] [8D. Determinants, inverses and linear systems](docs/proposals/VECTORS_AND_MATRICES.md#8d-determinants-inverses-and-linear-systems)
- [x] [8E. Complex decompositions and eigenpairs](docs/proposals/VECTORS_AND_MATRICES.md#8e-complex-decompositions-and-eigenpairs)
- [x] [8F. Matrix Writer and compatibility audit](docs/proposals/VECTORS_AND_MATRICES.md#8f-matrix-writer-and-compatibility-audit)

## Statistics

Follow the [advanced statistics proposal](docs/proposals/ADVANCED_STATISTICS.md).
Array storage and row and column access are ready for multivariable statistics.

[Proposed statistics follow-ups](docs/proposals/ADVANCED_STATISTICS.md#proposed-follow-ups)
are on hold. Phase 11 is the recommended starting point when work resumes.

- [ ] Phase 8. Add hypothesis tests and p-values.
- [ ] Phase 9. Add inverse distributions and confidence intervals.
- [ ] Phase 10. Add multiple regression.
- [ ] Phase 11. Plot observations and fitted regression curves.
- [ ] Phase 12. Add desktop controls for probability distributions and inference.

## Graphics

The [graphical display proposal](docs/proposals/GRAPHICS.md) shares one
plotting view across statistics, algebra and probability. Graphics phase 3
delivers statistics phase 11. The [terminal plotting plan](docs/proposals/GRAPHICS.md#terminal-plotting)
covers a CLI text report, tabular export and an interactive TUI view.

- [ ] Phase 1. Add Stack, Graphics and Split display modes.
- [ ] Phase 2. Add axes, scaling, navigation and tracing.
- [ ] Phase 3. Plot observations and fitted regression curves.
- [ ] Phase 4. Plot algebraic expressions and stored functions.
- [ ] Phase 5. Draw probability densities and shade tail areas.
- [ ] Phase 6. Compare functions and find intersections, roots and extrema.
- [ ] Phase 7. Add parametric and polar plots.

## Desktop experience

- [x] Restore the main calculator window's last normal position on macOS when it still fits on a connected display. Center it on its current display with Command+0.
- [ ] Add [interchangeable function cards](docs/proposals/FUNCTION_CARDS.md) to the six-key programmer row.
- [ ] Add subtle visual feedback when values move between stack levels.

## User-defined programs and functions

The shared engine and CLI support Phases 1–5. Named programs and algebraic
functions cover the original **user-defined aliases** proposal. Desktop
Variables can inspect and recall stored definitions. Editing and running
them from the desktop remain open.

- [ ] **6. Desktop browser and editor.** Let users inspect, edit and run saved programs and functions from the GUI.

### User RPL compatibility

OmaRPN supports lowercase, case-sensitive commands, automatic evaluation
of stored names, quoted assignment, local bindings and nested program
objects. Nested calls share execution limits. An unhandled error rolls
back the invocation.

The CLI [imports and exports a subset of HP 48 User RPL](docs/manual/transfer.md#hp-48-user-rpl-files).
The original seven [games](docs/examples/README.md) passed a first-turn check on an
[emulated HP 48GX revision R](docs/development/DEVELOPMENT.md#hp-48-transfer-checks).
[Nine Fathom Watch](docs/examples/README.md#nine-fathom-watch) has CLI and TUI
tests and awaits an emulator check. Physical transfer and hardware execution
remain unverified.

## Optional story problem assistant

See the [assistant proposal](docs/proposals/LLM.md) and [v0.9.0 qualification results](docs/development/llm-14.md) for accuracy limits and cases to revisit.

## Local MCP server

See the [MCP design proposal](docs/proposals/MCP.md) for the architecture, tool interface, and transaction model.

Linux builds include `omarpn-mcp` alongside the desktop, CLI and TUI by default.
An agent or operator must explicitly launch it and select a transport.
It runs in the foreground, logs tool activity to the console and isolates each
calculation. It has no dependency on a running desktop or model provider.

- [ ] Verify the [public Apple silicon MCP installation](docs/proposals/CROSS_PLATFORM.md#native-mcp-for-codex) with Codex.
  Test all three transports from the installed formula. Verify that Codex can launch it over stdio, discover all [12 tools](docs/manual/mcp.md#public-tool-contract),
  calculate an exact fraction and shut down cleanly without Docker.
- [ ] **Phase 5** — Support authorized network access and pass [ChatGPT acceptance](docs/proposals/MCP.md#chatgpt-phase-5) through HTTPS or an approved tunnel.
- [ ] **Phase 5F–5J** — [Support self-hosted MCP services](docs/proposals/MCP.md#phase-5--authenticated-network-deployment) with Docker Compose and Podman, gateway isolation, health checks, recovery tests and multi-client load testing.
- [ ] **Phase 6** — Evaluate real agents against the [example requests](docs/proposals/MCP.md#requests-worth-testing) in opt-in trials.
- [ ] **Phase 7** — Add private calculators, typed snapshots, step traces and atomic undo.
- [ ] **Phase 8** — Explore bounded HP program analysis and tracing.

## Cross-platform support

See the [cross-platform proposal](docs/proposals/CROSS_PLATFORM.md) for the architecture, effort estimates, and rollout plan.

- [x] Complete the v0.11.0 Terminal.app readiness checks on Apple silicon.
  The maintainer reported a pass for clipboard and SSH behavior, resize
  recovery, translations, shortcuts and terminal restoration after cancellation.
- [ ] Test a real Homebrew upgrade from v0.10.0 to v0.11.0. Resume an exact
  fraction in the TUI and check history, settings and cache reuse. The earlier
  v0.9.2 to v0.10.0 upgrade remains [unverified](docs/development/releases/v0.10.0.md#qualification).
- [ ] [Port the CLI and TUI to native Windows](docs/proposals/CROSS_PLATFORM.md#phase-2--native-windows-cli-and-tui) and qualify a portable ZIP.
- [ ] [Package the CLI and TUI in one terminal image](docs/proposals/TERMINAL_CONTAINERS.md) and verify persistent sessions, rendering and upgrades on macOS and Windows.
- [ ] Evaluate macOS and Windows builds with the existing engine and QML interface.
- [ ] Prototype an iOS version and assess Android as a possible follow-up.
- [ ] Explore a [watchOS calculator watch](docs/proposals/CROSS_PLATFORM.md#watchos-calculator-watch-concept) with Digital Crown stack browsing after the iOS prototype.

## Documentation

- [ ] Check relative links, heading anchors, screenshots and installed manual
  references in CI. Run worked examples against the calculator and compare
  the results with the documented answers.
- [ ] Give each topic one authoritative home. Keep the README focused on
  released features and getting started. Link to the manual for detailed
  instructions and keep experimental designs in proposals.
- [ ] Update the manual in the same commit as each user-facing milestone.
  Turn implemented proposals into practical instructions and refresh screenshots
  when interface changes make them misleading.
- [ ] Write release notes around new capabilities, fixes and compatibility
  changes that affect users.
- [ ] Add a short `CONTRIBUTING.md` linking to the development guide. Keep
  `AGENTS.md` focused on durable conventions and recurring mistakes.
- [ ] Map the shared engine, frontends, model integration, persistence and
  dependency boundaries in `docs/development/architecture.md`.

## Completed

### [v0.10.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.10.0)

[Release retrospective and verified container digest](docs/development/releases/v0.10.0.md)

- [x] **Compatibility change.** Storing in A–F now removes X from the stack in all clients. Use `dup stoA` in scripts to keep a copy. Existing register values are preserved.
- [x] Find past calculations with Ctrl+F or Command+F. Search the desktop history, inspect or recall exact values, and delete individual results without renumbering the rest.
- [x] Manage named variables with Alt+M. Store and recall directly with STO and RCL on shifted 0, or browse names on the VAR softkeys. EEX moves to left-shift SPC and timestamps to the shifted decimal key.
- [x] Restore the last floating window size and reset it with Ctrl+0 or Command+0. Paste several numbers onto the desktop stack in one undoable step.
- [x] Build the experimental desktop app on Apple silicon and package a self-contained Mac app from source.
- [x] Add native MCP to the Apple silicon Homebrew formula alongside the CLI and TUI. Support stdio, private Unix sockets and authenticated loopback HTTP.
- [x] Improve Bash completion on older shells and show when retrieval is waiting for another index build.

### [v0.9.2](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.9.2)

[Release retrospective and verified container digest](docs/development/releases/v0.9.2.md)

- [x] Install the native CLI and TUI together on Apple silicon with Homebrew. The formula includes shell completions, the manual and sqlite-vec for local retrieval.
- [x] Resume an exact fraction saved in the CLI from the TUI. Use the Stack Inspector to copy values to the Mac clipboard in Terminal.app.
- [x] Compare 10,000 numerical cases against Linux and test Homebrew installation, revision upgrades and removal on Apple silicon.

### [v0.9.1](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.9.1)

[Release retrospective and verified container digest](docs/development/releases/v0.9.1.md)

- [x] Run `/llm status` to check solver prerequisites locally. Missing dependencies and settings now show installation or configuration commands beside each item.
- [x] Approve remote questions and public diagnostics separately in the CLI and TUI. Choose `y` for this session or `always` to save an approval for the matching configuration.
- [x] Review the SHA-256 fingerprint before trusting a certificate from an unknown issuer. A replacement untrusted certificate requires fresh approval, even on localhost.
- [x] See what each model role supports, track diagnostic progress and cancel remaining requests. Updated `/help /llm` and `/help /ask` explain which commands contact the provider.
- [x] Spot hidden rows in long TUI reports, lists and program views. Scroll indicators show your position and confirmation choices stay visible while you read.
- [x] Browse model command descriptions in the TUI palette. Completing a command that takes another argument adds a space for the next value.
- [x] Try the new Moon flight and interferometer examples in the MCP manual to check tool calls and numerical precision.

### [v0.9.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.9.0)

- [x] Tap a desktop stack level to duplicate it. Long-press to inspect the value at full precision, copy it, move it or delete it. Scroll vertically or swipe horizontally to undo and redo.
- [x] Try the experimental `/ask` assistant in the interactive CLI and TUI. It is off by default. Review the proposed RPN and units, edit locally and accept the result in one undoable step.
- [x] Configure Ollama or an OpenAI-compatible provider, control country and currency sharing separately and inspect model requests and retrieval diagnostics.
- [x] Connect an agent to the new `omarpn-mcp` server over stdio, a Unix socket or loopback HTTP. Installation starts no server and leaves agent settings unchanged.
- [x] Run the isolated stdio server with Docker or Podman on AMD64 and ARM64.
- [x] **CLI and TUI compatibility change** — An unmatched single quote no longer continues input automatically. To split a quoted expression across lines, end the line with a backslash (`\`) or use Shift+Enter in the TUI.

#### Story problem assistant

- [x] Provide a [restricted in-memory RPN evaluator](src/restricted.h) with separate story and MCP profiles.
- [x] Add [interactive CLI `/ask`](docs/manual/cli.md#ask-a-question) with isolated evaluation, editable previews and one-step acceptance.
- [x] Connect the [interactive TUI](docs/manual/tui.md#ask-a-question) to the same question, clarification and review workflow.
- [x] Require [model-free GitHub Actions checks](docs/proposals/LLM.md#testing-without-installed-models) for both clients and security controls.
- [x] Ship [`bin/llm-test`](docs/development/llm-evaluation.md) with the solver and require [live release evaluation](docs/proposals/LLM.md#required-live-release-evaluation) with model overrides and saved baseline comparisons.
- [x] Publish and verify the [shared user manual chapter](docs/proposals/LLM.md#user-manual-and-terminal-parity) in both the CLI and TUI with each milestone. Include setup, worked examples, privacy, optional retrieval and troubleshooting.
- [x] Support OpenAI-compatible endpoints and native Ollama with context controls and optional credentials.
- [x] R1. Bundle verified mathematical references and examples with stable IDs and keyword search. [Phase 8C results](docs/development/llm-evaluation.md#phase-8-keyword-results) support keeping examples opt-in. See the [Phase 9 retrieval experiments](docs/proposals/LLM.md#llm-9--semantic-retrieval).
- [x] R2. Build an in-memory embedding index with exact cosine ranking and standalone retrieval diagnostics.
- [x] R3. Add optional [SQLite persistence](docs/proposals/LLM.md#sqlite-persistence-and-in-memory-ranking) for catalog vectors shared by the CLI and TUI. Test invalidation, concurrent access and privacy.
  - [x] After solver evaluation, [evaluate `sqlite-vec`](docs/proposals/LLM.md#evaluate-sqlite-vec-during-r3) against C++ ranking for correctness, performance, optional Arch packaging and fallback.
- [x] R4. Evaluate semantic and hybrid matching, integrate budgeted retrieval into `/ask` and benchmark relevance, latency, token use and answer accuracy against keyword and solver-only baselines.
- [x] Add [independent reasoning controls](docs/proposals/LLM.md#reasoning-controls-and-status) for solver and decision models in both terminal clients. Show requested and effective modes.
- [x] [LLM-10 — RPN function discovery](docs/proposals/LLM.md#llm-10--rpn-function-discovery). Catalog and embed mathematical functions, select relevant operations independently of worked examples, validate execution and measure accuracy and context use in the [six-way comparison](docs/development/llm-evaluation.md#phase-10e-results).
- [x] [LLM-11 — Decision model and units](docs/proposals/LLM.md#llm-11--decision-model-and-units). Evaluate topic and unit hints independently and alongside retrieval. Verify dimensional checks and conversions. See the [five-way comparison](docs/development/llm-evaluation.md#phase-11e-results).
- [x] [LLM-11G — Model-driven interpretation](docs/proposals/LLM-11G.md#11g6-adoption-decision). Retain typed RPN with classification and retrieval. [Three planned comparisons were retired](docs/proposals/LLM-11G.md#retired-comparisons).
- [LLM-12 — Reasoning and configuration optimization](docs/proposals/LLM.md#llm-12--reasoning-and-configuration-optimization) was retired. Users can [configure reasoning](docs/manual/models.md#inspect-and-test-models) separately for the solver and decision model.
- [x] [LLM-13 — Embedding cache maintenance](docs/proposals/LLM.md#llm-13--embedding-cache-maintenance). Both clients share a versioned cache with coordinated builds, retention limits and [local diagnostics and repair](docs/manual/models.md#retrieval-diagnostics).
- [x] [LLM-14 — Release qualification](docs/proposals/LLM.md#llm-14--release-qualification). Verify both clients and run the live release evaluation.

#### MCP implementation

- [x] Verify [native package installation](docs/development/releases/v0.9.0.md#native-packages) on x86_64 and aarch64.
- [x] Verify the [signed container index](docs/development/releases/v0.9.0.md#container), provenance, SBOMs and anonymous Docker and Podman pulls on both architectures.
- [x] Provide a separate [MCP evaluation profile](src/restricted.cpp) for restricted arithmetic.
- [x] **Phase 1** — Require one explicit [transport](docs/proposals/MCP.md#transport-choices) per server. Start with loopback HTTP, ephemeral or persistent bearer tokens and console logging.
- [x] **Phase 2** — Serve MCP Streamable HTTP at `/mcp` with discovery and stateless `calculate`.
- [x] **Phase 3** — Connect the offline harness and pass [Codex acceptance](docs/proposals/MCP.md#codex-phase-3). Keep Unix sockets and stdio optional. Only a harness spawning a child defaults to stdio.
- [x] **Phase 4.0** — [Prepare the RPN interface for agents](docs/proposals/MCP.md#phase-40--preparation), compare encodings and review operation limits.
- [x] **Phase 4** — Provide [reviewed RPN math](docs/proposals/MCP-MATH.md), including quantities, fractions, vectors and bounded matrices. Retain 64 significant storage digits.
- [x] **Phase 4.5** — [Expand mathematical capabilities within measured resource budgets](docs/proposals/MCP.md#phase-45--mathematical-capability-and-resource-expansion) before network deployment.
- [x] **Phase 4.6** — [Include MCP in the default Linux build and main Arch package](docs/proposals/MCP.md#phase-46--default-build-and-packaging) for v0.9.0. Keep activation and agent registration explicit.
- [x] **Phase 4.7** — [Build and automate publication of a multi-platform MCP image](docs/proposals/MCP.md#phase-47--container-distribution) to GHCR for Docker and Podman. Use isolated stdio on AMD64 and ARM64.
- [x] **Phase 4.8** — [Compare specialized and unified typed RPN tools](docs/proposals/MCP.md#phase-48--mcp-interface-evaluation) before Phase 5. The [80-trial pilot](docs/development/mcp-pilot.md#phase-48f-decision) favored keeping the eight-tool contract pending stronger evidence.
- [x] **Phase 4.9** — [Add dedicated complex vector and matrix tools](docs/proposals/MCP-MATH.md#phase-49-delivery) while preserving the real tool contracts.

#### Release pipeline

- [x] **2. Catch failures early.** Check version and tag consistency, release
  notes, download links, QML and desktop metadata first. Run the installed
  example and completion checks as soon as each package is available.
- [x] **3. Run independent checks in parallel.** Split coverage, sanitizers,
  numerical comparisons and packaging into separate jobs. Keep all required
  checks and allow a failed job to be retried independently.
- [x] **6. Cache compilation with ccache.** Separate caches by architecture,
  toolchain and build configuration. Measure cache hits and elapsed time on
  clean and incremental builds. Keep untrusted PR caches out of release jobs.
- [x] **8. Run independent CTest suites in parallel.** Start with isolated
  suites. Limit concurrency and check for timing failures or shared resources
  before running terminal and desktop tests together.

### [v0.8.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.8.0)

- [x] Launch `omarpn-tui` for a full-screen calculator with a multiline editor, searchable help, command palette, program editor and debugger.
- [x] Inspect stack values at full precision with F11. Browse vectors and matrices by row and column in all three calculators.
- [x] Calculate with complex numbers in rectangular or polar form, work with real vectors and matrices, solve linear systems and compute matrix decompositions.
- [x] Edit multivariable datasets, compare regression models and calculate upper-tail probabilities for four distributions.
- [x] Share named sessions, history and preferences between the CLI and TUI. Transfer sessions and objects, import and export CSV or TSV tables and confirm file replacements.
- [x] Pass arguments to RPN scripts and complete shell commands in Bash, Zsh and Fish.
- [x] Write interactive programs with strings, lists, input and display commands. Try seven example games and exchange a subset of User RPL with the HP 48.
- [x] Use lowercase calculator commands when upgrading. Commands are case-sensitive. Use `/help`, `/history`, `/results` and `/quit` at interactive prompts. A bare `/` still divides Y by X.
- [x] At an empty terminal prompt, Enter duplicates X and Backspace drops X. Holding Backspace to erase text stops when the draft is empty.

#### Desktop stack inspection

- [x] Inspect any occupied desktop stack level by tapping it, or press F11 for x.

#### Complex numbers

Follow the [complex numbers proposal](docs/proposals/COMPLEX_NUMBERS.md).

- [x] Add rectangular complex values, arithmetic, storage and recall.
- [x] Add magnitude, argument, complex `sign` and polar display.
- [x] Add principal complex square roots, integer powers, `exp` and `ln`.
- [x] Extend complex powers and roots to general exponents and degrees.
- [x] Add complex trigonometric and hyperbolic functions and their inverses.
- [x] Add the desktop Complex menu (F6), including the imaginary unit and display selector.
- [x] Fit complex stack rows to the window and show a conditional RECT/POLAR selector.
- [x] Enter real and imaginary parts in a two-field desktop editor.
- [x] Inspect and copy full-precision complex values on the desktop.

#### Real vectors and matrices

- [x] Add real vectors and matrices to the shared engine, including parsing, display, persistence and inspection.
- [x] Add vector arithmetic, magnitude, dot and cross products.
- [x] Add matrix arithmetic, transpose, identity, dimensions and one-based element access.
- [x] Support row, column and submatrix operations.
- [x] Add determinants, trace, inverses, square solves and minimum-norm least squares.
- [x] Build a reusable desktop Matrix Writer for vectors and matrices.
- [x] [7A. Rank, conditioning and row reduction](docs/proposals/VECTORS_AND_MATRICES.md#7a-rank-conditioning-and-row-reduction) — `RANK`, `COND`, `RREF`.
- [x] [7B. LU, LQ and QR decompositions](docs/proposals/VECTORS_AND_MATRICES.md#7b-lu-lq-and-qr-decompositions) — `LU`, `LQ`, `QR`.
- [x] [7C. Singular values and SVD](docs/proposals/VECTORS_AND_MATRICES.md#7c-singular-values-and-svd) — `SVL`, `SVD`.
- [x] [7D. Schur decomposition and real eigenpairs](docs/proposals/VECTORS_AND_MATRICES.md#7d-schur-decomposition-and-real-eigenpairs) — `SCHUR`, `EGV`, `EGVL`.

#### Multivariable statistics

- [x] Extend the dataset to a `ΣDAT` matrix with multiple observations and variables, including `stosig` replacement.
- [x] Compute statistics by column.
- [x] Add `rclsig` (RCLΣ) to push a copy of the complete statistics matrix onto the stack without clearing it.
- [x] Add `median` as an extension. Cover odd and even sample sizes.
- [x] Add column selection, correlation and covariance.
- [x] Add linear regression and prediction.
- [x] Add nonlinear fitting and model selection.
- [x] Expand F8 Statistics with a dataset editor and analysis controls.
- [x] Add normal, Student’s t, chi-square and F upper-tail probabilities and evaluate inference extensions.

#### Terminal experience

- [x] **TUI phase 1.** Add [`omarpn-tui`](docs/proposals/TUI.md) with shared CLI sessions, a responsive stack, interactive programs, searchable help and an action menu.
- [x] **TUI phase 2.** [Command editor](docs/proposals/TUI.md#phase-2-milestones)
  - [x] 2A. Draft editing, selection and independent undo/redo
  - [x] 2B. Multiline editing, wrapping and bracketed paste
  - [x] 2C. Semantic syntax highlighting
  - [x] 2D. Contextual Tab completion
  - [x] 2E. Reverse history search
  - [x] 2F. External editor and end-to-end verification
- [x] **TUI phase 3.** [Stack and precision](docs/proposals/TUI.md#phase-3-milestones)
  - [x] 3A. F11 stack browser
  - [x] 3B. Precision inspector
  - [x] 3C. Indexed stack operations
  - [x] 3D. Full-value clipboard and fallback
  - [x] 3E. Highlight-to-copy and native selection
  - [x] 3F. [Structured array inspection](docs/proposals/TUI.md#phase-3f-structured-array-inspection) (3F.1–3F.6)
- [x] **TUI phase 4.** [Calculator panels](docs/proposals/TUI.md#phase-4-milestones)
  - [x] 4A. Selection, isolated previews and confirmation
  - [x] 4B. Base and word size
  - [x] 4C. Angle and complex modes
  - [x] 4D. Memory registers and variables
  - [x] 4E. Unit search and conversion
  - [x] 4F. Statistics, fits and distributions
  - [x] 4G. Display preferences and startup defaults
  - [x] 4H. Integration tests and documentation
- [x] **TUI phase 5.** [Shared configuration, history, results and sessions](docs/proposals/TUI.md#phase-5-milestones)
  - [x] 5A. [Settings registry and safe persistence](docs/proposals/TERMINAL_PREFERENCES.md)
  - [x] 5B. CLI and TUI `/config` commands
  - [x] 5C. Completion, highlighting and contextual help
  - [x] 5D. F12 persistent preferences
  - [x] 5E. Command history browser
  - [x] 5F. Results browser
  - [x] 5G. Session browser, path validation and safe previews
  - [x] 5H. Session management, Set as default and missing-session recovery
  - [x] 5I. [Session safety and recovery tests](docs/proposals/TERMINAL_PREFERENCES.md#session-failure-tests), integration and documentation
- [x] **TUI phase 6.** [Program browser and editor](docs/proposals/TUI.md#phase-6-milestones)
  - [x] 6A. Searchable program and function browser
  - [x] 6B. Source viewer and Run saved
  - [x] 6C. Multiline editor, indentation and delimiter matching
  - [x] 6D. Atomic definition management and undo
  - [x] 6E. Validation and source diagnostics
  - [x] 6F. Run copy and test stack
  - [x] 6G. Recovery, integration and documentation
- [x] **Multiline arrays.** Continue open vectors and matrices in both interactive editors.
- [x] **[Import and export](docs/manual/terminal-transfer.md).** Transfer calculator state, variables, programs and functions between sessions or machines. Share CSV/TSV handling for matrices and statistical datasets.
- [x] **TUI phase 7.** [Program debugging](docs/proposals/TUI.md#phase-7-milestones)
  - [x] 7A. Observe RPN and algebraic execution on a copy
  - [x] 7B. Step into, over and out of calls, continue and stop
  - [x] 7C. Highlight instructions and toggle line breakpoints
  - [x] 7D. Inspect frames, locals, test stack and LCD
  - [x] 7E. Verify error recovery and session isolation and document controls
- [x] **TUI phase 8.** [Matrix Writer and dataset grid](docs/proposals/TUI.md#phase-8-milestones)
  - [x] 8A. Editable grid and shared inspector viewport
  - [x] 8B. F7 Matrix Writer and operation previews
  - [x] 8C. Row and column changes and resizing
  - [x] 8D. Atomic CSV and TSV paste
  - [x] 8E. F8 statistical dataset editing
  - [x] 8F. Integration, recovery, shortcuts and documentation
- [x] **TUI phase 9.** [Polish and release readiness](docs/proposals/TUI.md#phase-9-milestones)
  - [x] 9A. Contextual shortcut hints and consistent selection markers
  - [x] 9B. Reverse navigation and list shortcuts
  - [x] 9C. Compact terminals and monochrome readability
  - [x] 9D. Desktop and terminal command parity
  - [x] 9E. Localized shortcuts and full-screen terminal manual
  - [x] 9F. Redraw performance, numerical regressions and package checks
- [x] **Script arguments.** Pass arguments from the shell into `.rpn` scripts.
- [x] **[Shell completion](docs/proposals/SHELL_COMPLETION.md#milestones-and-acceptance).** Complete CLI and TUI invocations in Bash, Zsh and Fish.

### [v0.7.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.7.0)

- [x] Bundle the desktop calculator and `omarpn-cli` in one Arch package for x86_64 and aarch64. A CLI-only source build remains available.
- [x] Run calculations interactively, from scripts or as one-line commands with optional JSON and full-precision output.
- [x] Edit multiline commands with syntax highlighting, Tab completion, history search, contextual help and a configurable prompt.
- [x] Keep separate named CLI sessions, search past results and run startup scripts.
- [x] Calculate with exact fractions, convert units including angles and analyze single-variable datasets.
- [x] Add factorials, named constants, named variables, stack selection and recall of previous operands.
- [x] Define RPN programs and algebraic functions with local variables, conditionals, loops and error handling.
- [x] Restore undo and redo history across launches and autosave desktop sessions after two idle seconds.
- [x] Improve midpoint rounding and check randomized calculations against independent high-precision results.

<details>
<summary>Detailed changes in v0.7.0</summary>

- Calculate factorials with `fact` and use the named constants `pi`, `tau`, `euler` and `phi`. Keep `e` for exponent entry and `!` for history expansion.
- Copy a stack level with `pick` or move it to the top with `roll`.
- Store values in registers A–F and [named variables](docs/manual/objects.md#named-variables). Support `sto`, `rcl`, `purg` and `vars` in the CLI.
- Recall the previous x value with `lastx` or all operands in their original order with `lastarg`.
- Support [exact rational arithmetic and fraction display](docs/manual/numbers.md#fractions) in the GUI and CLI, including `toq`, `toqpi` and `eval`.
- Add [unit conversions](docs/manual/numbers.md#units) and dimensional arithmetic in the GUI and CLI.
- Support [angular units](docs/manual/numbers.md#angles), DEG, RAD and GRAD modes, arcminutes, arcseconds and explicit angle inputs to `sin`, `cos` and `tan`.
- Move negation to `neg` and implement real `sign`.
- Add a persistent single-variable dataset and 12 commands in the [CLI and GUI](docs/manual/statistics.md#statistics). Support data entry, removal, clearing, count, mean, total, extremes, and sample and population measures of spread.
- Bundle `omarpn-cli` with the desktop app in both native Arch packages and retain the CLI-only source install.
- Provide [human-readable output](docs/manual/cli.md#command-line-calculator) with optional `--json` and `--full` output.
- Label X and Y and right-align stack level numbers to the maximum stack depth.
- Support line editing, arrow-key recall and **Ctrl+R** reverse history search.
- Persist a bounded command history. Number entries in Bash style, continuing past the limit and restarting from 1 on the next launch.
- Support `history`, `history N` and history expansion by number, offset, prefix or substring, including `!!` and `!42`.
- Inspect the stack, registers and calculator modes with `stack`, `regs` and `status`.
- Complete commands, constants, variables, programs, functions and units with **Tab**.
- Use terminal colors and respect `NO_COLOR`, `--no-color` and dumb terminals.
- Highlight numbers, commands, names, units and syntax errors while typing. Allow `highlight = off` independently of output colors.
- Provide context-sensitive `help` with command examples and saved definitions.
- Inspect stored precision once with `/full` for stack levels, registers, variables or results.
- [Edit multiline commands](docs/manual/cli.md#multiline-editing) with automatic continuation for programs and quoted expressions, draft review, correction and cancellation.
- [Customize the prompt](docs/manual/sessions.md#configurable-prompt) with the session name, angle mode, base, stack depth and word size.
- Save the interactive CLI stack, memory, statistics and modes after changes. Keep desktop and CLI state separate.
- Preserve undo and redo history across interactive CLI restarts.
- Search [calculation results](docs/manual/sessions.md#calculation-results) with `results` and recall a stored value at full precision with `N result`.
- Start or resume [named sessions](docs/manual/sessions.md#named-sessions) with `--session`, list them with `--list-sessions` (including the unnamed session, default marker and optional `--json`) and use `--fresh` for a temporary session.
- [Manage sessions at the prompt](docs/proposals/SESSION_MANAGEMENT.md) with `/session`. Inspect, create, switch, copy, rename and delete sessions with locking, confirmation, help and Tab completion.
- Execute [script files](docs/manual/scripts.md#script-files) with `--file` or `-f` and report the failing line.
- Run a script in an [existing session](docs/manual/scripts.md#run-a-script-at-the-calculator-prompt) with `/run` and restore the previous state on failure.
- Load [startup configuration](docs/manual/sessions.md#startup-configuration) for display, session defaults and history limits.
- Run an optional [startup script](docs/manual/sessions.md#automatic-startup-script) after restoring the interactive session.
- Preserve desktop undo and redo history across restarts, including whole-number swipe boundaries.
- **1. [Named RPN programs](docs/manual/programs.md#named-rpn-programs).** Store a sequence with `<< 3 ^ >> 'cube' sto` and run it by name. For example, `3 cube 4 square +` should return 43.
  - Store programs alongside named variables. Use `rcl` to retrieve a definition, `purg` to delete it and `vars` to list it. Protect built-in commands, constants and registers from name conflicts.
  - Persist definitions per session. Support CLI Tab completion, `help cube`, script files and `startup.rpn`.
  - Allow programs to call other programs. Bound recursion, preserve stored precision and operand types, and make each invocation one undoable step. Restore the entire calculator state on failure.
- **2. [Local variables and parameters](docs/manual/programs.md#local-variables-and-parameters).** Bind stack operands to local names with `->`. For example, `<< -> a b << a square b square + sqrt >> >> 'hypot' sto` should let `3 4 hypot` return 5.
- **3. [Conditionals](docs/manual/programs.md#conditionals).** Support `if … then … else … end` with an optional `else` branch.
- **4. [Loops](docs/manual/programs.md#loops).** Add `for … next` and `while … repeat … end` with safeguards against runaway execution.
- **5. [Algebraic functions](docs/manual/programs.md#algebraic-functions).** Support equation-based definitions such as `'cube(x)=x^3' define` and evaluate algebraic expressions with `eval`.
- **Program execution.** Let `eval` execute a program on the stack. After defining `cube`, `3 cube rcl eval` should return 27. Preserve fraction-to-decimal conversion.
- **Native syntax.** Accept `« … »` and `→` alongside `<< … >>` and `->` for programs and local bindings.
- **`for … step`.** Take a custom increment from the stack and support descending loops.
- **`start … next`.** Repeat over a range without creating a named counter.
- **`start … step`.** Support a custom increment without a named counter.
- **`do … until … end`.** Run the body at least once and stop when the test returns a nonzero value.
- **`iferr … then … else … end`.** Handle errors within a program, with an optional success branch.
- **`case … end`.** Run the first matching branch and support a default action when no test succeeds.
- **`same`.** Compare object types and contents for identity. Keep `==` for value equality.
- [Save desktop calculator state incrementally](docs/manual/desktop.md#desktop-autosave) so it can be recovered after a crash.
- [Compare randomized calculations](docs/proposals/NUMERICAL_TESTING.md) with an independent high-precision implementation. Record the seed and inputs so failures can be reproduced.

</details>

### [v0.6.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.6.0)

- [x] Enter ordinary numbers in decimal in every base. Press **#** to enter a word. Use lowercase suffixes such as `#FFh` to specify a different input base.
- [x] Convert between ordinary numbers and words with **← #** and **→ #**. Mixed addition, subtraction, multiplication and division use the selected word size.
- [x] Use Boolean logic on ordinary numbers and bitwise logic on words.
- [x] Find **EEX** on **← .**, **UNDO** on **← x↔y** and **ROLL** on **→ x↔y**. Read the active shift beside the angle indicator.
- [x] Push Unix time in seconds with **← 0** or milliseconds with **→ 0**.
- [x] Press **?** to search the key reference for functions, worked examples and shortcuts.
- [x] Restore v0.5.0 sessions, including memory registers and unfinished entries.

### [v0.5.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.5.0)

- [x] Move Undo from right-shift EEX to left-shift EEX.
- [x] Move the optional [bar widget](https://github.com/echothreellc/omarchy-omarpn-plugin) and its tests to a separate repository.
- [x] Add BIN to the BASE menu and dim digits 2–9 during binary entry.
- [x] Add STWS and RCWS for 1–64-bit unsigned words. BIN, OCT, and HEX default to 64 bits and use integer division. Save the word size with the session.
- [x] Add a dedicated BASE key and a [programmer row](docs/manual/bases.md#programmer-keys) for logic, shifts, rotations, masks, bit operations, and population count.
- [x] Move OVER, DROP, and % to left-shift 7, 8, and 9. Remove the quick actions from Settings and keep undo and redo available through gestures and shortcuts.

### [v0.4.1](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.4.1)

- [x] Publish immutable Arch packages and verify downloads before installation.
- [x] Add an optional Omarchy bar widget to launch OmaRPN and check its manifest, Marketplace compatibility, and launch behavior in CI.

### [v0.4.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.4.0)

- [x] Rename RPN Calc to OmaRPN and ship the launcher, executable, and Arch package as `omarpn`.
- [x] Import the previous session and settings on first launch while preserving the original profile.
- [x] Keep A–F visible on keys 1–6 and dim the letters outside HEX mode.
- [x] Add French and Spanish translations for the app, calculator errors, and launcher.

### [v0.3.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.3.0)

- [x] Add OCT, DEC, and HEX entry and display. Dim unavailable digits and preserve fractional values in decimal.
- [x] Make both the base and DEG/RAD indicators tappable. Show choices in the existing memory row and keep the indicators aligned as stack depth changes.
- [x] Leave an empty stack blank, ignore Enter at depth zero when idle, and identify missing X and Y values in errors.
- [x] Build, test, install, and launch native x86-64 and ARM64 packages in CI before publishing them with verified checksums.

### [v0.2.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.2.0)

- [x] Separate the calculator engine from QML and add a headless CLI that accepts key presses and returns JSON display snapshots.
- [x] Explain division by zero, invalid logarithms, and other math errors while preserving the stack, unfinished entry, memory, and undo history.
- [x] Refine the keypad and shift highlighting, label X and Y, and show five stack levels by default with more visible in taller windows.
- [x] Add German, simplify settings, and choose the decimal separator automatically from the locale.
