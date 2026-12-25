# OmaRPN

[![Build and test](https://github.com/echothreellc/omarchy-omarpn/actions/workflows/test.yml/badge.svg?branch=main)](https://github.com/echothreellc/omarchy-omarpn/actions/workflows/test.yml)
[![Core line coverage requirement](https://img.shields.io/badge/core_line_coverage-100%25_required-2e7d32)](DEVELOPMENT.md#building-and-testing)
[![License MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

OmaRPN is a compact scientific calculator for [Omarchy](https://omarchy.org/) with reverse Polish notation (RPN), a dual-shift keypad, and a scrollable 100-level stack.

**[Download latest release](https://github.com/echothreellc/omarchy-omarpn/releases/latest)** · [Desktop](#desktop-calculator) · [CLI](#command-line-calculator) · [TUI](#full-screen-terminal-preview) · [Install](#install-on-omarchy) · [First calculation](#first-calculation) · **[User manual](docs/manual/README.md)** · [Report an issue](https://github.com/echothreellc/omarchy-omarpn/issues/new/choose)

## Desktop calculator

Open **OmaRPN** from the launcher or run `omarpn`. Use the [keypad](docs/manual/desktop.md#keypad) or [keyboard shortcuts](docs/manual/desktop.md#keyboard) to work with fractions, units, complex numbers and matrices on the same stack. Press **F1** or **?** for help and **F12** for settings.

<p align="center">
  <img src="docs/screenshots/preview-dark.png" width="360" alt="Catppuccin dark theme showing ⅓, 42 km, 3 + 4i and a two-by-two matrix">
  <img src="docs/screenshots/preview-light.png" width="360" alt="Catppuccin Latte light theme showing the same fraction, distance, complex number and matrix">
</p>

- **Keyboard and touch** — use shortcuts, tap the colored shift keys, or swipe to undo a whole number.
- **Scientific functions** — work with powers, roots, logarithms, trigonometry, and six memory registers.
- **[GNU MPFR](https://www.mpfr.org/) math engine** — calculate with at least 512 bits of working precision and keep up to 64 significant decimal digits per result.
- **Desktop integration** — follow the active Omarchy theme and resume your stack after closing the app.

## Command-line calculator

Run `omarpn-cli` for an [interactive terminal session](docs/manual/cli.md).
In both the CLI and TUI, press Enter on an empty prompt to duplicate X.
Try typing `7`, pressing Enter twice, then typing `*` and pressing Enter to get 49.
Backspace at an empty prompt removes X immediately. Use `undo` to restore it.
Holding Backspace while editing stops at the start of the line. Pause
for 750 ms before pressing Backspace again to remove X.
Both keys do nothing when the prompt and stack are empty.
To exit, type `/quit` or press Ctrl+D at an empty prompt.

The first command here finds a matrix’s eigenvalues. The next adds a list
and a string, then converts 100 km to miles.

<img src="docs/screenshots/cli.png" width="600" alt="Terminal stack with eigenvalues [3 1], a Fibonacci list, a string and 62.13711922 miles">

For a single calculation, run `omarpn-cli '3 4 + 5 *'`. To run a [script](docs/manual/scripts.md), use `omarpn-cli -f path/to/file.rpn`.

## Full-screen terminal preview

Current source builds include the [full-screen terminal calculator](docs/manual/tui.md), `omarpn-tui`. Try it in a terminal at least
40 columns wide and 10 rows high.

```sh
./build/omarpn-tui --fresh --no-config
```

Type `/` and pause for 500 ms to open the command palette. **Division**
is first, so pressing Enter on `/` divides Y by X before or after the
palette appears. Type more letters to filter, or press Tab for immediate
completion. Use ↑ and ↓ to choose a suggestion. Enter fills in the command,
then a separate Enter runs it. Esc closes the palette and keeps your text.

Type `/run ` and pause for 500 ms to browse files, or press Tab immediately.
Choose a directory to continue inside it. Choose a file to review the
path, then press Enter to run it. Paths can contain spaces.

After these commands, type a space and pause for 500 ms or press Tab.

| Command | Suggestions |
| --- | --- |
| `/session` | Session commands. Only `help` is available with `--fresh`. |
| `/session use`, `/session delete` | Existing session names, except with `--fresh`. Deletion still requires confirmation. |
| `/full` | `regs`, `results`, `stack` and `vars`. Type a level number to inspect it directly. |
| `/help` | Calculator operations and slash commands with short descriptions or usage syntax. Saved programs and functions are labeled. |

Palette, shortcut and action searches ignore case. Exact names appear
first, then names starting with the query, then names containing it.
The `/help` palette also searches descriptions, usage and examples after
name matches. Try `/help square root`. File suggestions preserve the
directory path and insert the filename with its original spelling.

Type to filter. Enter accepts a suggestion for review. If you've typed
an exact match, Enter runs it directly.

Use `/config list` to inspect terminal preferences. Try `/config set precision 16`,
`/config get precision`, or `/config unset precision`. Tab completes keys and
values. The TUI also opens suggestions after 500 ms. See
[configuration commands](docs/manual/sessions.md#configuration-commands).

Both terminal clients accept `/config`, `/help`, `/history`, `/results`, `/full`, `/run`,
`/session` and `/quit`. See [slash commands](docs/manual/cli.md#slash-commands)
for examples.

Use Home and End to jump to the first or last item in shortcuts, actions,
calculator panels and reports. Shift+Tab cycles backward through panel
tabs, debugger views and completion choices.

Open a calculator panel with its shortcut or **Ctrl+O**. Use ↑ and ↓
to preview a choice, Enter to apply it once, or Esc to return to your
draft. Previews use a copy of the calculator. A failed preview shows the
reason and disables the action. Panel actions use calculator undo and
leave typed command history alone.

| Shortcut | Panel | Controls |
| --- | --- | --- |
| F3 | Base | B, O, D or H selects a base. S uses X as the word size (1–64 bits). R recalls it. |
| F4 | Angle | D, R or G selects degrees, radians or gradians. |
| F5 | Units | Filter by symbol, alias or category. Attach a unit to a number or convert a quantity. |
| F6 | Complex | E prompts for two components. I pushes the imaginary unit. R and P select rectangular and polar display. |
| F7 | Matrix | Create a matrix or vector, edit X or preview the same matrix operations as desktop F7. Enter edits a cell, Tab and Shift+Tab advance or retreat, Ctrl+O saves and Esc cancels. |
| F8 | Statistics | Choose **Edit data** to edit ΣDAT in the grid. Filter by command or description. Tab toggles the observation table. Use ← and → to scroll columns or choose a column on `xcol` and `ycol`. |
| Alt+M | Memory | Tab cycles through recall, store and purge. Filter by name. Store can create a variable. Replacement and deletion require confirmation. |
| F12 | Settings | Open a view or use ← and → to preview a display setting. Changes last for this launch. Tab opens persistent Preferences. Enter edits a saved value and Delete restores its default after confirmation. |

Try `65_mph`, Enter, **F5**, then type `m/s`. The preview shows
`29.0576_m/s`. Press Enter to convert or Esc to keep the original.

In the [TUI Matrix Writer](docs/manual/matrices.md#tui-matrix-writer), **r** and **c** insert a row or column after the selection.
**R** and **C** delete the selected row or column. Press **z** to resize
(`3x4` for a matrix, `4` for a vector). New cells start at zero.
Paste numeric CSV or TSV at the selected cell with your terminal’s paste shortcut.
A tab selects TSV. Otherwise commas separate columns. The whole block must be
rectangular and valid. To enter a single decimal comma, edit the cell first.

For a fit, enter `[[1 3][2 5]] stosig`, open **F8** and type `lr`.
Enter pushes the intercept into Y and the slope into X together.
In F8, `sig+` appends X, `sig-` removes the latest row and `rclsig`
recalls a copy. The `stosig` and `clsig` actions ask for confirmation. In **Edit data**,
Ctrl+O applies the draft as one undoable edit.

Press **F11** or choose **Stack Inspector** from Ctrl+O. Up moves deeper,
Down moves toward X, and Page Up and Page Down move a screen at a time.
Home selects the deepest level and End selects X. Esc returns to the
original draft and cursor.

At 15 rows or taller, a stored-value preview follows the selection.
In the inspector, press **Space** to switch between the list and the
selected value's type, displayed text and stored literal. Use Up, Down
or the page keys to scroll long values. Stored words include bits hidden
by the current word size.

For matrices and vectors, **Space** opens a read-only grid. Move with
the arrows and scroll long cell details with Page Up or Page Down.
**Y** copies the stored cell, **A** copies the array literal and **T**
copies tab-separated rows. **Esc** returns to the same stack level.

In the browser and non-array detail view, **Enter** duplicates the selected level (pick), **R**
moves it to X (roll), and **D** deletes it after confirmation. A successful
change returns to the draft and takes one calculator undo step. At 100
levels, roll and delete remain available.

Press **Y** in the stack browser to copy the stored literal with `wl-copy`
on local Wayland. Over SSH or if the clipboard is unavailable, Y opens
a plain, scrollable value for native terminal selection. In this fallback
the table shows spaces between cells. Use the array literal to preserve
row boundaries when copying a wrapped table. Esc goes back.

On local Wayland with `wl-copy` and terminal mouse support, drag over
text to copy what you see. Double-click a number or triple-click a line.
Esc cancels a drag. **Ctrl+O → Native selection** returns mouse selection
to the terminal for the rest of the session. SSH, missing clipboard support
and failed writes use native selection automatically.

The boxed editor grows to five rows as you type. At 80 × 24, recent
results appear below the stack. At 96 × 20 or larger, registers A–F
appear alongside it. When space gets tight, the stack takes priority.

Type `3 4 +` and press Enter to see 7 in X. Left and Right move the cursor,
Shift+Left and Shift+Right select text. Ctrl+Left and Ctrl+Right move
by word. Ctrl+A and Ctrl+E move to the start and end of the line.
Ctrl+W cuts a word, Ctrl+U and Ctrl+K cut to the start or end of the line,
and Ctrl+Y pastes the last cut. Ctrl+_ undoes an edit. Ctrl+O offers
**Undo edit** and **Redo edit** separately from calculator undo and redo.
Esc releases a selection or offers to discard the draft. Ctrl+L repaints.
The prompt uses the CLI token colors. Set `highlight = off` in the CLI config
to disable syntax colors alone, or use `--no-color` for monochrome output.

Use Shift+Enter to insert a newline. If your terminal sends plain Enter
for both keys, use **Ctrl+O → Insert newline**. Bracketed paste keeps
newlines for review and undoes in one step. Enter submits the draft as
one command, joining physical lines with spaces. Soft wraps are visual only.
Type `/quit` or press Ctrl+D at an empty prompt to exit. Ctrl+Z suspends
the calculator and `fg` resumes it.

Ctrl+R searches history as you type. Repeat Ctrl+R for older matches,
or use Up and Down. Enter loads a match for review. Press Enter again
to submit. Esc or Ctrl+G restores the original draft and cursor.

Tab completes commands, saved names, programs and units. Try `49 sq`,
then Tab. Move through the choices with Tab or the arrows. Enter inserts
the highlighted choice and a separate Enter runs the draft. Esc cancels
the list. A single match is inserted immediately.

Press **Ctrl+G** at the prompt to edit the whole draft in `$VISUAL`, or
`$EDITOR` if `$VISUAL` is unset or empty. For example, try
`VISUAL=nvim ./build/omarpn-tui --fresh --no-config`. Choose an editor
that waits for the file to close. Arguments are supported, with double
quotes around paths containing spaces. The command runs without a shell.

Save the UTF-8 file and exit the editor. Review the result in the TUI
and press Enter to submit. Ctrl+_ undoes the entire import. If the editor
fails, the original draft and cursor stay in place. The TUI removes its
private temporary directory on return.

**Alt+H** opens numbered command history. Search and press Enter to edit.
**Alt+R** browses stored results. Tab switches between the two lists.
In Results, Enter recalls the original value and Space inspects it.
Ctrl+Y copies the value and Ctrl+G copies its expression. Press → to
load the expression into the editor for review before running it again.

**Alt+P** searches named RPN programs and algebraic functions in the active session.
Enter opens the source viewer. R runs the saved name on the live stack.
Ctrl+R tests the saved source or unsaved draft on a copy of the current calculator.
Esc closes the test stack without applying changes. At 90 columns or wider,
the test stack appears beside the source.

In the source viewer or editor, Ctrl+T starts the [debugger](docs/manual/programs.md#debugging-in-the-tui)
on a copy. Ctrl+B toggles a line breakpoint.
When paused, S steps into a call, N steps over, O steps out, C continues
and Esc stops. Use ↑ and ↓ to select a line and B to toggle a breakpoint.
Tab cycles through the test stack, locals, call frames, LCD and source.
Enter inspects a value or selects a frame. Esc returns to the previous view.

E edits a separate draft. Enter inserts an indented line and Tab adds two spaces.
Ctrl+O saves the definition in one undo step. Invalid drafts stay open
with the error location selected. In the browser, press Tab
then N to create, C to copy, R to rename or Delete to remove. Renaming
leaves existing references unchanged. Esc and Alt+S offer to save, discard
or keep editing a modified draft. New definitions take the form
`<< 3 ^ >>` or `'cube(x)=x^3'` for the name `cube`.

**Alt+S** browses saved sessions. Enter switches to the selected session.
Tab opens actions, including **Set as default** for the next launch.
Copy and rename act on the active calculator. Delete acts on the selected
inactive session. The same browsers are available from Ctrl+O.

If a requested session is missing at launch, choose `+` to create,
`-` for unnamed, another session name, or `--fresh`. Enter alone exits.
If a save fails at exit, use `+` to retry, a new name to save a full copy,
or `!` to discard pending changes. See [recovery](docs/manual/sessions.md#recovering-unsaved-work).

Without `--fresh`, the TUI shares the CLI's saved sessions and history.
Close a named session in one before opening it in the other with
`--session NAME`. The CLI options `--no-config`, `--no-startup`, `--full`
and `--no-color` also work here. If a session is locked, enter another
session name, type `--fresh` or press Esc to exit.

Press **F1** on a command for its usage and examples. At an empty prompt
F1 opens **Keyboard shortcuts**. Type a key such as `^P` or an action such
as `undo` to filter. Enter in help never runs an action.

Press **Ctrl+O** for **Actions**, type to filter and press Enter to run the
selected action. Tab switches between shortcuts and actions. Esc clears
the filter first, then returns to your draft. The menu also lets you hide
the memory pane to make room for long values.

The stack stays visible while you type. Wider terminals also show recent
results and memory. Up and Down move between display rows, then recall commands at
the edges. Ctrl+P and Ctrl+N browse history from any row. Open `stack`, `regs`, `vars`, `status`, `/results` or `/history` and
scroll with arrows or Page Up and Page Down. Esc returns to the prompt.
Use `/full 1` to inspect a clipped value at stored precision.

Incomplete programs continue onto another line. Use `/show` to review
the draft, `/back` to revise the last line or `/cancel` to discard it.
Try `/run docs/examples/echohunt.rpn` from the repository root. Press 0 to
scan and Q to quit the game. Programs read keys directly while waiting.
Ctrl+G cancels a wait or a prompt. A frozen LCD stays visible until the
next submission. Use `omarpn-cli` for automation.

## Install on Omarchy

Both **v0.7.0** Arch packages include the desktop app (`omarpn`) and the
command-line calculator (`omarpn-cli`). Choose the package matching `uname -m`.

| Architecture | Download |
| --- | --- |
| `x86_64` (Intel or AMD) | [Arch Linux package](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.7.0/omarpn-0.7.0-1-x86_64.pkg.tar.zst) |
| `aarch64` (ARM64) | [Arch Linux ARM package](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.7.0/omarpn-0.7.0-1-aarch64.pkg.tar.zst) |

Save the matching package and [SHA256SUMS](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.7.0/SHA256SUMS)
in `~/Downloads`. Keep the original filenames and leave the package compressed.

For additional verification before installing, use the
[GitHub CLI](https://cli.github.com/manual/gh_release_verify-asset) from
`~/Downloads` to confirm the package belongs to the release. If this
optional check fails, stop.

```sh
gh release verify-asset v0.7.0 "omarpn-0.7.0-1-$(uname -m).pkg.tar.zst" --repo echothreellc/omarchy-omarpn
```

Run the entire block. It checks only the package for your architecture and
requests administrator privileges only if verification succeeds.

```sh
(
  cd "$HOME/Downloads" || exit 1
  arch=$(uname -m)
  case "$arch" in
    x86_64|aarch64) ;;
    *) echo "Unsupported architecture" >&2; exit 1 ;;
  esac
  package="omarpn-0.7.0-1-$arch.pkg.tar.zst"
  digest=$(awk -v file="$package" '$2 == file { print $1 }' SHA256SUMS) || exit 1
  printf '%s  %s\n' "$digest" "$package" | sha256sum --check --strict - &&
    sudo pacman -U "./$package"
)
```

If checksum verification fails, stop and download both files again from the same release.

Press **Super+Space** and search for **OmaRPN**. Installation leaves Omacalc and your key bindings unchanged.

On Hyprland, the calculator requests a centered 416 × 620 floating window with seven visible stack levels at startup. **Super+T** toggles tiling. A taller window reveals more stack levels. Enlarging both dimensions scales the keypad and display together.

To uninstall the Arch package, run `sudo pacman -R omarpn`.

<details>
<summary>Build from source and install for your user account</summary>

Choose one installation method. A copy in `~/.local/bin` can take precedence over the Arch package.

```sh
sudo pacman -S --needed git base-devel cmake libedit ncurses gmp mpfr libmpc qt6-base qt6-declarative qt6-svg
git clone https://github.com/echothreellc/omarchy-omarpn.git
cd omarchy-omarpn
bin/build
```

Try `./build/omarpn` for the desktop or `./build/omarpn-cli '3 4 +'` for
the terminal. Install all three executables for your account from the project directory.

```sh
cmake --install build --prefix "$HOME/.local"
```

</details>

<details>
<summary>Match the launcher icon to your Omarchy theme</summary>

After installation, run `omarpn-theme-icon` once as your regular user. It adds OmaRPN to your Papercraft and Arcade icon overlays. Omarchy redraws the tile, stack and return arrow from the theme background, foreground and accent even when the calculator is closed. The OmaRPN helper leaves custom icons and the previous RPN Calc icon in place.

The running calculator follows the palette automatically. The standalone launcher icon uses a slate background and cyan arrow.

</details>

## Omarchy bar widget

The optional [OmaRPN launcher](https://github.com/echothreellc/omarchy-omarpn-plugin#installation) adds a button to the Omarchy bar. Install the desktop calculator first. The launcher has its own repository and updates independently of the calculator.

## First calculation

In RPN, enter the numbers first, then press the operator. To calculate **(3 + 4) × 5**, type `3 Enter 4 + 5 *`.

| Keys | What happens |
| --- | --- |
| `3 Enter` | Push 3 onto the stack. |
| `4 +` | Add 4 to 3. The result is 7. |
| `5 *` | Multiply 7 by 5. The result is **35**. |

Operators finish the current entry automatically. An empty stack shows blank values at depth 0. **Enter** finishes an entry or duplicates the top value, including zero. With no entry or value, **Enter** does nothing. The bottom row is level 1 (**x**), and the row above it is level 2 (**y**). For subtraction and division, order matters. `12 Enter 4 /` computes **y ÷ x**, giving **3**.

In a terminal, run `omarpn-cli '3 4 + 5 *'` to get the same **35**. Run
`omarpn-cli` without arguments for an interactive session. Type `/help` to
list commands or `/help root` for a worked example.

## [User manual](docs/manual/README.md)

- **Desktop** — [Keypad](docs/manual/desktop.md#keypad), [keyboard shortcuts](docs/manual/desktop.md#keyboard) and [Stack Inspector](docs/manual/desktop.md#stack-inspector)
- **Terminal** — [CLI usage](docs/manual/cli.md), [configuration and sessions](docs/manual/sessions.md) and [scripts](docs/manual/scripts.md)
- **Calculations** — [Fractions, units and precision](docs/manual/numbers.md), [number bases](docs/manual/bases.md), [complex numbers](docs/manual/complex.md), [matrices](docs/manual/matrices.md) and [statistics](docs/manual/statistics.md)
- **Programming** — [Variables, lists and strings](docs/manual/objects.md), [RPN and algebraic functions](docs/manual/programs.md), [interactive programs](docs/manual/interactive.md), [HP 48 transfer](docs/manual/transfer.md) and [examples](docs/examples/README.md)

See the [development guide](DEVELOPMENT.md) for building and testing, and the [roadmap](ROADMAP.md) for planned features.

## Credits

HP’s RPN calculators inspired the stack display and paired shift keys.
Tom Kerrigan’s iOS calculator inspired the compact touchscreen keypad.
Omacalc inspired the Omarchy theme integration
and the way the interface scales with the window.

OmaRPN is an independent project by Echo Three, LLC. No affiliation with or endorsement by the creators of these products is implied.
