# OmaRPN on macOS, Windows, iOS, iPadOS, and watchOS

**Phase 1 shipped in v0.9.2.** [Roadmap](../../ROADMAP.md#cross-platform-support) · [All proposals](README.md)

**Omarchy is OmaRPN’s primary platform.** Its desktop experience guides the design of the shared interface. If another platform needs different behavior, implement it in that port.

Preserve live Omarchy theme and language changes, launcher integration, keyboard and touch controls, and the compact floating window that respects manual tiling. Continue building and testing native Arch packages for x86-64 and ARM64.

The [native macOS terminal clients](#native-terminal-clients) ship through Homebrew. The [Apple mobile builds](#phase-4--ios-and-mobile-evaluation) have reached private TestFlight. The first Windows deliverable is a [native desktop ZIP](#windows). Keep one repository, one version number, one numerical accuracy standard, and a shared release process.

The [experimental Mac desktop build](#experimental-mac-desktop-build) can
proceed independently without changing the release sequence.

The [calculator engine](../../src/backend.h) already accepts key presses and returns display snapshots. The [headless CLI](../../src/cli.cpp) demonstrates that the engine can run independently of the desktop. The native desktop and iPhone/iPad ports use Qt Quick. The Watch prototype uses SwiftUI and links the same C++ calculator engine through a small bridge.

## Native terminal clients

**v0.9.2 — install both clients on Apple silicon with Homebrew.**
The first useful release should let a Mac user install once, calculate in zsh,
save a session, resume it in the full-screen TUI and upgrade without moving
any files. No Docker runtime or desktop installation should be required.
Keep [terminal containers](TERMINAL_CONTAINERS.md) available as a separate
distribution proposal for isolated use.

### Homebrew experience

Install the CLI and TUI from the [public tap](https://github.com/echothreellc/homebrew-tap).
Use the last two commands once a newer release is available.

```sh
brew install echothreellc/tap/omarpn
omarpn-cli "3 4 +"
omarpn-cli
omarpn-tui
brew update
brew upgrade echothreellc/tap/omarpn
```

The first calculation should print `7`. Close the interactive CLI before
opening the TUI. Verify the same stack and history in both, then verify
them again after an upgrade between two releases. Keep preferences, startup
scripts, session data and caches outside Homebrew's installation directory.
Follow the [terminal XDG defaults](../manual/sessions.md) on macOS, including
`~/.config/omarpn-cli/`. Uninstalling the formula should preserve user data.

### Homebrew dependencies and developer setup

Homebrew lists formulas for all required terminal build libraries in
[CMakeLists.txt](../../CMakeLists.txt). Milestone 1A verified discovery and linking on macOS 26.

| Homebrew formula | Role | Check on macOS |
| --- | --- | --- |
| [cmake](https://formulae.brew.sh/formula/cmake) and [pkgconf](https://formulae.brew.sh/formula/pkgconf) | Build tools | CMake ≥ 3.21 and a working `pkg-config` command |
| [qtbase](https://formulae.brew.sh/formula/qtbase) | Qt 6 Core and Network | Find both CMake targets and test TLS with the installed clients |
| [gmp](https://formulae.brew.sh/formula/gmp) | Arbitrary-precision integers and C++ bindings | The [formula enables C++](https://github.com/Homebrew/homebrew-core/blob/HEAD/Formula/g/gmp.rb). Verify `gmpxx` discovery. |
| [mpfr](https://formulae.brew.sh/formula/mpfr) | Real arithmetic | Require MPFR ≥ 4.2 and check stored precision |
| [libmpc](https://formulae.brew.sh/formula/libmpc) | GNU MPC complex arithmetic | Find `mpc.h` and link against the same GMP and MPFR builds |
| [libedit](https://formulae.brew.sh/formula/libedit) | Interactive CLI | Verify `histedit.h`, editing and completion against the selected library |
| [ncurses](https://formulae.brew.sh/formula/ncurses) | Full-screen TUI | The [formula enables wide characters](https://github.com/Homebrew/homebrew-core/blob/HEAD/Formula/n/ncurses.rb). Verify `ncursesw` and Unicode rendering. |
| [sqlite](https://formulae.brew.sh/formula/sqlite) | Optional retrieval cache | Require SQLite ≥ 3.31 for retrieval and test the selected sqlite-vec integration |

For source development, install Apple's [Command Line Tools or Xcode](https://docs.brew.sh/Installation)
for Apple Clang, the macOS SDK and Make. Use `xcode-select --install` if
needed. With Homebrew installed, prepare a terminal development environment
and check the library metadata in zsh.

```sh
brew install cmake pkgconf qtbase gmp libmpc mpfr libedit ncurses sqlite
export CMAKE_PREFIX_PATH="$(brew --prefix qtbase):$(brew --prefix sqlite)${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
export PKG_CONFIG_PATH="$(brew --prefix libedit)/lib/pkgconfig:$(brew --prefix ncurses)/lib/pkgconfig:$(brew --prefix sqlite)/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
pkg-config --modversion gmpxx mpfr libedit ncursesw sqlite3
pkg-config --atleast-version=4.2 mpfr
```

Some formulas are keg-only, so their files may be outside default search
paths. Use the active prefixes for this build and inspect the CMake cache
and `otool -L` output for accidental mixing of SDK and Homebrew libraries.
The finished formula should supply its own dependency paths. Users should
only need the single install command above.

For the later desktop build, evaluate [qtdeclarative](https://formulae.brew.sh/formula/qtdeclarative)
for QML, Qt Quick and Quick Controls. Verify the packaged app finds its
modules without Homebrew on the destination Mac. Keep desktop dependencies
out of the terminal formula.

### Packaging sqlite-vec

The [formula template](../../packaging/homebrew/omarpn.rb.in) builds
[sqlite-vec v0.1.9](https://github.com/asg017/sqlite-vec/tree/v0.1.9)
from its checksum-pinned amalgamation under the
[MIT license](../../packaging/homebrew/sqlite-vec-LICENSE). The build
disables sqlite-vec file functions and registers the extension directly on
the dedicated in-memory connection. The on-disk cache never loads it.
The default Linux build retains the ownership and permission checks for
`/usr/lib/vec0.so`. No executable library is loaded from a writable tap.

When updating sqlite-vec, review its license and SQLite requirements,
update the pinned source and checksum in the formula, Mac build and
[Arch test setup](../../.github/ci/setup), and compare binary sizes.
To reproduce the static build, pass `-DOMARPN_SQLITE_VEC_DIR=/absolute/path`
to CMake with the verified `sqlite-vec.c` and `sqlite-vec.h` in that directory.

Before shipping, run `build/omarpn_llm_driver --check-vec` in the test
build and confirm both CLI and TUI conversation suites ran. Verify the
installed clients' diagnostics, a known cosine-distance result, cache reuse
after upgrade and recovery when retrieval is unavailable. Keep ordinary
offline calculations usable independently of sqlite-vec.

### Portability work

Share command parsing, completion, stack rendering data, editor behavior,
model consent and session serialization through the existing libraries.
Keep platform differences close to the operating system calls. Introduce
small interfaces when a second implementation needs them.

| Boundary | Current dependency | Work and acceptance test |
| --- | --- | --- |
| [Build](../../CMakeLists.txt) | pkg-config, required libedit, ncursesw for the TUI | Discover Qt 6 Core and Network, GMP including gmpxx, MPFR, GNU MPC and terminal libraries independently of desktop services. Keep Linux defaults. |
| [Sessions](../../src/clisessions.cpp) and [file transfer](../../src/transfer.cpp) | Linux `renameat2`, `O_PATH` and temporary paths under `/proc/self/fd` | Provide safe native file creation, atomic replacement and no-overwrite moves. Test symlinks or reparse points, contention, interrupted saves, private permissions and recovery. |
| [Interactive CLI](../../src/clieditor.cpp) and [batch input](../../src/cli.cpp) | libedit, poll, termios and ioctl | Separate terminal detection, editing, cancellation and restoration from argument and stream handling. Verify raw history, highlighting and completion. |
| [TUI screen](../../src/tuiscreen.cpp) and [mouse](../../src/tuimouse.cpp) | ncursesw, signals and Wayland clipboard | Test wide characters, colors, resize, paste, selection and terminal restoration. Keep native selection available if clipboard access fails or the session is remote. |
| [Retrieval](../../src/vectorcache.cpp) | Unix locks and a trusted `/usr/lib/vec0.so` | Review library provenance, ownership and native locking per platform. Homebrew prefixes can be user-writable. Evaluate static inclusion of sqlite-vec before relaxing any checks. Preserve offline use and report unavailable retrieval accurately. |

### Develop on Omarchy and build on macOS

Developers can implement the port and diagnose build failures from Omarchy.
Use [GitHub-hosted macOS runners](https://docs.github.com/en/actions/reference/runners/github-hosted-runners)
for native builds. Reserve hands-on Mac testing for the installed experience.

1. Make changes on Omarchy and run `bin/test` locally. Keep both Arch
   package jobs green. Run the additional numerical and coverage checks
   when changing arithmetic or backend behavior.
2. Push the development branch for CI. Use `macos-26` for Apple
   silicon. Check runner
   availability before enabling each job and record `uname -m`, macOS,
   Apple Clang, Homebrew and dependency versions in the job log.
3. Install the build dependencies, configure a clean terminal-only build
   and run the numerical, CLI and TUI suites on macOS. Use pseudo-terminals
   for interactive tests. Check the test report for skipped suites.
4. Review logs from Omarchy, reproduce portable failures locally and rerun
   the macOS jobs after each fix. Retain test reports and optionally upload
   per-architecture binaries for diagnosis. Record the commit and linked
   libraries so testers know which Homebrew dependencies they need.
5. Once the formula exists, test it on a fresh runner outside the source
   checkout. Install from source, run `brew test`, invoke both installed
   clients and rehearse an upgrade with a disposable saved session.

| Automated on macOS runners | Hands-on acceptance on a Mac |
| --- | --- |
| Compile, link and compare full-precision results | Install from the proposed tap in a normal user account |
| Exercise CLI editing, streams and TUI resize through pseudo-terminals | Inspect fonts, colors, Unicode alignment and live resizing in each claimed terminal |
| Send scripted key sequences and test clipboard fallback | Check intercepted shortcuts, mouse selection and copying into another application |
| Verify package contents, session recovery and upgrades | Resume the CLI session in the TUI after a real Homebrew upgrade |

For hands-on trials, follow the [Homebrew experience](#homebrew-experience)
without a source checkout or developer shell settings. Record any extra
setup needed. A green CI run alone cannot establish how the host terminal
renders cells or delivers keyboard and mouse events.

### Phase 1 — Native macOS CLI and TUI

- [x] **1A. Build on Apple silicon.** The [macOS CI workflow](../../.github/workflows/macos.yml) runs a clean
  terminal-only build with `OMARPN_BUILD_GUI=OFF`, `OMARPN_BUILD_TUI=ON`
  and `OMARPN_BUILD_MCP=OFF`. Apple Clang built both arm64 clients with
  Homebrew libraries on macOS 26. The [verified run at ce9a8d9](https://github.com/echothreellc/omarchy-omarpn/actions/runs/52186467689/attempts/2)
  passed 10,000 numerical cases on each platform. All five stored results
  matched Arch Linux byte for byte. See the [build script](../../.github/ci/terminal-build)
  for dependency discovery, linked library checks and comparison inputs.
- [x] **1B. Qualify the CLI.** The [verified run at 80c26ef](https://github.com/echothreellc/omarchy-omarpn/actions/runs/52190355508/attempts/3)
  passed on macOS 26 and Arch Linux. The [portable CLI test](../../tests/cli_portable.py)
  covers zsh arguments, pipes, JSON, keypad streams, Ctrl+D, multiline input,
  Tab and color controls. It checks concurrent sessions, Unicode transfers,
  session renames and batch isolation. Mac CI also checks case-insensitive
  paths and locks. Both platforms exercise the completion protocol and
  interactive zsh completion.
- [x] **1C. Qualify the TUI.** On an Apple silicon Mac running macOS
  27.3.1 at `31cd81e`, Terminal.app passed hands-on arithmetic, resize,
  [Stack Inspector and clipboard checks](../manual/macos.md#inspect-and-copy-a-value).
  macOS intercepted F11. Ctrl+O, `inspector`, Return opened the inspector
  and Y copied the selected value. All eight automated terminal checks
  and 10,000 numerical cases passed on that Mac.
  Terminal.app also passed a startup program (`21 twice` returned `42`),
  help, paste pending Return, draft cancellation and Ctrl+D exit.
  In a separate Mac pseudo-terminal, the TUI exited with status 0 after
  SIGINT and Ctrl+D. All terminal settings matched after the next line
  of input cleared PENDIN.
  Terminal.app displayed German labels, preserved the draft after resizing
  below 40 × 10 and back, and copied mouse-selected digits for pasting
  with Command+V. iTerm2 and Ghostty remain unverified on macOS for v0.9.2.
- [x] **1D. Package one formula.** The [temporary tap run at 383f7a6](https://github.com/echothreellc/omarchy-omarpn/actions/runs/52207360274/attempts/3/job/161455199290)
  passed source installation, `brew test`, a formula revision upgrade,
  CLI-to-TUI session recovery, removal and audit on Apple silicon.
  The [formula template](../../packaging/homebrew/omarpn.rb.in) includes
  both terminal clients, completions, the manual and static sqlite-vec.
  The first release builds from source. Bottles remain deferred.
- [x] **1E. Qualify a release.** The development build at `31cd81e` passed
  the sqlite-vec probe, vector cache tests and both conversation suites
  on macOS. The [verified main build](https://github.com/echothreellc/omarchy-omarpn/actions/runs/52226130198)
  passed before tagging. The [clean installation](https://github.com/echothreellc/homebrew-tap/actions/runs/52229134989)
  from the public tap passed outside a checkout, including local retrieval
  and exact fraction recovery. See the [release retrospective](../development/releases/v0.9.2.md#apple-silicon).
  Test a cross-version upgrade when a second formula version is available.

### Native MCP for Codex

Target v0.10.0. Install `omarpn-mcp` alongside the CLI and TUI through
the same Apple silicon formula. Codex starts the server on demand.
Installation must leave agent configuration untouched and start no services.

1. Build with `OMARPN_BUILD_MCP=ON`, `OMARPN_MCP_STDIO=ON`,
   `OMARPN_MCP_HTTP=ON` and `OMARPN_MCP_UNIX=ON`. Check Homebrew
   discovery of simdjson 5 or later. Keep the shared tool catalog,
   calculator, admission checks and Linux defaults.
2. Adapt signal handling in [main.cpp](../../src/mcp/main.cpp) and
   nonblocking diagnostics in [console.cpp](../../src/mcp/console.cpp).
   Test EOF, cancellation, SIGINT, SIGTERM and a full stderr pipe. Keep
   diagnostics out of stdout and preserve the launcher's descriptor flags.
3. Run the harness and math tests for all three transports on macOS. From a clean Homebrew
   install, test Codex discovery of all [12 tools](../manual/mcp.md#public-tool-contract), an exact fraction,
   invalid input recovery and clean shutdown. Verify upgrade and removal.

4. Require 0700 runtime directories and 0600 sockets. Use Darwin
   `getpeereid` on both ends and resolve the socket relative to the checked
   directory. Test wrong owners, stale paths and replacement during cleanup.
5. Keep HTTP on IPv4 loopback. Publish complete 0600 credentials with
   exclusive rename on Darwin. Verify authentication, redaction, concurrent
   requests and cleanup with the same regression suite as Linux.

### Phase 2 — Native Windows CLI and TUI

Share the Windows toolchain milestone with the desktop port. The terminal
clients can follow the first desktop ZIP.

- [ ] **2A. Prove a native toolchain.** Start on Windows 11 x64 with
  [MSYS2 UCRT64](https://www.msys2.org/docs/environments/), MinGW-w64, CMake
  and Ninja. Use compatible Qt, MPFR, GMP (including gmpxx) and GNU MPC
  packages from the same environment. Build `omarpn_core` and run the
  numerical reference tests on a native Windows CI runner. Scope libedit
  discovery to the interactive CLI so the engine and desktop build independently.
- [ ] **2B. Start with batch CLI commands.** Establish native argument handling,
  Unicode paths, redirected streams, exact JSON output and exit status.
  Then evaluate a Windows line editor against libedit behavior. Choose per-user
  settings, state and cache paths and test XDG overrides. Implement cancellation,
  file locking and private saves. Test PowerShell quoting, pipelines, history
  merging and startup scripts on a clean account.
- [ ] **2C. Deliver the TUI.** Prototype a wide-character curses backend
  and a [Windows virtual terminal](https://learn.microsoft.com/en-us/windows/console/console-virtual-terminal-sequences)
  backend against the same input and rendering cases. Choose based on
  key coverage, Unicode cell widths, mouse handling, resize, clipboard
  and console restoration. Test Windows Terminal with PowerShell and
  record actual limitations. Keep WSL results separate.
- [ ] **2D. Package and upgrade.** Start with a portable ZIP containing
  both executables, required DLLs, resources and licenses. Test on a
  machine without developer tools. Evaluate a signed installer and
  WinGet publication after the archive and upgrade tests pass. Qualify
  ARM64 separately before advertising support.

### Release evidence for each terminal port

Run the shared [terminal tests](../../tests/terminal_tests.cpp), port the
[CLI](../../tests/cli.sh) and [TUI](../../tests/tui.py) harnesses where
their drivers assume Linux, and check shell completion on each supported
shell. Keep existing Linux assertions. Isolate config, state and cache
directories. Test keyboard and clipboard behavior on physical hosts.
Record startup time for one-shot calculations and interactive use.

Verify provider configuration, credential handling, privacy controls and
restricted result acceptance in both clients. Exercise missing and
incompatible retrieval libraries separately from successful retrieval.
Keep live provider tests opt-in. Document build steps, known limitations
and rollback from a profile backup in the manual before claiming support.

### Preliminary terminal estimates

| Work | Engineering days |
| --- | ---: |
| Shared portability groundwork | 2–4 |
| macOS CLI | 2–4 |
| macOS TUI | 2–5 |
| Homebrew and macOS CI | 1–3 |
| Windows CLI | 5–10 |
| Windows TUI | 5–10 |
| Windows packaging and CI | 2–5 |
| Cross-platform qualification | 3–5 |

These are rough planning ranges for one developer with access to the
target hardware. Re-estimate after the Apple silicon build and Windows
terminal prototypes. Unresolved library compatibility, retrieval packaging
and terminal backend work could extend them. No release is assigned.

## Desktop and mobile estimates

These estimates cover the graphical applications separately from the terminal work above.

| Platform | Difficulty | Working prototype | Polished release |
| --- | --- | --- | --- |
| macOS | Easy | 1–2 days | 3–5 days |
| Windows | Easy to moderate | 1–3 days | 4–7 days |
| iOS | Moderate | 3–5 days | 2–3 weeks |

These are preliminary engineering estimates for one developer with access to the target hardware, toolchains, and signing accounts. The release estimates include the prototype. They assume the existing QML interface remains viable and exclude external review and account approval delays. Revisit them after the first native builds.

A prototype should launch, calculate, and pass core numerical tests. A release should also install on a clean device, restore a session, respect platform settings, and pass automated tests on the target platform.

## What we expect to reuse

| Component | Estimated reuse | Work to verify |
| --- | --- | --- |
| Calculator engine and MPFR arithmetic | Nearly 100% | Build the math libraries and compare full-precision results across targets. |
| Stack, memory, and keypad mappings | 100% | Preserve operand order, shifts, undo, and saved sessions. |
| Translations | 100% | Select the language and number format from system preferences. |
| Numerical tests | Nearly 100% | Separate portable tests from Hyprland and desktop fixtures. |
| Qt Quick interface | 90–95% | Adapt shortcuts, sizing, touch targets, and mobile layouts. |
| Omarchy integration | Platform-specific | Keep the existing Linux implementation and supply native alternatives elsewhere. |

These percentages express design expectations. The current Watch prototype
reuses the calculator engine and implements its display and keypad in SwiftUI.

## Architecture

```mermaid
flowchart TD
    UI["Shared Qt Quick keypad and stack"] <--> View["CalculatorView"]
    View <--> Core["omarpn_core · C++ / Qt Core / MPFR / GMP / MPC"]
    CLI["Native CLI"] --> Terminal["omarpn_terminal"]
    TUI["Native TUI"] --> Terminal
    Terminal --> Core
    Terminal --> Host["Platform services"]
    Tests["Numerical tests"] --> Core
    UI <--> Host
    Host --> Linux["Omarchy and Hyprland"]
    Host --> Mac["macOS"]
    Host --> Win["Windows"]
    Host --> Mobile["iOS and iPadOS"]
    Watch["watchOS SwiftUI keypad and display"] --> Core
```

Keep arithmetic and calculator state in the engine. Keep the keypad and stack in [Main.qml](../../src/Main.qml). Give the UI a small platform interface for appearance, language, clipboard access, window behavior, and application lifecycle. Supply a platform implementation at startup.

The desktop and mobile refactor touches four areas.

1. **Build configuration.** In [CMakeLists.txt](../../CMakeLists.txt), make D-Bus, Linux installation paths, desktop files, and compiler flags conditional. Support toolchain-specific MPFR, GMP and GNU MPC discovery alongside the current pkg-config setup. Build the CLI and desktop tests independently of the mobile application.
2. **Desktop integration.** Isolate [Omarchy theme discovery](../../src/theme.cpp) and [Hyprland floating requests](../../src/floating.cpp). Other platforms should follow system light and dark appearances and use their own window management. Preserve manual tiling on Omarchy.
3. **Language and persistence.** Keep the [translation catalogs](../../src/i18n/) and adapt [language detection](../../src/translator.cpp). Extend the [current exit-time save](../../src/main.cpp) to checkpoint when the app enters the background. Verify recovery after suspension and termination.
4. **Tests.** Split [portable engine tests](../../tests/omarpn_tests.cpp) from Linux integration tests. Run the same reference calculations on each architecture, including cancellation, large integers, angle boundaries, and base conversions. Compare stored values before display rounding.

## Phase 3 — Native desktop applications

### macOS

#### Experimental Mac desktop build

Contributors can build the shared desktop interface on Apple silicon with
[`bin/mac-desktop`](../manual/macos.md#experimental-desktop-app). The
script builds under `build/mac-app` and installs an ad hoc signed
`~/Applications/OmaRPN.app` with its own icon. The app uses Homebrew
dependencies on the build Mac. Run the same command to replace the app
after pulling changes. macOS preferences store the desktop session
separately from CLI and TUI sessions.

[`bin/mac-package`](../manual/macos.md#build-a-self-contained-app) stages a
separate developer bundle with its Qt and numerical runtime dependencies.
It verifies the bundle before publishing it under `build/mac-package`.
On macOS 27.3.1, a relocated copy of the bundle rendered the calculator
and returned `7` for `3 ENTER 4 +` with Homebrew paths blocked.

The [local disk image workflow](../manual/macos.md#build-and-notarize-a-disk-image)
adds a custom Finder volume icon, Developer ID signing and Apple
notarization. Apple accepted the branded developer image and Gatekeeper
accepted its stapled ticket. macOS displayed the custom drive icon when
the image was mounted.

**Experimental build verified on Apple silicon running macOS 27.3.1.**
Hands-on checks passed for Finder and Spotlight launch, Dock pinning,
Command+C and Command+V, and live light and dark appearance changes.
After saving `1/3`, quitting, rebuilding and reopening the app, multiplying
the restored value by `3` returned exactly `1`. The Qt desktop suite passed
keyboard, mouse and layout checks. Both shifted legends were visible in
light and dark previews. All 10,000 numerical comparisons passed.

Keep the GUI out of the Homebrew formula and mandatory CI. Continue
qualifying the CLI, TUI and MCP independently. Track Mac-only GUI issues
without blocking Omarchy releases. Fix shared regressions in the shared code.

#### Official distribution

Revisit support after the [graphical calculator milestone](../../ROADMAP.md#v0130--graphical-calculator),
currently planned for v0.13.0. Use the experience of maintaining the local
build to decide whether to commit to Mac desktop testing on every release.

For a public release, reuse the Homebrew port’s numerical checks and Apple
build configuration. Follow system appearance, use Command for standard
shortcuts, and test clipboard behavior and session restoration. Bundle
dependencies, sign and notarize the app, and distribute a DMG. Test on a
Mac without a development environment.

### Windows

Use the toolchain from milestone 2A to build the existing Qt Quick desktop app.
Use a Windows 11 x64 laptop for hands-on checks of keyboard shortcuts, clipboard,
light and dark appearance, display scaling, locales and session restoration.
Keep the Omarchy theme and window integration on Linux.

The first deliverable is a portable ZIP with `omarpn.exe`, the required DLLs,
QML modules, platform plugins, runtime libraries and licenses. Use
[Qt’s `windeployqt` with `--qmldir`](https://doc.qt.io/qt-6/windows-deployment.html)
and verify which numerical and compiler runtime DLLs the staged app needs.
Unpack and launch it from Explorer on a clean Windows VM or PC without the
toolchain. Evaluate a signed installer after the ZIP passes qualification.

## Phase 4 — iOS and mobile evaluation

One Qt Quick app covers iPhone and iPad. The [iPhone and iPad build guide](../development/ios-simulator.md)
records the simulator checks and signed device workflow. Simulator testing
covered light and dark appearance, rotation, iPhone Duo poses and the iPad
floating layout. A signed build was installed on a physical iPhone, and the
combined iPhone/iPad archive was accepted for internal TestFlight.

Qualify the TestFlight build on a physical iPhone and iPad. Check install and
upgrade, portrait and landscape, iPad window resizing, touch and system
gestures, and stack and unfinished-entry recovery across backgrounding and
relaunch. Keep iPhone Duo qualification scoped to simulator evidence until
hardware is available.

Before committing to an App Store release, review
[Qt licensing obligations](https://www.qt.io/development/open-source-lgpl-obligations)
and the licenses of the exact MPFR, GMP and GNU MPC builds for the chosen
linking and distribution model. Prepare a separate release build and confirm
that crash reports have matching debug symbols.

### watchOS calculator watch concept

Use the [Watch simulator build guide](../development/watch-simulator.md) to try the prototype.

The SwiftUI prototype has an LCD-style display, a compact touch keypad, both
shift layers and one-tap **Undo**. A separate Watch-only archive has been
accepted for internal TestFlight on 64-bit Apple Watches running watchOS 27
or later.

Turn the Digital Crown to browse the RPN stack. Give each level a light haptic tick and show its level number alongside the value. Browsing leaves the stack intact. Tap the displayed value to copy it to level 1 so it can be used in the next calculation.

For a $48 lunch with a 20% tip split three ways, enter `48 ENTER 1.2 × 3 ÷` to get $19.20 per person. Earlier stack values can still be inspected with the crown.

The latest readout and keypad changes were verified on 40 mm and Ultra
simulators. Include them in the next internal build and verify touch accuracy,
the Crown and haptics, and legibility of both shift layers on a physical Watch.
The current stack lives in memory. Decide whether and how to restore it across
relaunch before qualifying the Watch app for release.

### Apple publishing credentials

Use a protected macOS publishing job for signed builds. Apple Distribution
signing and provisioning cover the iPhone, iPad and Watch archives. Developer ID
signing covers the direct-download macOS build. Authenticate Apple service
requests with an [App Store Connect API key](https://developer.apple.com/documentation/appstoreconnectapi/creating-api-keys-for-app-store-connect-api)
for TestFlight uploads and a team API key for
[macOS notarization](https://developer.apple.com/documentation/technotes/tn3147-migrating-to-the-latest-notarization-tool).
Keep private material in the release secret store or a dedicated signing
keychain. Supply key file paths to tools and keep secret values out of command
arguments, logs and uploaded artifacts.

Start with a manually triggered job that uploads Internal Only builds to
TestFlight. Public App Store submission and direct-download publication require
separate release approval. If publishing credentials must stay out of GitHub
Actions entirely, evaluate [Xcode Cloud](https://developer.apple.com/documentation/xcode/setting-up-your-project-to-use-xcode-cloud)
against the CMake-generated Xcode projects before selecting it.

## Desktop and mobile delivery sequence

1. Keep both existing Arch Linux jobs green while isolating platform services.
2. Prove the Windows x64 toolchain in GitHub Actions and qualify the portable desktop ZIP on a clean Windows installation.
3. Qualify the Apple mobile builds on physical devices and decide on public distribution after the lifecycle and licensing checks.
4. Add desktop downloads and checksums to the [release process](../development/DEVELOPMENT.md#packaging-and-releases) once official support is approved. Keep signing credentials restricted to release jobs.
5. Consider Android as a follow-up using the mobile layout and engine work.

The [MCP proposal](MCP.md) is independent of these ports. Review listener isolation, credential storage and peer checks on each new platform.
