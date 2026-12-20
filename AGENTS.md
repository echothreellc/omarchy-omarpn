# RPN Calc contributor guide

RPN Calc is a compact, keyboard-friendly scientific RPN calculator for Omarchy. Read
[README.md](README.md) for keypad mappings and precision limits. See
[DEVELOPMENT.md](DEVELOPMENT.md) for build dependencies, testing, and releases.

Omarchy is the primary platform. When a portability change conflicts with the
Omarchy experience, adapt the port. Preserve theme and language integration,
keyboard and touch controls, Hyprland behavior, and both native Arch packages.

## Where to make changes

- `src/decimal.cpp` handles MPFR calculations and decimal formatting. Keep arithmetic
  out of QML. Preserve at least 512 bits of working precision and 64 significant
  decimal digits in stored results. Display precision (1–20 significant digits in Automatic mode) affects presentation only.
- `src/backend.cpp` owns number entry, stack operations, memory, history, and session
  serialization. Keep earlier saved sessions readable when changing the format.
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

## Calculator behavior to protect

- Level 1 is x and level 2 is y. Test operand order with subtraction, division,
  powers, and roots. Enter duplicates x when entry is idle. SPC never duplicates.
- An invalid operation must preserve the stack, unfinished input, memory, and undo
  history. Test recovery as well as the error message.
- Use independently calculated reference values for numerical tests. Include
  boundary cases such as cancellation, domain errors, and angles near poles.
  Check full precision through copy or a follow-up calculation when display
  rounding could hide a regression.

## Verification

Run commands from the repository root. Keep generated files under `build/`.

| Command | Purpose |
| --- | --- |
| `bin/build` | Build the release executable at `build/rpncalc` |
| `bin/test` | Rebuild and run the Qt suite offscreen |
| `bin/coverage` | Run GCC coverage and enforce 100% line coverage for `backend.cpp`, `decimal.cpp`, and `keypad.cpp` |
| `/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml` | Check QML changes |
| `omarchy agent look app --keys "3 Return 4 +" -- ./build/rpncalc` | Preview a calculation offscreen without loading the saved session |

Add regression cases in `tests/rpncalc_tests.cpp`. Run `bin/test` after code changes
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

Update [ROADMAP.md](ROADMAP.md) with every release before tagging. Move completed
items under the new version, link its GitHub release, and keep unfinished work open.
