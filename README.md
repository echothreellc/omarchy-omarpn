![RPN Calc showing a calculation](preview.png)

# RPN Calc

A Qt Quick scientific calculator for Omarchy, inspired by [RPN Calculator 48](https://apps.apple.com/us/app/rpn-calculator-48/id336580727) and [Omacalc](https://github.com/omacom/omacalc).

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
| x↔y | Roll the deepest entry to the top | |
| ⌫ | Clear stack | |

For sinh, press **→ ENTER SIN**. For inverse sinh, press **→ ENTER ← SIN**. Hyperbolic functions ignore angle units.

- SPC finishes a number without duplicating it. EEX starts the exponent, then ± changes its sign.
- x↔y exchanges x and y. Backspace erases a digit or drops x when no entry is active.
- **2nd** shows extra operations including OVER (copy y), DROP, factorial, percent, clipboard and history. Choose **2nd STO** followed by A–F to store x. Tap A–F alone to recall.
- % keeps the base. Try `80 Enter 15 % +` for 80 plus 15% (92).
- Swipe the display left to undo or right to redo. History holds 100 changes, including individual digits.
- The stack, unfinished input, angle mode and memory are saved locally on normal exit. History lasts for the session.

## Precision

MPFR evaluates operations with at least 512 bits of working precision. Stack values, memory, clipboard and saved results retain up to 64 significant decimal digits. The display rounds to 20. Each operation rounds its result, so cancellation beyond the retained precision can still lose information. The supported decimal exponent range is −10000 to +10000. Invalid operations leave the input and stack intact.

## Run on Omarchy

The window requests a centered 320 × 530 floating window on Hyprland using a one-time, process-specific `hyprctl` batch. Super+T toggles tiling afterwards. Enlarging the window scales the keypad, legends, and display together. Making a narrow window taller reveals more stack levels.

Requires CMake, a C++17 compiler, make, pkg-config, MPFR 4.2 or newer, qt6-base, qt6-declarative and qt6-svg.

```sh
bin/build
./build/rpncalc
```

Run `bin/test` for offscreen tests. `bin/coverage` runs the suite under GCC and gcov, writes `build/coverage/coverage.txt` and requires 100% line coverage for the calculator backend and math engine. The Hyprland event tests need permission to bind local Unix sockets.

To install for your account run `cmake --install build --prefix "$HOME/.local"`, then search for RPN Calc in the launcher.

## Keyboard

| Keys | Action |
| --- | --- |
| Enter | Finish entry or duplicate |
| Space | Finish entry |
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
