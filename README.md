![RPN Calc showing a calculation](preview.png)

# RPN Calc

A Qt Quick scientific calculator for Omarchy.

Try `3 Enter 4 + 5 *` to get **35**. Enter finishes a number. Press it again to duplicate the top value. Operators finish the current entry automatically. The bottom row (1) is x, the next (2) is y. Scroll to inspect up to 100 levels.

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
| EEX | | Undo |
| x↔y | ROLL by the entered depth | |
| A–F | Store x in that register | |
| ⌫ | Clear stack | |

For sinh, press **→ ENTER SIN**. For inverse sinh, press **→ ENTER ← SIN**. Hyperbolic functions ignore angle units.

- SPC separates numbers on one editable line. Try `12 Space 4 ÷` for **3**. ENTER pushes the whole line. EEX starts the exponent, then ± changes its sign.
- ROLL consumes a depth and moves that level to the top. Try `10 Space 20 Space 30 Space 3 ← x↔y` to bring 10 to the top.
- **← A** stores x in A without removing it. Tap **A** to recall. B–F work the same way.
- x↔y exchanges x and y. Backspace erases a digit or drops x when no entry is active.
- **2nd** replaces A–F with CPY (copy), PST (paste), MOD (y modulo x), x! (factorial), LOGₓ (logarithm of y in base x) and RND (a random number from 0 inclusive to 1 exclusive).
- % keeps the base. Try `80 Enter 15 % +` for 80 plus 15% (92).
- Swipe or click and drag across the stack, then release. Move at least 32 pixels right to undo or left to redo. A swipe treats a whole number and its Enter as one step. Ctrl+Z and Ctrl+Shift+Z step through individual keystrokes. History holds up to 100 changes and resets when you reopen the app.
- The stack, unfinished input, angle mode and memory are saved locally on normal exit. History lasts for the session.

## Menu

Open the gear or press **F1**. Tap a setting to toggle it or cycle its values. Use − and + for precision.

- Standard notation shows up to 10 significant digits by default. Choose 1–20 under **Significant digits**. This applies to the stack and memory display. Typed entries remain unrounded.
- Fixed, scientific and engineering notation share a separate **Decimal places** setting from 0 to 15. Fixed notation switches to scientific for values too large or small to show.
- Enable digit grouping or swap the decimal point and comma. Clipboard numbers always use a decimal point and preserve the stored precision.
- Choose the live Omarchy palette or 48G and 48SX colors. Sounds and memory values start off. Tap highlights start on.
- The bottom row provides OVER (copy y), DROP, %, undo and redo. Tips, shortcuts, support and version information are also available.

Settings persist on normal exit independently of stack history.

## Precision

MPFR evaluates operations with at least 512 bits of working precision. Stack values, memory, clipboard and saved results retain up to 64 significant decimal digits. Display rounding never changes stored values. Each operation rounds its result, so cancellation beyond the retained precision can still lose information. The supported decimal exponent range is −10000 to +10000. Invalid operations leave the input and stack intact.

## Run on Omarchy

The window requests a centered 320 × 530 floating window on Hyprland using a one-time, process-specific `hyprctl` batch. Super+T toggles tiling afterwards. Enlarging the window scales the keypad, legends, and display together. Making a narrow window taller reveals more stack levels.

Requires CMake, a C++17 compiler, make, pkg-config, MPFR 4.2 or newer, qt6-base, qt6-declarative, qt6-multimedia and qt6-svg.

```sh
bin/build
./build/rpncalc
```

Run `bin/test` for offscreen tests. `bin/coverage` runs the suite under GCC and gcov, writes `build/coverage/coverage.txt` and requires 100% line coverage for the calculator backend and math engine. The Hyprland event tests need permission to bind local Unix sockets.

## Install on Omarchy

With a local Arch package, run the following from the project directory on x86-64.

```sh
sudo pacman -U ./build/packages/rpncalc-0.1.0-1-x86_64.pkg.tar.zst
```

Search for **RPN Calc** in the launcher with Super+Space. The package installs the executable, desktop entry, icon and license under `/usr`. It leaves Omacalc and your key bindings alone. To uninstall, use `sudo pacman -R rpncalc`.

For a user-only installation from source, run `bin/build` followed by `cmake --install build --prefix "$HOME/.local"`. Choose one installation method so a user-local binary cannot shadow a package update.

### Themed launcher icon

After installation, run `rpncalc-theme-icon` once as your regular user. It adds RPN Calc to your Papercraft and Arcade icon overlays. Omarchy redraws the tile, stack and return arrow from the theme background, foreground and accent even when the calculator is closed. The helper preserves custom icons and moves the old yellow icon to `~/.local/state/rpncalc/original.svg` if present.

The running calculator follows the palette automatically. The standalone launcher icon uses a slate background and cyan arrow.

### Packaging

The Arch recipe is distributed separately from this repository. To rebuild a local source package, extract `rpncalc-0.1.0-1.src.tar.gz`, enter the extracted `rpncalc` directory, review `PKGBUILD`, and run `makepkg -s` as an ordinary user. The build runs the tests and validates the launcher.

For a changed checkout, `bin/dist` writes the source archive under `build/packages/` and prints its SHA-256 checksum. Copy it into the recipe directory, update the version or package release and checksum, and rebuild with `makepkg`.

## Keyboard

| Keys | Action |
| --- | --- |
| Enter | Finish entry or duplicate |
| Space | Separate numbers on the entry line |
| F1 | Open or close the menu |
| Left, Right, F2 | Lavender shift, cyan shift, 2nd |
| 0–9, period or comma | Enter a number |
| E, N | Exponent, change sign |
| + − * / ^ % | Add, subtract, multiply, divide, y to the power x, percent |
| X, P, R | Swap, π, square root |
| S, C, T | Sine, cosine, tangent |
| Backspace, Delete | Erase one character or drop, drop |
| Ctrl+Delete | Clear stack |
| Ctrl+Z, Ctrl+Shift+Z | Undo, redo |
| Ctrl+C, Ctrl+V | Copy top, paste a single number |
| ?, Esc, Q | Help, cancel a mode or dismiss help, quit |

## Credits

The HP 48 series inspired the stack display and paired shift keys. Tom Kerrigan’s
[RPN Calculator 48 for iOS](https://www.roamingtrek.com/rpncalc48/) showed how
that layout could work on a compact touchscreen and inspired RPN Calc’s keypad.
[Omacalc](https://github.com/omacom/omacalc) inspired the Omarchy theme integration
and the way the interface scales with the window.
