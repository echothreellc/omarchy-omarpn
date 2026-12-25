# Full-screen terminal calculator

[← Command-line calculator](cli.md) · [Manual](README.md) · [Settings and sessions →](sessions.md)

Run `omarpn-tui` in a terminal at least 40 columns wide and 10 rows high.
For a trial with an empty stack, no saved settings and no startup script, run
`omarpn-tui --fresh --no-config`. For batch input, use [omarpn-cli](cli.md).

## First calculation

Type `3 4 +` and press Enter. X shows 7. Press Enter with the prompt
empty to duplicate X, then type `*` and press Enter to get 49. Type
`undo` to get both sevens back. Backspace on an empty prompt drops X.
Holding Backspace to erase text stops at the empty prompt. Release it
and wait 750 ms before pressing again to drop X.

The stack grows upward. X is level 1 and Y is level 2. The top right
shows the angle unit, base and word size. A wider window makes room
for registers. A taller one shows more stack levels and recent results.
Use F11 to inspect stored digits regardless of the display precision.

## Finding an action

Press F1 on a command such as `sqrt` to read its usage. Elsewhere F1
opens the shortcut list. Type part of a key, action or context to filter
the list. Try `^P` for Ctrl+P. Tab switches between shortcuts and actions.
Ctrl+O opens actions directly from the prompt. Enter applies the selected
action. Esc clears a menu filter first, then closes the menu.

| Key at the prompt | What opens |
| --- | --- |
| F3 / F4 | Base and word size / angle unit |
| F5 / F6 | Unit conversions / complex numbers |
| F7 | [Matrix Writer](matrices.md#tui-matrix-writer) and array operations |
| F8 | [Statistics and data editing](statistics.md#editing-data-in-the-tui) |
| F11 | Stack Inspector. Space opens a value or array. Esc returns to the stack |
| F12 | Settings. Tab opens persistent preferences |
| Alt+M | Memory. Tab cycles through recall, store and delete |
| Alt+H / Alt+R | Command history / calculation results |
| Alt+S | [Sessions](sessions.md#named-sessions) |
| Alt+P | [Programs](programs.md#editing-definitions-in-the-tui) and [debugger](programs.md#debugging-in-the-tui) |

Use arrows and Page Up or Page Down to navigate lists. Home and End
jump to the first and last items. Shift+Tab moves backward through
panels with tabs. If the terminal intercepts a function key, use Ctrl+O
and filter by action name.

## Editing and completion

Use Tab to complete a word. With several matches, Tab and Shift+Tab
move through the choices. Enter inserts a suggestion for review.
For [slash commands](cli.md#slash-commands), pause for half a second after
typing `/` or press Tab immediately. The first choice is division.
Try `/help square root` to search descriptions. Esc dismisses the palette
without deleting the draft.

Shift+Enter adds a line. If the terminal sends plain Enter instead, use
Ctrl+O and choose **Insert newline**. Ctrl+G opens an external editor
using `VISUAL` or `EDITOR`. Ctrl+R searches command history.
Ctrl+_ undoes a text edit. The calculator command `undo` reverts a
calculation. In the Matrix Writer and program editor, Ctrl+O saves
the separate draft. Check the shortcut bar for the current controls.

## Returning to work

Use `/quit` or Ctrl+D on an empty prompt to exit. The CLI and TUI share
[settings and sessions](sessions.md). Close one before opening the same
session in the other. Desktop sessions are separate.

Ctrl+L repaints the screen. Use `--no-color` for monochrome output.
If a resize notice appears, enlarge the terminal to resume. To review
all command-line options, run `omarpn-tui --help`.
