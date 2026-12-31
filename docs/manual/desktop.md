# Desktop calculator

[Manual](README.md) · [Command-line calculator →](cli.md)

[Keypad](#keypad) · [Keyboard](#keyboard) · [Stack and memory](#stack-and-memory) · [Variables](#variables) · [Calculation history](#calculation-history) · [Undo and redo](#undo-and-redo) · [Stack Inspector](#stack-inspector) · [Display and settings](#display-and-settings) · [Desktop autosave](#desktop-autosave) · [Correcting an error](#correcting-an-error)

To check the desktop version from a shell, run `omarpn --version` or
`omarpn -v`. Either flag works anywhere before `--` without a graphical display.

On macOS, use **Command** for the **Ctrl** shortcuts in this guide.
See the [experimental desktop build](macos.md#experimental-desktop-app)
for installation on Apple silicon.

On Hyprland, the calculator requests a centered floating window at the last saved size. On first launch it opens at 416 × 620 with seven visible stack levels. **Super+T** toggles tiling. Closing a tiled window preserves the last floating size. A taller window reveals more stack levels. Enlarging both dimensions scales the keypad and display together.

## Keypad

Press **F1** or **?** to open **OmaRPN introduction**, the first item in Settings. Choose **RPN introduction** for five worked calculations. Try `3 Enter 4 + 2 Enter 1 + *` to calculate **(3 + 4) × (2 + 1)**. The stack keeps 7 while you make 3, then multiplication gives **21**.

Open **Stack and entry** to learn how to swap, copy, drop and roll values or correct an entry. Search by key or description, such as `#B`, `ROLL` or `bits`. The **Shortcuts** section lists keyboard controls. Esc or Ctrl+G returns from a section, clears a search, then closes help. Tap Close to return directly to your calculation.

Tap the lavender **←** or cyan **→**, then the key below the matching legend. The shift clears after one operation. Tap the same arrow again or press Escape to cancel.

| Key | ← Lavender | → Cyan |
| --- | --- | --- |
| SIN, COS, TAN | Inverse trig | |
| √x | Square | xth root of y |
| yˣ | 10ˣ | Base-10 logarithm |
| 1/x | eˣ | Natural logarithm |
| ENTER | Switch degrees/radians | Hyperbolic mode |
| ± | π | Euler’s number |
| # | R→B converts x to an unsigned word | B→R converts x to an ordinary decimal |
| x↔y | Undo one keystroke | ROLL by the entered depth |
| ⌫ | Clear stack | |
| A–F | Store x in that register | |
| 7 | OVER copies y to the top | →Q converts x to a fraction |
| 8 | DROP discards the entry or removes x | →Qπ expresses x as a multiple of π |
| 9 | % computes x percent of y and keeps y | EVAL returns x to decimal form |
| ☰ | VAR toggles variable softkeys | |
| 0 | STO opens a name prompt to store X | RCL opens a name prompt to recall a value |
| . or , | TSEC pushes the current Unix time in whole seconds | TMSC pushes the current Unix time in milliseconds |
| SPC | EEX (enter exponent) | |

Both timestamps count from midnight UTC on January 1, 1970. Redo restores the original timestamp. Copy preserves the full integer even when the display rounds it.

Tap the **DEG**, **RAD** or **GRAD** indicator to choose an angle mode in the first three memory slots. Tap the indicator again or press Escape to cancel. **← ENTER** toggles DEG and RAD. From GRAD it selects DEG.

For sinh, press **→ ENTER SIN**. For inverse sinh, press **→ ENTER ← SIN**. Hyperbolic functions ignore angle units.

Press **2nd** to replace the A–F keys with six additional functions.

| Key | Function |
| --- | --- |
| CPY / PST | Copy the current number or paste one or more numbers |
| MOD | y modulo x |
| x! | Factorial |
| LOGₓ | Logarithm of y in base x |
| RND | Random number strictly between 0 and 1 |

## Keyboard

| Keys | Action |
| --- | --- |
| Enter | Finish entry or duplicate |
| Space | Separate numbers on the entry line |
| F1 | Open or close OmaRPN introduction |
| Left, Right, F2 | Lavender shift, cyan shift, 2nd |
| F3 then B, O, D, H | Select BIN, OCT, DEC, HEX |
| F3 then S or R | Store or recall the word size |
| F4 then D, R or G | Select degrees, radians or gradians |
| F5 | Open units |
| F6 | Open the Complex menu |
| R / P with the coordinate selector open | Choose RECT / POLAR |
| F6 then E | Enter real and imaginary parts |
| F6 then I | Push the imaginary unit `(0,1)` |
| F7 | Open the [Matrix menu and writer](matrices.md#matrix-writer) |
| F8 | Open statistics |
| F11 | Open the Stack Inspector for x |
| F12 | Open or close settings |
| # | Start a word in the selected base |
| A–F | Enter hexadecimal digits in a word |
| b, o, d, h | Specify the input base of the current word |
| 0–9, period or comma | Enter a decimal number or continue a word with valid digits |
| E, N | Exponent during ordinary entry, change sign |
| + − * / ^ % | Add, subtract, multiply, divide, y to the power x, percent |
| X, P, R | Swap, π, square root |
| S, C, T | Sine, cosine (outside hexadecimal entry), tangent |
| Backspace, Delete | Backspace erases a digit or drops x when idle. Delete drops the entry or x. |
| Ctrl+S / Ctrl+R | Store / recall a named value inline (⌘S / ⌘R on macOS) |
| Left then F12 | Toggle VAR on the six softkeys |
| Alt+M | Open [Variables](#variables) (Option+M on macOS) |
| Ctrl+F | Find a saved result in [calculation history](#calculation-history) |
| Ctrl+0 (zero), ⌘0 on macOS | Restore the floating window to 416 × 620. On macOS, also center it on its current display. |
| Ctrl+Delete | Clear stack |
| Ctrl+Z, Ctrl+Shift+Z | Undo or redo one keystroke |
| Ctrl+C, Ctrl+V | Copy top, paste one or more numbers |
| ?, Esc or Ctrl+G, Ctrl+Q | Help, [cancel](README.md#cancelling-an-interaction) a mode or unfinished entry or close a dialog, quit |

## Stack and memory

Operators finish the current entry automatically. **Enter** finishes an entry
or duplicates the top value, including zero. With an empty stack and no entry,
**Enter** does nothing. For subtraction and division, order matters.
`12 Enter 4 /` computes **y ÷ x**, giving **3**.

Tap or click a stored value to duplicate it at **X** with full precision.
Hold the row to open the [Stack Inspector](#stack-inspector). **Copy value**
copies the stored literal to the clipboard. **Move to X** brings the selected
value to the top without duplicating it. **Delete** removes just that level.
You can undo a duplicate, move or deletion. Drag vertically to scroll through
older values or horizontally to [undo or redo](#undo-and-redo).

Stack values slide briefly as levels shift. The X row brightens after arithmetic.
To disable these effects, launch with `OMARPN_NO_ANIMATIONS=1 omarpn`.
On Qt 6.12 and later, OmaRPN also honors the system reduced-motion preference.

- **X 1** marks the top of the stack and **Y 2** the value below it. While typing, the editable line appears separately with a **›** marker.
- SPC separates numbers on one editable line. Try `12 Space 4 ÷` for **3**. ENTER pushes the whole line. **← SPC** (EEX) starts the exponent, then ± changes its sign.
- ROLL consumes a depth and moves that level to the top. Try `10 Space 20 Space 30 Space 3 → x↔y` to bring 10 to the top.
- **← A** moves x into A. To keep a copy, finish entry and press Enter to duplicate x first. Tap **A** to recall. B–F work the same way.
- x↔y exchanges x and y. Backspace erases a digit or drops x when no entry is active.
- % keeps the base. Try `80 Enter 15 % +` for 80 plus 15% (92).

### Paste numbers from a spreadsheet

Copy a column or a rectangular range, then press **Ctrl+V** (**⌘V** on
macOS) or tap **2nd** then **PST**. OmaRPN reads across each row from
left to right, then down to the next row. Spaces, tabs and line breaks
separate values. Blank cells are skipped. Use a decimal point and omit
thousands separators.

For example, paste these two rows onto an empty stack.

```text
10  20
30  40
```

You get `10 20 30 40` with **40** at X and **30** at Y. **Ctrl+Z** undoes
the entire paste, including the completion of any entry you were typing.
A bad value or a batch that would exceed 100 stack levels leaves the stack
and your entry unchanged. Pasting never runs commands.

Numbers retain their stored precision, including exact fractions such as
`1/3`. A single bracketed matrix such as `[[10 20][30 40]]` still occupies
one stack level.

## Variables

### Store and recall directly

Enter **6.25**, tap **← 0** (STO), type `radius` and press **Enter**.
This moves 6.25 into `radius`. To retrieve it, tap **→ 0** (RCL),
type `ra`, select `radius` and press **Enter**. You can also use **Ctrl+S**
and **Ctrl+R** (**⌘S** and **⌘R** on macOS).

Use **↑** and **↓** to choose a match and **Tab** to complete the name.
Tap a match to submit it. Press **Enter** again to confirm replacing an
existing variable. **Esc** or **×** cancels the prompt.

### Use the softkeys

Tap **← ☰** or press **Left** then **F12** to toggle VAR. The A–F keys
show variable names. Hover or hold for a preview. Tap to recall, or tap
**←** then a name to replace it after confirmation. With more than six
names, **NXT** cycles through pages of five. The status line shows the page.

Try tapping **radius**, **radius**, **×** for **39.0625**. VAR stays open
as you calculate. Press **Esc** to return to registers. In VAR, **A–F**
activate the matching positions. **C** selects the third position, so use
the **COS** button for cosine. Exponent and hexadecimal entry keep priority
while typing numbers.

### Browse and manage names

Press **Alt+M** (**Option+M** on macOS) or choose **☰ → Variables**.
Names appear in alphabetical order. Search ignores case, but storage preserves
it. Press **Tab** to focus the list. Use the arrow keys, Home, End or Page Up
and Page Down to navigate. Clicking a row selects it.

- **Inspect** or **Space** in the list shows the stored object. Copy returns
  to the selection. **Back** cancels inspection.
- **Store** moves X into a name. Type a new [variable name](objects.md#named-variables)
  or keep the selected one and confirm **Replace**. The calculator removes
  X from the stack only after the store succeeds.
- **Recall** or **Enter** pushes a copy and closes Variables. Recalling a
  program retrieves its contents without running it.

Try entering **7** and choosing **Store**. Type `radius` and press Enter.
The 7 leaves the stack. Choose **Recall** to put it back. To keep a copy
while storing, press Enter once to finish typing and again to duplicate X
before you open Variables.

To remove one name, focus the list and press **Delete** or **Backspace**.
In a text field these keys edit the text. To remove every named object,
choose **Clear** and confirm. This includes programs and names outside
the current search. **Cancel** keeps the search and all variables intact.
Clearing variables leaves A–F, the stack and calculation history untouched.

Close Variables and use **Ctrl+Z** (**⌘Z** on macOS) to undo a store,
recall or deletion. One undo restores all variables after Clear. Desktop
variables persist across launches and are separate from CLI and TUI sessions.

## Calculation history

Press **Ctrl+F** (**⌘F** on macOS) or tap the clock at the right of the
status bar. The clock is dimmed and inactive until a calculation is saved.
The keyboard shortcut works even when history is empty.

History opens with the newest result selected at the bottom. Scroll up to see
older results. Filtering selects the newest match. Type to search the calculation
or its value. Try `sqrt` or `√`, `*` or `×`, part of a number, or an exact
result number such as `#12`. Search ignores case and includes digits beyond
the current display precision.

Press **Tab** from search to focus the results. Use **↑** and **↓** to move
one row, **Page Up** and **Page Down** to scroll by a page, or **Home** and
**End** to jump to the oldest and newest matches. Tab again to reach
**Inspect**, **Copy** and **Recall**. **Shift+Tab** moves backward.

Try `3 Enter 4 + 5 ×`. History saves both `3 4 +` → **7** and `7 5 *` → **35**.
Clear the stack, open history, search for `3 4 +` and press **Enter** to put
**7** back at X. **Ctrl+Z** undoes just the recall.

| Action | Keyboard | Touch or mouse |
| --- | --- | --- |
| Select a result | Up and Down | Scroll and tap a row |
| Recall a saved result | Enter | Choose **Recall** |
| Inspect the selected result | Space in the list or with an empty search | Hold a row or choose **Inspect** |
| Copy the stored value | Ctrl+C with no search text selected | **Copy** |
| Leave inspection without copying | Esc | **Back** |
| Close history | Esc | **Close** |

Copying from inspection returns you to the same search and selected row.

Recall uses the original value, including exact fractions, units, word type,
complex components and array cells. Recalling a random result gives the same
draw. If an entry is in progress, recall finishes it first. Undo restores the
entry. A full stack or invalid entry leaves the calculation unchanged.

The desktop saves the last 100 calculation results across launches, separately
from terminal sessions. Each successful operation saves its result at X,
including constants, conversions and statistical calculations. Typing, paste,
stack changes, register access, mode changes, failed operations and recalls
do not add rows. Undo, redo and clearing the stack leave history intact.

With the list focused, **Delete** or **Backspace** immediately removes the
highlighted result. Other results keep their numbers. Stack undo cannot
restore deleted results.

To remove all saved calculations, choose **Clear** in history and confirm.
This also removes rows outside the current search. The stack and undo history
stay intact. Clearing history cannot be undone.

## Undo and redo

Swipe or click and drag horizontally across the stack, then release. Move at least 32 pixels **right to undo** or **left to redo**. A swipe treats a number and its Enter as one step. After typing `56`, swipe right to remove the whole entry. To remove just the 6, tap **← x↔y**, press **Left** then **E**, or use **Ctrl+Z**.

The desktop app remembers up to 100 undo and redo steps across launches.
Swipes still follow number boundaries after reopening.

## Stack Inspector

Press **F11** or choose **☰ → Stack Inspector** to inspect **x**.
Press and hold any stored row to inspect that level. While typing a number,
a short tap also opens the inspector, and only inspection and copying are
available. **F11** shows the stored value beneath the entry. **Esc** or
**Close** returns to the calculator without changing the stack or entry.

| Value | Inspector contents |
|---|---|
| Real | Full stored precision |
| Fraction | Fraction and decimal equivalent |
| Quantity | Numeric value and unit |
| Complex | Real and imaginary parts, magnitude, and angle |
| Binary integer | BIN, OCT, DEC, and HEX, including stored bits hidden by the current word size |
| Vector or matrix | Numbered grid with the selected cell at stored precision |
| List | Element count and one line per top-level element |
| String, program, or algebraic expression | Complete text or source |

Tap an array cell or use the arrow keys to select it. Swipe to scroll the
grid. The detail pane shows the stored value, including the decimal
equivalent of an exact fraction. Vector coordinates have one index.
**Copy cell** copies the stored cell. **Copy as table** copies stored
values separated by tabs, with one line per row and no headings.
**Copy matrix**, **Copy vector** and **Ctrl+C** preserve the entire array
in bracket notation.

Scroll for long values. **Copy** copies an individual field. **Copy value**
or **Ctrl+C** copies the complete value with decimal points, including
exact fractions, units, and list delimiters. For example, inspecting
`1/4_m` shows `1/4`, `0.25`, and `m`. **Ctrl+C** copies `1/4_m`.

## Display and settings

OmaRPN follows the language selected in Omarchy and supports English, Danish, French, German, and Spanish.

Open **☰** or press **F12**. The four display settings sit between **Stack Inspector** and **App information**. Tap a setting to toggle it or cycle through its values. Use − and + to adjust precision.

- Automatic formatting shows up to 10 significant digits by default. Choose 1–20 under **Significant digits**. This applies to the stack display. Typed entries remain unrounded.
- Fixed, scientific and engineering notation share a separate **Decimal places** setting from 0 to 15. Fixed notation switches to scientific for values too large or small to show.
- **Decimal separator** defaults to **Automatic**, following the Omarchy locale or the system locale if no Omarchy language is set. Choose **Comma** or **Point** to override it. Both keys work for entry. Digit grouping uses the opposite separator. Copied numbers retain their stored precision and use a decimal point.
- Keys highlight when pressed. A–F show only their letters. Tap a letter to recall its stored value.
- Tips, shortcuts, and version information are also available.

## Desktop autosave

After about two seconds without changes, OmaRPN saves the stack,
unfinished input, memory, statistics, modes, settings, calculation results
and undo/redo history.
Closing normally saves pending changes immediately. After a crash, the app
restores the last completed save. Changes since that save can be lost.

OmaRPN remembers the width and height of the normal window. Maximizing or
entering full screen leaves that size intact. On startup, the saved size
is limited to the available screen space, down to a minimum of 292 × 440.
The default is 416 × 620. On macOS, the main window also reopens at its last
saved position if the frame still fits on a connected display. macOS chooses
the placement if the saved position no longer fits. On Hyprland, the
calculator requests a centered floating window.

The first window owns the saved session. Additional windows open a copy of
the last save and show **OmaRPN (temporary)** in the title. Their changes
stay temporary even if the first window closes. CLI sessions are separate.

## Correcting an error

The status line identifies missing operands. For example, **+** on an empty stack shows **Need X and Y values**. With one value it shows **Need Y value**. Your stack, unfinished entry, registers, and undo history stay intact. For example, `8 Enter 0 /` shows **Division by zero**. Press `Backspace 2 /` to replace the zero and get **4**.

---

[Manual](README.md) · [Command-line calculator →](cli.md)
