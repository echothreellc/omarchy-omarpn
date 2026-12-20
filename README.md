# RPN Calc

[![Build and test](https://github.com/richharms/omarchy-rpncalc/actions/workflows/test.yml/badge.svg?branch=main)](https://github.com/richharms/omarchy-rpncalc/actions/workflows/test.yml)
[![Core line coverage requirement](https://img.shields.io/badge/core_line_coverage-100%25_required-2e7d32)](#development)
[![License MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

A compact scientific calculator for [Omarchy](https://omarchy.org/) with reverse Polish notation (RPN), an HP-inspired keypad, and a scrollable 100-level stack.

**[Download latest release](https://github.com/richharms/omarchy-rpncalc/releases/latest)** · [Install](#install-on-omarchy) · [First calculation](#first-calculation) · [Keypad](#keypad) · [Keyboard](#keyboard) · [Roadmap](ROADMAP.md) · [Report an issue](https://github.com/richharms/omarchy-rpncalc/issues/new/choose)

<p align="center">
  <img src="preview.png" width="320" alt="RPN Calc in Catppuccin with 35 highlighted below π, √2 and ⅓">
  <img src="preview-light.png" width="320" alt="The same stack and shifted key legends in Catppuccin Latte">
</p>

- **Keyboard and touch** — use shortcuts, tap the colored shift keys, or swipe to undo a whole number.
- **Scientific functions** — work with powers, roots, logarithms, trigonometry, and six memory registers.
- **[GNU MPFR](https://www.mpfr.org/) math engine** — calculate with at least 512 bits of working precision and keep up to 64 significant decimal digits per result.
- **Desktop integration** — follow the active Omarchy theme and resume your stack after closing the app.

## Install on Omarchy

Choose the **v0.3.0** package matching the output of `uname -m`.

| Architecture | Download |
| --- | --- |
| `x86_64` (Intel or AMD) | [Arch Linux package](https://github.com/richharms/omarchy-rpncalc/releases/download/v0.3.0/rpncalc-0.3.0-1-x86_64.pkg.tar.zst) |
| `aarch64` (ARM64) | [Arch Linux ARM package](https://github.com/richharms/omarchy-rpncalc/releases/download/v0.3.0/rpncalc-0.3.0-1-aarch64.pkg.tar.zst) |

Save the package to `~/Downloads`, then install it directly with pacman. Leave the file compressed.

```sh
sudo pacman -U "$HOME/Downloads/rpncalc-0.3.0-1-$(uname -m).pkg.tar.zst"
```

Press **Super+Space** and search for **RPN Calc**. Installation leaves Omacalc and your key bindings unchanged.

On Hyprland, the calculator requests a centered 416 × 572 floating window with five visible stack levels at startup. **Super+T** toggles tiling. A taller window reveals more stack levels. Enlarging both dimensions scales the keypad and display together.

To uninstall the Arch package, run `sudo pacman -R rpncalc`.

<details>
<summary>Build from source and install for your user account</summary>

Choose one installation method. A copy in `~/.local/bin` can take precedence over the Arch package.

```sh
sudo pacman -S --needed git base-devel cmake mpfr qt6-base qt6-declarative qt6-svg
git clone https://github.com/richharms/omarchy-rpncalc.git
cd omarchy-rpncalc
bin/build
```

Run `./build/rpncalc` to try it. To install it for your account, run the following from the project directory.

```sh
cmake --install build --prefix "$HOME/.local"
```

</details>

<details>
<summary>Match the launcher icon to your Omarchy theme</summary>

After installation, run `rpncalc-theme-icon` once as your regular user. It adds RPN Calc to your Papercraft and Arcade icon overlays. Omarchy redraws the tile, stack and return arrow from the theme background, foreground and accent even when the calculator is closed. The helper preserves custom icons and moves the old yellow icon to `~/.local/state/rpncalc/original.svg` if present.

The running calculator follows the palette automatically. The standalone launcher icon uses a slate background and cyan arrow.

</details>

## First calculation

In RPN, enter the numbers first, then press the operator. To calculate **(3 + 4) × 5**, type `3 Enter 4 + 5 *`.

| Keys | What happens |
| --- | --- |
| `3 Enter` | Push 3 onto the stack. |
| `4 +` | Add 4 to 3. The result is 7. |
| `5 *` | Multiply 7 by 5. The result is **35**. |

Operators finish the current entry automatically. An empty stack shows blank values at depth 0. **Enter** finishes an entry or duplicates the top value, including zero. With no entry or value, **Enter** does nothing. The bottom row is level 1 (**x**), and the row above it is level 2 (**y**). For subtraction and division, order matters. `12 Enter 4 /` computes **y ÷ x**, giving **3**.

## Keypad

Tap the lavender **←** or cyan **→**, then the key below the matching legend. The shift clears after one operation. Tap the same arrow again or press Escape to cancel.

| Key | ← Lavender | → Cyan |
| --- | --- | --- |
| SIN, COS, TAN | Inverse trig | |
| √x | Square | xth root of y |
| yˣ | 10ˣ | Base-10 logarithm |
| 1/x | eˣ | Natural logarithm |
| ENTER | Switch degrees/radians | Hyperbolic mode |
| ± | π | Euler’s number |
| EEX | BASE | Undo |
| x↔y | ROLL by the entered depth | |
| A–F | Store x in that register | |
| ⌫ | Clear stack | |

Tap the **DEG** or **RAD** indicator to choose degrees or radians in the first two memory slots. Tap the indicator again or press Escape to cancel. **← ENTER** still switches units directly.

For sinh, press **→ ENTER SIN**. For inverse sinh, press **→ ENTER ← SIN**. Hyperbolic functions ignore angle units.

Press **2nd** to replace the A–F keys with six additional functions.

| Key | Function |
| --- | --- |
| CPY / PST | Copy the current number or paste a single number |
| MOD | y modulo x |
| x! | Factorial |
| LOGₓ | Logarithm of y in base x |
| RND | Random number from 0 inclusive to 1 exclusive |

### Number bases

Press **← EEX** (BASE) or tap the base indicator at the top. The A, B, and C keys become **OCT**, **DEC**, and **HEX**. The current base is highlighted and D–F stay blank and inactive. Choose a base to restore the memory keys, or tap the indicator again or press Escape to cancel. On a keyboard, press **F3** followed by **O**, **D**, or **H**. New sessions start in decimal. The saved session remembers your choice.

- **OCT** accepts 0–7. The 8 and 9 keys dim.
- **HEX** accepts 0–9 and A–F. The letters on keys 1–6 stay visible but dim in DEC and OCT. Tap the lavender **←** before each digit from **1** through **6** to enter A through F, or type the letters directly. In HEX, C and E enter digits. Use the on-screen COS key for cosine. The A–F toolbar still controls memory.
- **DEC** accepts decimal points and exponents. In OCT and HEX, fractions and values outside the 64-decimal-digit integer range show a **DEC** prefix. Calculations keep their normal precision, with signed values and no fixed word size.

Try typing **255** in DEC, then switch to HEX to see **FF** or OCT to see **377**. Switching commits a complete entry in its original base. An incomplete exponent keeps the entry and base unchanged. Undo restores the previous base and entry.

Copy and paste use the selected base for integers. A **DEC** prefix on copied fractional or large values preserves the full stored decimal value on paste. Pasted integers in OCT or HEX must fit in 64 decimal digits.

### Stack and memory

- **X 1** marks the top of the stack and **Y 2** the value below it. While typing, the editable line appears separately with a **›** marker.
- SPC separates numbers on one editable line. Try `12 Space 4 ÷` for **3**. ENTER pushes the whole line. EEX starts the exponent, then ± changes its sign.
- ROLL consumes a depth and moves that level to the top. Try `10 Space 20 Space 30 Space 3 ← x↔y` to bring 10 to the top.
- **← A** stores x in A without removing it. Tap **A** to recall. B–F work the same way.
- x↔y exchanges x and y. Backspace erases a digit or drops x when no entry is active.
- % keeps the base. Try `80 Enter 15 % +` for 80 plus 15% (92).

### Undo and redo

Swipe or click and drag horizontally across the stack, then release. Move at least 32 pixels **right to undo** or **left to redo**. A swipe treats a number and its Enter as one step. After typing `56`, swipe right to remove the whole entry or press **Ctrl+Z** to remove just the 6.

History holds up to 100 changes and resets when you reopen the app. The stack, unfinished input, angle mode, memory, and settings are saved locally on normal exit.

## Keyboard

| Keys | Action |
| --- | --- |
| Enter | Finish entry or duplicate |
| Space | Separate numbers on the entry line |
| F1 | Open or close settings |
| Left, Right, F2 | Lavender shift, cyan shift, 2nd |
| F3 then O, D, H | Select OCT, DEC, HEX |
| F4 then D or R | Select degrees or radians |
| A–F | Enter hexadecimal digits in HEX |
| 0–9, period or comma | Enter a number in the selected base |
| E, N | Exponent in DEC, change sign |
| + − * / ^ % | Add, subtract, multiply, divide, y to the power x, percent |
| X, P, R | Swap, π, square root |
| S, C, T | Sine, cosine (outside HEX), tangent |
| Backspace, Delete | Backspace erases a digit or drops x when idle. Delete drops the entry or x. |
| Ctrl+Delete | Clear stack |
| Ctrl+Z, Ctrl+Shift+Z | Undo or redo one keystroke |
| Ctrl+C, Ctrl+V | Copy top, paste a single number |
| ?, Esc, Q | Help, cancel a mode or dismiss help, quit |

## Display and settings

RPN Calc follows the language selected in Omarchy and supports English, Danish, French, German, and Spanish.

Open **☰** or press **F1**. Tap a setting to toggle it or cycle through its values. Use − and + to adjust precision.

- Automatic formatting shows up to 10 significant digits by default. Choose 1–20 under **Significant digits**. This applies to the stack display. Typed entries remain unrounded.
- Fixed, scientific and engineering notation share a separate **Decimal places** setting from 0 to 15. Fixed notation switches to scientific for values too large or small to show.
- **Decimal separator** defaults to **Automatic**, following the Omarchy locale or the system locale if no Omarchy language is set. Choose **Comma** or **Point** to override it. Both keys work for entry. Digit grouping uses the opposite separator. Copied numbers retain their stored precision and use a decimal point.
- Keys highlight when pressed. A–F show only their letters. Tap a letter to recall its stored value.
- The bottom row provides OVER (copy y), DROP, %, undo and redo. Tips, shortcuts, and version information are also available.

## Precision

RPN Calc uses [GNU MPFR](https://www.mpfr.org/) for arithmetic and scientific functions, including roots, logarithms, and trigonometry. The [math engine](src/decimal.cpp) uses round-to-nearest mode.

| Stage | Precision |
| --- | --- |
| Calculation | At least 512 bits of working precision (about 154 decimal digits) |
| Storage | Up to 64 significant decimal digits for stack values, memory, copied results, and saved sessions |
| Display | 1–20 significant digits in Automatic mode, with 10 by default |

Try `1 Enter 3 /`. The default display shows `0.3333333333`, but the next operation uses all 64 stored digits. Changing the display precision never changes the value on the stack.

Each operation rounds its result for storage, so subtracting nearly equal values can still lose precision. The supported decimal exponent range is −10,000 to +10,000. A result above this range reports overflow. A nonzero result too small to store reports underflow.

### Correcting an error

The status line identifies missing operands. For example, **+** on an empty stack shows **Need X and Y values**. With one value it shows **Need Y value**. Your stack, unfinished entry, registers, and undo history stay intact. For example, `8 Enter 0 /` shows **Division by zero**. Press `Backspace 2 /` to replace the zero and get **4**.

## Development

The build requires CMake, a C++17 compiler, make, pkg-config, MPFR 4.2 or newer, and the Qt 6 packages listed in [Install on Omarchy](#install-on-omarchy).

| Command | Purpose |
| --- | --- |
| `bin/build` | Build the release executable at `build/rpncalc` |
| `bin/test` | Rebuild and run the Qt tests offscreen |
| `bin/coverage` | Check line coverage with GCC and gcov |
| `bin/dist` | Create a source archive and print its SHA-256 checksum |

CI runs QML linting, validates the desktop entry, and requires **100% line coverage** for `src/backend.cpp`, `src/decimal.cpp`, and `src/keypad.cpp`. See `build/coverage/coverage.txt` for the full report. The Hyprland event tests need permission to bind temporary Unix sockets.

See the [roadmap](ROADMAP.md) for planned work. When [reporting a calculation issue](https://github.com/richharms/omarchy-rpncalc/issues/new?template=01-calculation.yml), include the starting stack, exact key sequence, angle mode, display settings, expected result, and actual result.

### Building another frontend

The [design proposals](proposals/README.md) cover [local MCP access](proposals/MCP.md) for assistants and [ports to macOS, Windows, and iOS](proposals/CROSS_PLATFORM.md).

The desktop app and the command-line example share `rpncalc_core`. It uses Qt 6 Core and MPFR. Qt Quick, the system clipboard, Omarchy settings, and window management stay in the desktop client.

To build and test just the engine and command-line client, run these commands from the repository root.

```sh
cmake -S . -B build/headless -DRPNCALC_BUILD_GUI=OFF
cmake --build build/headless
ctest --test-dir build/headless --output-on-failure
./build/headless/rpncalc-cli 3 enter 4 + left sqrt
```

This computes (3 + 4)². The JSON output includes `"rows":["49"]`. With no arguments, the client reads one key per line from standard input and emits a JSON snapshot after each key. The process keeps the same stack until it exits. For example, `printf 'paste 1.25\nenter\n+\n' | ./build/headless/rpncalc-cli` finishes with 2.5.

For a C++ client, link `rpncalc_core` and include [backend.h](src/backend.h). Create one `Backend` per independent calculator.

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
| `rows`, `depth`, `editing` | Formatted strings in stack order, with x last. An unfinished entry follows x and does not count toward depth. |
| `hexLegends` | Permanent hexadecimal legends indexed by digit key, active only in HEX. |
| `commands`, `left`, `right` | Current actions and alternate legends indexed by key ID. An absent command uses the key ID itself. |
| `shift`, `second`, `hyperbolic`, `degrees` | Active modes. Shift is empty, `left`, or `right`. |
| `base`, `baseMenu`, `angleMenu`, `disabled` | Active base, which selector is open, and unavailable physical keys. |
| `options`, `decimalComma` | Display settings and the effective decimal separator flag. |
| `error`, `canUndo`, `canRedo` | Status message and history availability. |

Send `angles` to toggle the angle selector and `deg` or `rad` to set the unit. Send `base` to toggle the selector and `oct`, `dec`, or `hex` to select a base. In HEX, `hexA` through `hexF` enter digits directly. For example, `./build/rpncalc-cli hex hexF hexF dec` returns 255.

The [keypad](src/keypad.cpp) handles A–F, `second`, `left`, `right`, `cancel`, and settings keys. Use `undo` and `redo` for individual changes or `undoEntry` and `redoEntry` for whole entries. The [desktop adapter](src/calculatorview.cpp) supplies clipboard text as the second argument to `press("paste", text)` and writes the `copyText` returned by `press("copy")`. Use that value for full precision. The display rows may be rounded.

### Packaging and releases

Before tagging each release, update the [roadmap](ROADMAP.md). Group completed work under the new version and link to its GitHub release.

On Arch Linux, install the build dependencies above and the additional packaging dependencies, then run the package build as a regular user. Replace `v0.3.0` with the version in `CMakeLists.txt`.

```sh
sudo pacman -S --needed desktop-file-utils hicolor-icon-theme qt6-wayland ttf-liberation xdg-desktop-portal
bin/package v0.3.0
(cd build/release && sha256sum --check SHA256SUMS)
```

`bin/package` fills in the version and source checksum in [the Arch recipe](packaging/PKGBUILD.in), builds and tests the archived sources with `makepkg`, and writes the package, source archive, and checksums to `build/release/`. For the source archive alone, run `bin/dist`.

**Publishing is triggered by pushing a version tag.** After the main branch passes CI, tag the intended commit with the exact CMake version prefixed by `v`. For example, to publish version 0.3.0 from the current commit, run `git tag v0.3.0` followed by `git push origin v0.3.0`.

GitHub Actions builds and tests the packages on native x86-64 and ARM64 runners. Each job installs its package in an Arch container and launches the calculator offscreen. On pushes, a separate job verifies both packages and checks that the source archives match. Only a validated version tag publishes both packages, one source archive, and a combined `SHA256SUMS` file.

## Credits

HP’s RPN calculators inspired the stack display and paired shift keys.
Tom Kerrigan’s iOS calculator inspired the compact touchscreen keypad.
[Omacalc](https://github.com/omacom/omacalc) inspired the Omarchy theme integration
and the way the interface scales with the window.
