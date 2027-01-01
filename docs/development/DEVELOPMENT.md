# OmaRPN development

## Building and testing

The build requires CMake, a C++17 compiler, make, pkg-config, libedit, ncursesw (Arch package `ncurses`), GMP, GNU MPC (Arch package `libmpc`), MPFR 4.2 or newer, and the Qt 6 packages listed in [Build from source](../manual/install.md#build-from-source).

The default Linux build also requires `simdjson` 5 or later, `llhttp` 9 or
later and `libsodium` for [MCP](#local-mcp-server). Configure with
`-DOMARPN_BUILD_MCP=OFF` to omit the server and these dependencies.

Install `ccache` optionally to reuse C++ compilations across builds. CMake
detects it on each configure and respects an existing compiler launcher.
Use `ccache -s` to inspect local hits. Configure with
`cmake -S . -B build -DOMARPN_USE_CCACHE=OFF` to opt out or set the option
back to `ON` to restore detection. Arch package builds disable caching.

| Command | Purpose |
| --- | --- |
| `bin/build` | Build `build/omarpn`, `build/omarpn-cli` and `build/omarpn-tui` |
| `bin/test` | Rebuild and run the terminal, CLI, TUI, MCP, headless and offscreen Qt tests |
| `bin/check-mcp-builds` | Check Linux headless defaults, CLI-only opt-out and each single transport |
| `bin/numeric-test` | Compare 10,000 calculations against independent references |
| `bin/coverage` | Check line coverage and report branch coverage with GCC and gcov |
| `bin/sanitize` | Run the same suites under AddressSanitizer, LeakSanitizer and UndefinedBehaviorSanitizer |
| `bin/dist` | Create a source archive and print its SHA-256 checksum |

For live model comparisons, follow the [story solver evaluation guide](llm-evaluation.md).

The model tests use synthetic credentials and ephemeral loopback ports.
Run `bin/test -R '^llm'` for the Qt transport checks and Python standard-library
fixtures driving each built terminal client. The TLS test uses the OpenSSL CLI
to generate a temporary untrusted certificate. CI runs these through the normal
test suite. Socket restrictions cause a test failure. No provider, model,
personal settings or internet access is required.

For full assistant coverage, install [sqlite-vec](../manual/models.md#retrieval-diagnostics)
and run `build/omarpn_llm_driver --check-vec` after building. Without it,
both conversation suites skip and CLI line coverage can fall below the
required minimum. [Native CI setup](../../.github/ci/setup) builds a
checksum-pinned extension for test, coverage and sanitizer jobs. Package
jobs leave it out to check the missing-extension path.

CI runs QML linting, validates the desktop entry, and requires **100% line coverage** for `src/backend.cpp`, `src/decimal.cpp`, `src/program.cpp`, `src/algebra.cpp`, `src/restricted.cpp`, and `src/keypad.cpp`. The CLI minimums are 95% for `cli.cpp`, `terminal.cpp` and `hp48.cpp` and 90% for `clieditor.cpp`, `terminalinput.cpp` and `clisessions.cpp`. Inspect `build/coverage/coverage.txt` for per-file line and branch results and the adjacent `*.cpp.gcov` files for individual branches. Branch counts include compiler-generated paths and can vary across toolchains, so CI reports them without a threshold.

The generated tests use seed 4829107 to reproduce nested RPN, algebra, list and HP 48 transfer cases. They run as part of `bin/test`. The Hyprland event tests need permission to bind temporary Unix sockets.

`bin/sanitize` builds separately under `build/sanitize/` and accepts CTest arguments such as `-R cli`. CI runs this extra pass on x86_64. Leak detection is enabled by default. Run `bin/sanitize --repeat until-fail:2` to check each suite twice. CTest selects the compose input method for the offscreen Qt tests so desktop input plugins do not affect the results. The installed application keeps the desktop’s input method.

See the [roadmap](../../ROADMAP.md) for planned work. When [reporting a calculation issue](https://github.com/echothreellc/omarchy-omarpn/issues/new?template=01-calculation.yml), include the starting stack, exact key sequence, angle mode, display settings, expected result, and actual result.

### Measuring CTest parallelism

Local test, coverage, sanitizer and Arch package runs default to two workers.
CI uses three for the standard suite on both architectures and two for the
other workloads. Each suite uses one slot. CTest gives longer suites a head
start using the `COST` settings in CMakeLists.txt. Compiler parallelism is
separate. Keep a single worker for investigating timing or memory failures.

```sh
CTEST_PARALLEL_LEVEL=1 bin/test
bin/test -j3
bin/test -j3 --repeat until-fail:2 -R '^llm-(conversation-)?(cli|tui)$'
```

To compare schedules on Linux, run `CTEST_PARALLEL_LEVEL=3 bin/test --measure`
as the standard CI jobs do. This builds first, then times the full suite.
For repeated comparisons without rebuilding, run these commands on the same
machine under similar load.

```sh
python3 tests/ctest_timing.py 1
python3 tests/ctest_timing.py 2
python3 tests/ctest_timing.py 3
```

Compare suite names, results and skips in the separate JUnit XML reports
under `build/` before comparing elapsed times. The 200 ms process-tree RSS
samples can miss short peaks and count shared pages more than once.
Run only one CTest invocation per build tree at a time, since CTest shares
logs and scheduling history and GCC coverage writes counters alongside objects.

Keep CLI and TUI sessions, caches, history and pseudo-terminals private to
each suite. Use ephemeral ports for loopback servers and temporary directories
for Hyprland sockets. Keep the Qt desktop test offscreen with its own clipboard.
Watch for races around resize, redraw, cancellation and partial HTTP replies
when increasing concurrency.

## Contributing terminal changes

Start with the [CLI](../manual/cli.md) and [TUI](../manual/tui.md)
manuals. Reproduce the behavior with `--fresh --no-config` in each client.
For changes involving persistence, set both `XDG_CONFIG_HOME` and
`XDG_STATE_HOME` to fresh absolute directories under `build/`. The clients
share interactive settings, startup scripts, history and session locks.

| Change | Where to test |
| --- | --- |
| Commands, reports, session transitions and rollback | [Shared terminal tests](../../tests/terminal_tests.cpp) |
| CLI editing, raw history, pipes, JSON and script arguments | [CLI tests](../../tests/cli.sh) |
| Palette delay, keys, paste, clipboard, resize and terminal restoration | [TUI tests](../../tests/tui.py) |
| Shell completion protocol and real Bash, Zsh and Fish interactions | [Protocol](../../tests/completion.py) and [shell](../../tests/shell_completion.py) tests |

Test a new slash command in both clients. Check partial input, help,
highlighting and completion, including names containing spaces. Keep
bare `/` available for division. Check cancellations and failures against
the original draft, stack and undo history. For save changes, load a
fixture from [tests/fixtures](../../tests/fixtures), reopen it after a change
and check that interrupted writes and unsupported records preserve data.

Run `bin/test` first. These additional checks use a private tmux server
and temporary terminal profiles. Run the timing scripts on a quiet machine
and compare the same build type, architecture and terminal dimensions.

```sh
(
  cd build || exit 1
  python3 ../tests/tmux_smoke.py ./omarpn-tui
  python3 ../tests/terminal_timing.py ./omarpn-cli ./omarpn-tui
  python3 ../tests/completion_timing.py ./omarpn-cli ./omarpn-tui
)
```

The terminal timings report the first sample and median of ten further
runs. They cover a full 100-level stack, F11 on a 32 × 32 matrix,
10,000 history entries and immediate Tab completion. The separate shell
measurements include process startup and compare zero and 500 sessions.
The timings have no speed threshold. Follow the [release checks](releasing.md)
for live emulators, SSH and native packages.

## Numerical differential testing

See the [design proposal](../proposals/NUMERICAL_TESTING.md) for the comparison rules, case selection and the first rounding defect found.

Install `python-mpmath` for this test only. Alternatively, use
`uv pip install --target build/numeric-deps mpmath` from the repository root.
The launcher builds a test-only executable linked against `omarpn_core`.
Neither Python nor the test executable ships with the calculator.

```sh
bin/numeric-test                            # 10,000 cases with a new seed
bin/numeric-test --extended --seed 4829107  # 100,000 cases in CI
bin/numeric-test --stress --seed 4829107    # 1,000,000 cases
bin/numeric-test --count 2000 --seed 73
bin/numeric-test --seed 4829107 --case 15186
```

To check complex linear algebra separately, run `bin/build` and then
`PYTHONPATH=build/numeric-deps MPMATH_NOGMPY=1 python3 -B tests/complex_arrays.py`.
This uses 85-digit references for square and rectangular matrices. It
compares solves, inverses, determinants and singular values, and checks
factor reconstruction, unitarity and eigenpair residuals from typed CLI output.

Every `bin/numeric-test` run starts with fixed boundary checks. Subsequent cases cycle through
arithmetic, extreme exponents, cancellation, chained operations, exact
fractions, statistics, roots, powers, logs, exponentials, trigonometry,
hyperbolic functions, factorials, domain errors, rectangular complex arithmetic,
magnitudes, principal angles, complex directions, square roots, integer
powers, exponentials, logarithms, complex powers, general roots and all 12
complex trigonometric and hyperbolic functions. Inverse cases include both
sides of each branch cut.
Each case gets its own
random generator derived from the seed and one-based case number. The
driver starts a clean calculator for each expression.

The reference uses Python decimals, exact fractions and integers, and the
pure-Python backend of mpmath. It uses 250 decimal digits for inexact work
and rounds intermediate stack results to 64 digits with ties to even.
Complex integer powers use repeated decimal multiplication at 3,000 digits
to preserve halfway cases independently of the engine.
It checks exact fraction labels and expected error messages separately.
Any discrepancy fails the run, including a single last-place difference.
For UTPF with even degrees, a terminating binomial sum can verify a
decimal midpoint exactly. For example, case 92078 with seed 4829107
uses `34 42 7 utpf`. Sum the binomial probabilities for 21 through 37
successes in 37 trials with success probability 3/20. The exact tail
ends in 3125, and ties-to-even retains 312. The calculator checks possible
midpoints this way when the degrees sum to at most 1,024 and the
absolute binary exponent of the input is at most 256. Larger cases
keep the high-precision beta evaluation to bound rational arithmetic.

The runner recalculates mismatches at 500 digits to detect an unstable
reference. A timeout or premature driver exit also fails the run.

On failure, inspect `build/numeric-<seed>-failures.jsonl`. Each record
includes the input, seed, case number, expected and actual outputs and
failure category. Replaying a single case uses a separate report. CI
uploads failures by architecture. Keep the original expression when
reporting a discrepancy, since the generator can change between revisions.
Add a permanent regression in `tests/omarpn_tests.cpp` for each confirmed bug.

## Building another frontend

For an Apple silicon desktop build, see the
[macOS manual](../manual/macos.md#experimental-desktop-app). It covers local
installation, creating a self-contained bundle, and building a Developer ID
signed, notarized disk image with the custom volume icon.

For iPhone and iPad, see [building for iOS Simulator](ios-simulator.md).

SQLite 3.31 or later enables the optional terminal embedding cache. Use `-DCMAKE_DISABLE_FIND_PACKAGE_SQLite3=ON` to build without it.

The [design proposals](../proposals/README.md) cover [local MCP access](../proposals/MCP.md) for assistants and [ports to macOS, Windows, and iOS](../proposals/CROSS_PLATFORM.md).

All four frontends share `omarpn_core`. It uses Qt 6 Core, GMP, MPFR and GNU MPC. Qt Quick and window management stay in the desktop client. Both terminal clients use Qt Network for optional model requests. The TUI uses ncursesw and optionally calls `wl-copy` for local Wayland copies. The desktop and TUI use the same Omarchy language catalogs.

To build and test just the engine and command-line client, run these commands from the repository root.

```sh
cmake -S . -B build/headless -DOMARPN_BUILD_GUI=OFF -DOMARPN_BUILD_TUI=OFF -DOMARPN_BUILD_MCP=OFF
cmake --build build/headless
ctest --test-dir build/headless --output-on-failure
./build/headless/omarpn-cli --keys 3 enter 4 + left sqrt
```

This computes (3 + 4)². The JSON output includes `"rows":["49"]`. With `--keys` alone, the client reads one key per line from standard input and emits a JSON snapshot after each key. The process keeps the same stack until it exits. For example, `printf 'paste 1.25\nenter\n+\n' | ./build/headless/omarpn-cli` finishes with 2.5.

On a fresh configure, `OMARPN_BUILD_TUI` defaults to the value of
`OMARPN_BUILD_GUI`. Set both explicitly when reusing a build directory.
Use `-DOMARPN_BUILD_GUI=OFF -DOMARPN_BUILD_TUI=ON` for both terminal clients
or `-DOMARPN_BUILD_TUI=OFF` to skip ncurses discovery. The TUI test uses
Python 3.11 or later, `script` from util-linux and a pseudo-terminal. Run `bin/test -R '^tui$'` or
`python3 tests/tui.py /usr/bin/omarpn-tui` to check an installed binary.

The [TUI event loop](../../src/tui.cpp) submits commands through
[the workspace](../../src/tuiworkspace.cpp). Keep ncurses drawing, terminal
modes and key decoding in [tuiscreen.cpp](../../src/tuiscreen.cpp). Route
program pauses through [tuiprogram.cpp](../../src/tuiprogram.cpp) and keep
help, actions and footer bindings together in [tuimenu.cpp](../../src/tuimenu.cpp).
The TUI and desktop load the same [catalogs](../../src/catalogs.qrc).

[tuieditor.cpp](../../src/tuieditor.cpp) keeps draft text, character offsets,
selection and edit history independent of the calculator. The layout
maps character positions to terminal cells. [tuiexternal.cpp](../../src/tuiexternal.cpp)
handles the private editor file. The terminal tests use isolated editor
scripts and check file permissions, failure recovery and import without
submission.

For a terminal frontend, link `omarpn_terminal`. This internal library depends
on `omarpn_core` and works without a terminal editor or display server.

- [terminal.h](../../src/terminal.h) exposes configuration, help, evaluation and
  `Terminal::Workspace`. Open the session before running startup. Attach
  interactive program callbacks after startup. Submit each completed command
  once and render the returned action and diagnostics. Read the backend
  directly for redraws. Session messages go to caller-supplied text streams.
- [terminalinput.h](../../src/terminalinput.h) provides completion, continuation
  detection, semantic highlighting and program key codes. Convert QString
  offsets to display columns in the frontend.
  Use `completeInteractive()` only for local terminal editors. It may read
  directory entries for `/run`, `/import` and `/export`, and saved session names
  for `/session` and `/config set default_session`. Ordinary `complete()` and highlighting do
  not enumerate paths.
- [terminal_tests.cpp](../../tests/terminal_tests.cpp) exercises the library directly
  and compares a saved CLI session when `script` is installed. Run it with
  `bin/test -R '^terminal$'`.

For a C++ client, link `omarpn_core` and include [backend.h](../../src/backend.h). Create one `Backend` per independent calculator.

```cpp
Backend calc;
calc.press("8");
calc.press("enter");
calc.press("2");
calc.press("/");
const auto screen = calc.display();
const auto rows = screen.value("rows").toStringList();  // ["4"]
```

Read `display()` initially and after each `changed()` signal. The returned map is a snapshot. Send physical key IDs to `press()` even when a shifted legend is showing. For example, `left` followed by `sqrt` squares x. The engine handles the shift and resets it after the operation.

| Display field | Meaning |
| --- | --- |
| `observations` | Number of values in the single-variable statistics dataset. |
| `rows`, `depth`, `editing` | Formatted strings in stack order, with x last. An unfinished entry follows x and does not count toward depth. |
| `wordEntry` | True when the current token starts with `#`. |
| `hexLegends` | Permanent hexadecimal legends indexed by digit key, active when `hexEntry` is true. |
| `commands`, `left`, `right` | Current actions and alternate legends indexed by key ID. An absent command uses the key ID itself. |
| `shift`, `second`, `hyperbolic`, `degrees`, `angleUnit` | Active modes. `angleUnit` gives DEG, RAD or GRAD. Shift is empty, `left`, or `right`. |
| `base`, `wordSize`, `baseMenu`, `angleMenu`, `disabled` | Active base, unsigned word width in bits, which selector is open, and unavailable physical keys. |
| `options`, `decimalComma` | Display settings and the effective decimal separator flag. |
| `error`, `canUndo`, `canRedo` | Status message and history availability. |

Send `angles` to toggle the angle selector and `deg`, `rad` or `grad` to set the unit. Send `base` to toggle the selector and `bin`, `oct`, `dec`, or `hex` to select a base. Use `stws` to consume X and set the width (1–64 bits) and `rcws` to push the current width. Ordinary input is decimal. Send `#` to begin a word. During HEX word entry, `hexA` through `hexF` enter digits directly. For example, `./build/omarpn-cli --keys hex '#' hexF hexF dec` returns `#255d`.

To select a one-word base, send `# base D` for HEX or use the lowercase suffix actions `b`, `o`, `d` and `h`. A keyboard frontend can send `word` followed by one character as a single key ID to preserve case and defer digit validation until a suffix or commit. For example, `./build/omarpn-cli --keys bin '#' wordF wordF wordh enter` returns `#11111111b`. Touch digits follow the active input base.

The [keypad](../../src/keypad.cpp) handles A–F, `second`, `left`, `right`, `cancel`, and settings keys. Use `undo` and `redo` for individual changes or `undoEntry` and `redoEntry` for whole entries. The [desktop adapter](../../src/calculatorview.cpp) supplies clipboard text as the second argument to `press("paste", text)` and writes the `copyText` returned by `press("copy")`. Use that value for full precision. The display rows may be rounded.

### Local MCP server

Linux builds and the main Arch package include `omarpn-mcp` by default.
The executable requires an explicit transport and starts no background
service. Use `cmake -S . -B build -DOMARPN_BUILD_MCP=ON` once if your
build cached the previous OFF default. The standard suite includes all
enabled transports. Socket tests require Unix and loopback access.
Use `python3 -B tests/mcp_complex.py build/omarpn-mcp` to repeat the
[complex array probes](../proposals/MCP-MATH.md#phase-49-delivery).
An optional second executable argument points to a pre-4.9 server for
schema and result comparison. The stdio probes run locally without a model.
The regular suite runs shared vector and matrix examples over each enabled
transport. Check the optional unified pilot when changing typed schemas.

For a separate headless MCP build and component install, run

```sh
cmake -S . -B build/mcp -DOMARPN_BUILD_GUI=OFF -DOMARPN_BUILD_TUI=OFF -DOMARPN_BUILD_MCP=ON
cmake --build build/mcp --target omarpn-mcp omarpn-mcp-probe omarpn-mcp-peer-test omarpn-mcp-spectrum-test
ctest --test-dir build/mcp -R mcp --output-on-failure
cmake --install build/mcp --component mcp --prefix "$PWD/build/mcp-stage"
bin/mcp-test --spawn "$PWD/build/mcp-stage/bin/omarpn-mcp" --group all
```

Select transports independently with `OMARPN_MCP_HTTP`, `OMARPN_MCP_STDIO`
and `OMARPN_MCP_UNIX`. All default on in an enabled server build. Keep at
least one enabled. Omit the HTTP probe, llhttp and libsodium when HTTP is
disabled. Omit the peer test target when Unix sockets are disabled.
The [local setup guide](../manual/mcp.md) covers all three transports.
For HTTP, omit `--json` for human-readable events
on stderr. The ready event reports the actual loopback URL. Omit `--port`
for 4848. Use `ctest --test-dir build/mcp -R mcp-protocol -V` for a
disposable authenticated test with no secret on the command line.
The [protocol fixtures](../../tests/mcp_protocol.py) send a separate POST
to `/mcp` for each request. For example, the following discovery body uses
`Mcp-Method: server/discover` and `MCP-Protocol-Version: 2026-07-28` alongside
the bearer, JSON content type and Accept headers for JSON and event streams.

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "method": "server/discover",
  "params": {
    "_meta": {
      "io.modelcontextprotocol/protocolVersion": "2026-07-28",
      "io.modelcontextprotocol/clientCapabilities": {}
    }
  }
}
```

The default revision is 2026-07-28. Older initialization-based clients
can select a dedicated listener with `--http --protocol 2025-06-18`.
The two modes never switch revisions automatically.

With Codex installed, verify the manual's three example configurations
against the packaged executable from the repository root. This optional
[inventory check](../proposals/MCP.md#codex-phase-3) uses temporary homes,
a private socket and an ephemeral HTTP port. It starts no model turn.

```sh
python3 -B tests/mcp_codex.py /usr/bin/omarpn-mcp /usr/bin/codex
```

For `tools/list` on the default listener, change the method in both places and use a new ID.
The result lists the [stateless math tools](../manual/mcp.md) and read-only
`list_operations`. For a
calculation change both methods to `tools/call`, add `Mcp-Name: calculate`
and add `"name":"calculate"` and `"arguments":{"tokens":["3","4","+"]}`
to `params` alongside `_meta`. The stored value and display are both
`"7"`. See [arithmetic fixtures](../../tests/mcp_calculate.py) for failures
and precision options.

For local development with synthetic data only, start a separate instance
with `./build/mcp/omarpn-mcp --http --port 0 --trace`. Successful scalar `calculate` inputs
and stored results will be visible in terminal scrollback. The server
rejects trace mode with redirected stderr, persistent credentials or JSON
events. Default logs show counts and status codes without operands.

Use a trusted local account and a private absolute `XDG_RUNTIME_DIR`.
Ephemeral credentials require a filesystem supporting unnamed temporary
files and atomic linking. Ctrl+C or SIGTERM removes the owned token.
After an abnormal exit, check that no instance owns the port or the lock,
verify the owner, type and permissions of the stale
`$XDG_RUNTIME_DIR/omarpn-mcp/PORT.token`, then remove only that stale file
before restarting. Leave the empty lock file in place. Never reuse a stale
token. For persistent mode supply an absolute `--token-file` path and follow
the [credential and local trust requirements](../proposals/MCP.md#local-http-credentials).
Use the server without elevation, with unrelated descriptors closed and
provider secrets excluded from its launch environment.

### Isolated MCP image

Build the committed revision from the repository root. The build uses
only tracked files from HEAD. Run on a Linux host with cgroup v2.

```sh
bin/mcp-image-build podman
python3 -B tests/mcp_image.py podman localhost/omarpn-mcp:test
podman save localhost/omarpn-mcp:test >build/oci/image.tar
bin/mcp-image-scan
```

Substitute `docker` for `podman` throughout to use Docker. The scan downloads
a checksum-pinned Trivy executable and its database. Inspect
`build/oci/sbom.spdx.json` and `build/oci/scan.json`. High or Critical
findings stop release. For refresh instructions see the
[container review](../proposals/MCP-THREAT-MODEL.md#phase-47-container-review).
See the [manual](../manual/mcp.md#isolated-stdio-with-docker-or-podman)
for both launch commands and the
[release checklist](releasing.md) for registry operations.

### Command verification

For commands based on the HP 48G/GX, use the
[Pocket Guide menus](https://literature.hpcalc.org/community/hp48g-pg-en.pdf#page=20)
for names and the [User’s Guide](https://www.hp.com/ctg/Manual/c00442262.pdf)
stack diagrams for behavior. Flag naming and key conflicts before implementation.
If a diagram is ambiguous, try the example on a calculator or emulator and
record the model. Leave unresolved overloads open. Identify later-model
behavior and OmaRPN extensions explicitly in help and tests.

Cite the manual page in regression tests. Exercise accepted object types,
operand order, result count and order, and error recovery with the original
stack and session intact. Use distinct inputs so a reversal is visible.

For arrays and statistics, pay particular attention to these cases.

- Check two-dimensional CROSS, coordinate modes and the argument order of
  →V2, →V3 and V→. Check dimension forms for SIZE, CON, RDM and RANM,
  including resize order, padding and random range.
- Trace index updates for GETI and PUTI, operand order for SUB and REPL,
  and output levels for row and column conversions. Check rectangular
  matrix division separately from LSQ and record decomposition output order.
- Check when Σ+ consumes multiple scalar levels. Trace ΣDAT and ΣPAR through
  clearing and replacement, including invalid selections and XCOL/YCOL.
- Check model transforms, coefficient order, prediction domains, CORR and
  COV behavior, and BESTFIT ties. For distributions check parameter order,
  degrees of freedom and tail direction.

### Named programs

The [shared instruction parser](../../src/program.cpp) maps expression tokens to
backend actions. For a direct client, use `press("program", "cube << 3 ^ >>")`
to define a program and `press("call", "cube")` to execute it. Inspect the
source with `program("cube")`. Nested operations use `apply()` so the outer
call owns rollback, undo and the change notification.

[Algebraic expressions](../../src/algebra.cpp) use the same backend. Send
`press("paste", "'cube(x)=x^3'")` followed by `press("define")` to store a
function. Use `press("call", "cube")` to invoke it or paste a quoted
expression and send `press("eval")`. Use `Backend::tokenize()` for CLI lines
so quoted expressions containing spaces remain one operand.

For interactive programs, register a `setProgramPrompt` callback. It receives
a prompt, an editable string pointer (null for `msgbox`) and
`Backend::InputOptions`. The engine resolves [input options](../manual/interactive.md#interactive-programs)
before calling the frontend. The cursor is a zero-based Unicode character
offset, with −1 for end of line. Return false to cancel. When syntax
verification fails, the engine calls again with `retry` set and the previous
reply ready for editing. Keep responses out of command history.

### HP 48 transfer checks

[The translator](../../src/hp48.cpp) targets the ASCII transfer format in
[The HP 48 Handbook, pp. 46–47](https://literature.hpcalc.org/community/hp48-handbook-ed1.pdf#page=46).
Add a round trip in `tests/cli.sh` for each new spelling. Check the encoded
bytes independently, since two matching translation errors can cancel out.

For a ROM check, use an isolated HP 48GX with
[revision R](https://www.hpcalc.org/details/4368). Export a game, decode
its T(3) escapes to HP character bytes, and load the body without the
header as a string. Run `OBJ→` followed by `EVAL`. This exercises the
calculator's parser and runtime separately from the transfer link.

The initial x48ng checks used **11** in Fleet Command, **1** then **Enter**
in Blackjack, **11** in Tic-tac-toe, **1234** in Signal Lock and **0** in
Echo Hunt and Lunar Descent. For Rock Paper Scissors, use **11** for
Classic and **25** for Spock in the five-move game. Check the next display
after input. Use a clean directory for each game to isolate its helpers.

### Programmer and stack keys

Send the physical key ID after `left` or `right`. The table lists the resolved actions in [keypad.cpp](../../src/keypad.cpp). For example, **#B** is `right` followed by `shl`.

| Physical key | After `left` | After `right` |
| --- | --- | --- |
| `.` | `e` | — |
| `#` | `r2b` | `b2r` |
| `swap` | `undo` | `roll` |
| `base` | `maskl` | `maskr` |
| `and` | `nand` | `bset` |
| `or` | `nor` | `bclr` |
| `xor` | `not` | `btst` |
| `shl` | `rol` | `popcount` |
| `shr` | `ror` | `asr` |
| `7` | `over` | — |
| `8` | `drop` | — |
| `9` | `%` | — |

Refresh `disabled` after each shift. During BIN word entry, for example, pressing `left` enables keys 7–9 for OVER, DROP and %. When BASE is open, A–F select `bin`, `oct`, `dec`, `hex`, `stws`, and `rcws` in that order.

AND, OR, XOR, NOT, NAND and NOR use Boolean logic for ordinary operands and bitwise logic if any operand is a word. Bitwise operations use the selected word size in every base. For shifts, rotations, and bit addressing, Y holds the word and X holds the count or zero-based position. For `+`, `-`, `*` and `/`, a word operand triggers `r2b` conversion of its real counterpart. Two real operands keep full precision in every base. See [Programmer keys](../manual/bases.md#programmer-keys) for details.

Try an 8-bit rotate followed by a population count in the headless frontend. The first command returns `#3h` in HEX and the second returns `#2h`.

```sh
./build/omarpn-cli --keys 8 base E base D '#' 8 1 enter 1 left shl
./build/omarpn-cli --keys 8 base E base D '#' 8 1 enter 1 left shl right shl
```

### Restricted calculations

For proposed calculations, use [restricted.h](../../src/restricted.h). Capture a
`Restricted::Target` on the backend thread **before** submitting a request.
Evaluate the complete token list in isolation and show the preview only on
success. Keep the original target through review. After explicit approval,
call `accept` on the backend thread and check its return value.

```cpp
Restricted::Target target(calc);
const auto result = Restricted::Calculation::evaluate(
    Restricted::Profile::Story, {"180", "2", "30", "60", "/", "+", "/"});
// result.display() and result.fullText() both return "72".
// After review, target.accept(result) pushes the stored value once.
```

A session restore, calculator change or successful acceptance invalidates
the target. Discard it on cancellation or request replacement. The caller
owns request identity and consent. The evaluator has no network or session I/O.

## Compiler cache in CI

The native jobs restore only `build/ccache`. Successful pushes to `main`
can save a compressed snapshot once per UTC day for each architecture,
task and GCC/ccache version pair. PRs and tags only read caches. Package
jobs skip the cache entirely. Increment the schema prefix in
`.github/ci/compiler-cache` to abandon old snapshots after a policy change.

Each standard build gets 64 MiB, numerical comparisons 32 MiB, coverage
224 MiB and x86_64 sanitizers 384 MiB. That budgets 1 GiB across seven
jobs per daily generation. ccache evicts older objects before upload.
GitHub manages eviction of whole snapshots. Toolchain changes can create
extra generations, so check `gh cache list` when investigating cache churn.

Each cached job in **Test** writes a summary with build and link time, direct
plus preprocessed hits, misses, hit rate and storage use. Counters reset after
restore. Compare the build phase with the job duration in **CI timings** to
see how much time remains in setup, transfers and tests.

Run `python3 tests/compiler_cache.py` with GCC and ccache installed to compare
uncached and cached objects, change a header and check that warm builds restore
coverage notes and sanitizer instrumentation. The probe uses a disposable
cache under `build/` and runs in both native test jobs. To measure a full
rebuild, run `cmake --build build --clean-first -j"$(nproc)"` twice with the
same dedicated `CCACHE_DIR`. Use `ccache -s` to check the counters after each run.

## CI timing and retries

After metadata validation, [Test](../../.github/workflows/test.yml) starts
nine [native Arch jobs](../../.github/workflows/native.yml) and two
native container jobs. The latter run the same image under Docker and
Podman on each of AMD64 and ARM64, generate SPDX inventories and reject
High or Critical vulnerability findings.
Both architectures build and test, package and install, measure coverage
and run numerical comparisons. Only x86_64 runs sanitizers. A failed job
leaves its siblings running. Use GitHub’s **Re-run failed jobs** for a
transient failure. Check **All checks passed** before merging.

The **CI timings** workflow reports each completed Test attempt in its job
summary once the reporting workflow is on the default branch. It reads only
GitHub metadata and runs independently of the release gate. From the checkout,
use an authenticated GitHub CLI to inspect a completed run locally.

```sh
bin/ci-timings 52116527640
bin/ci-timings 52117787522
bin/ci-timings 52118861069 --attempt 1
```

Use the [v0.9.0 results](releases/v0.9.0.md#ci-timings) as the current
reference. The successful PR took 7m 45s and main took 8m 56s. The tag
needed a separate visibility retry. The tool still compares successful
first attempts with the historical v0.8.0 runs below. For retries, check
job start times because the API can include previously completed jobs.

| v0.8.0 baseline | Elapsed | Runner minutes |
| --- | ---: | ---: |
| [PR](https://github.com/echothreellc/omarchy-omarpn/actions/runs/51878089561) | 17m 38s | 32.1 |
| [Main](https://github.com/echothreellc/omarchy-omarpn/actions/runs/51880087067) | 21m 04s | 35.4 |
| [Tag](https://github.com/echothreellc/omarchy-omarpn/actions/runs/51882428493) | 18m 43s | 32.7 |

Queue time measures job creation to start. Runner minutes sum job durations,
excluding skipped jobs and the separate reporting workflow. The first failure
uses the earliest failed step completion, falling back to job completion.
The [failed package check](https://github.com/echothreellc/omarchy-omarpn/actions/runs/51875783850)
took 18m 51s to surface. Compare successful first attempts with the same
event type. Retries may run only a subset of jobs and are reported separately.
Check queue delays and the slowest job before tuning parallelism.

## Packaging and releases

Follow the [release checklist](releasing.md) from preparation through post-release verification.

The default Linux install and the `omarpn` Arch package include the desktop, CLI, TUI and MCP executables.
The Arch package installs the [manual](../manual/README.md) under
`/usr/share/doc/omarpn/docs/manual/`. Verify the packaged examples with
`omarpn-cli -f /usr/share/doc/omarpn/docs/examples/hypot.rpn 3 4` (expected 5).
Keep libedit, ncurses, llhttp, libsodium and simdjson in the package runtime dependencies.
Build and test against the target Arch repositories. A library upgrade can
change the shared library name even when the minimum version is satisfied.
Rebuild affected packages and run `bin/check-installed` in a fresh installation.
The [CLI-only build](#building-another-frontend) explicitly disables MCP.

Before tagging each release, update the [roadmap](../../ROADMAP.md). Group completed work under the new version and link to its GitHub release. The release workflow uses the checked items in that section as the release notes and appends the build checksums.

On Arch Linux, install the build dependencies above and the additional packaging dependencies, then run the package build as a regular user. Use the version in `CMakeLists.txt`.

```sh
sudo pacman -S --needed desktop-file-utils hicolor-icon-theme qt6-wayland ttf-liberation xdg-desktop-portal
bin/package "v$(bin/dist --version)"
(cd build/release && sha256sum --check SHA256SUMS)
```

`bin/package` fills in the version and source checksum in [the Arch recipe](../../packaging/PKGBUILD.in), builds and tests the archived sources with `makepkg`, and writes the package, source archive, and checksums to `build/release/`. For the source archive alone, run `bin/dist`.

**Pushing a version tag publishes automatically.** Follow the
[three-phase checklist](releasing.md) to prepare metadata, qualify the PR
and tag the exact verified merge commit. After the GitHub Release succeeds,
the `ghcr-release` environment requires approval for container publication.

GitHub Actions builds and tests the packages on native x86-64 and ARM64 runners. Each job installs its package in an Arch container and checks all four executables. The installed MCP harness checks discovery, successful calls, refusal, recovery and shutdown on all three transports. It runs a CLI calculation and the TUI pseudo-terminal tests without a display, then launches the desktop calculator offscreen. On pushes, a separate job verifies both packages and checks that the source archives match. Only a validated version tag publishes both packages, one source archive, and a combined `SHA256SUMS` file.

Keep GitHub release immutability enabled. Before tagging, update the README package links, filenames, verification command and `SHA256SUMS` link together. The workflow publishes the hashes in the release notes and checksum file.

After publication, verify both packages with `gh release verify-asset` and compare them with the CI artifacts. Test that a missing or mismatched checksum prevents installation. Never replace a published package or reuse a tag.

## Persistence formats

The desktop profile stores a binary session under the QSettings key
`session`. The CLI and TUI share a binary file named `session` per workspace.
All three use Backend serialization with big-endian QDataStream (Qt 6.0).
The stream version fixes Qt's encoding independently of our schema.

Legacy state records start with a double-list count or RPN1–RPN7, RPNA
or RPNC. Optional RPNE, RPND and RPNB prefixes carry fit model, columns
and polar mode. RPN8 wraps state and undo/redo records. RPN9 adds results.
The frozen `tests/fixtures/legacy-session.bin` comes from 08b5f92 using
paste 6, paste 7, multiply, record result, paste 9, undo. Keep fixtures
independent of the current writer. Earlier formats also have inline
fixtures in the Qt session compatibility tests.

Version the binary schema and desktop preferences independently from app
releases. Read older records into memory and migrate on the next changed
save. Reject unsupported versions or invalid data before replacing live
state or writing to disk. Keep command history as raw lines and leave
text configuration, RPN programs and temporary locks outside this format.

Binary format 1 starts with ASCII `OMARPN`, one unsigned version byte
(1), and one ASCII kind byte (`S` for standalone state, `H` for a session
with history). The payload uses the legacy record layout above. Its nested
states share the outer version. The final 32 bytes are the raw SHA-256
digest of all preceding bytes. Verify before decoding and still validate
every field. This detects accidental damage and provides no authentication.

Desktop preferences use the QSettings key `preferencesVersion` (1).
An absent key identifies legacy settings. Only those profiles interpret
`swap=true` as a comma separator when `separator` is absent. A changed
save writes the explicit separator and drops the obsolete key. An unknown
version opens a temporary window without saving. The binary session has
its own integrity check even when embedded in the desktop profile.

### Embedding cache compatibility

Use SQLite `user_version` for storage migrations. Keep document formats
independent in `Cache::Formats` (`src/vectorcache.h`). Bump the affected
catalog when changing document construction, preprocessing, embedding
prefixes or vector normalization. Bump both for a shared change. Editing
one entry needs no bump. The hash of the exact text sent to the provider
invalidates that entry alone. A solver prompt edit does not change vectors.
