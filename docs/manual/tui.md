# Full-screen terminal calculator

[← Command-line calculator](cli.md) · [Manual](README.md) · [Settings and sessions →](sessions.md)

Run `omarpn-tui` in a terminal at least 40 columns wide and 10 rows high.
For a trial with an empty stack, no saved settings and no startup script, run
`omarpn-tui --fresh --no-config`. For batch input, use [omarpn-cli](cli.md).

Enter `/mode` to see the current mode and available choices. Search for `mode`
in F1 Help to compare examples. At an empty prompt, press Ctrl+O, type `mode`,
select a command with ↑ or ↓ and press Enter to switch. The Actions menu hides
mode changes while you edit a draft, including one recalled from history.
Use `/mode alg` to enter `sqrt(3^2+4^2)` and `/mode rpn` to resume stack commands.
Use `/mode fun` for case-sensitive calls such as `Sin[Pi/2]` in radians.
The status line shows the [entry mode](cli.md#entry-modes).
Use `/config set entry_mode fun` to [start in FUN](sessions.md#startup-configuration)
on future TUI and CLI launches. To override that preference once, run
`omarpn-tui --mode alg` (or choose `rpn` or `fun`).

The upper-right corner shows the version when space permits. Run
`omarpn-tui --version` or `omarpn-tui -v` to check it without starting the TUI.
Either flag works anywhere before `--`. The TUI accepts no positional arguments.

For Unicode input over SSH, run `locale charmap` on the remote host and
check that it reports UTF-8. If the host provides `C.UTF-8`, try
`LC_ALL=C.UTF-8 omarpn-tui --fresh --no-config`. Check `infocmp "$TERM"`
inside SSH or tmux if function keys behave unexpectedly. Ctrl+O opens
Actions when the emulator intercepts a key.

[Shortcuts](#finding-an-action) · [Editing](#editing-and-completion) · [Command palette](#command-palette) · [Panels](#calculator-panels) · [Stack Inspector](#stack-inspector) · [Programs](#programs-and-debugging) · [Sessions](#returning-to-work)

Before launching, type `omarpn-tui --` and press Tab for options, or
type `omarpn-tui --session ` with the trailing space and press Tab for
saved names. See [shell completion](cli.md#shell-completion) for Bash,
Zsh and Fish setup. Once the TUI opens, Tab uses its own editor.

See [model settings](models.md) for local status, provider tests and the session or preview preference.

## First calculation

Type `3 4 +` and press Enter. X shows 7. Press Enter with the prompt
empty to duplicate X, then type `*` and press Enter to get 49. Type
`undo` to get both sevens back. Backspace on an empty prompt drops X.
Holding Backspace to erase text stops at the empty prompt. Release it
and wait 750 ms before pressing again to drop X.

The stack grows upward. X is level 1 and Y is level 2. The top right
shows the angle unit, base and word size.

The boxed editor grows to five rows as you type. At 80 × 24, recent
results appear below the stack. At 96 × 20 or larger, registers A–F
appear alongside it. When space gets tight, the stack takes priority.

<img src="../screenshots/tui-dark.png" width="850" alt="Dark TUI theme showing the stack and registers with a fraction, polar complex number, speeds, matrix, scientific notation and hexadecimal words above recent results and the editor">

Long reports show [how many rows are hidden](#scrolling-long-reports).
Try `/llm status` and press PgDn to move from the checklist to the settings.
Press Esc to return.

## Finding an action

Press F1 on a command such as `sqrt` to read its usage. Elsewhere F1
opens the shortcut list. Type part of a key, action or context to filter
the list. Try `^P` for Ctrl+P. Tab switches between shortcuts and actions.
Ctrl+O opens actions directly from the prompt. Enter applies the selected
action. Esc clears a menu filter first, then closes the menu.

Enter in shortcut help never runs an action. In Actions, you can also hide the memory pane to make room for long values.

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

Use the arrows and Page Up or Page Down to navigate lists. Home and End
jump to the first and last items. Shift+Tab moves backward through
panel tabs, debugger views and completion choices. If the terminal intercepts a function key, use Ctrl+O
and filter by action name.

## Editing and completion

Press Enter after each row of an [open matrix](cli.md#multiline-editing).
The editor keeps the draft until you close the outer bracket. Vectors
work the same way.

Left and Right move the cursor.
Shift+Left and Shift+Right select text. Ctrl+Left and Ctrl+Right move
by word. Ctrl+A and Ctrl+E move to the start and end of the line.
Ctrl+W cuts a word, Ctrl+U and Ctrl+K cut to the start or end of the line,
and Ctrl+Y pastes the last cut. Ctrl+_ undoes an edit. Ctrl+O offers
**Undo edit** and **Redo edit** separately from calculator undo and redo.
[Esc or Ctrl+G](README.md#cancelling-an-interaction) backs out of an open
view. At the main prompt either key releases a selection, clears one line
immediately or asks before discarding multiple lines. Ctrl+L repaints.
The prompt uses the CLI token colors. Set `highlight = off` in the CLI config
to disable syntax colors alone, or use `--no-color` for monochrome output.

Up and Down move between display rows, then recall commands at the edges. Ctrl+P and Ctrl+N browse history from any row.

At the RPN prompt, `'2+3` pushes 5 while `'2+3'` pushes a formula.
Use Shift+Enter to insert a newline before closing the quote. If your
terminal sends plain Enter
for both keys, use **Ctrl+O → Insert newline**. Bracketed paste keeps
newlines for review and undoes in one step. Enter submits the draft as
one command, joining physical lines with spaces. Soft wraps are visual only.

Tab completes commands, saved names, programs and units. Try `49 sq`,
then Tab. Move through the choices with Tab or the arrows. Enter inserts
the highlighted choice and a separate Enter runs the draft. Esc cancels
the list. A single match is inserted immediately.

### External editor

Press **Alt+E** at the prompt to edit the whole draft in `$VISUAL`, or
`$EDITOR` if `$VISUAL` is unset or empty. For example, try
`VISUAL=nvim ./build/omarpn-tui --fresh --no-config`. Choose an editor
that waits for the file to close. Arguments are supported, with double
quotes around paths containing spaces. The command runs without a shell.

Save the UTF-8 file and exit the editor. Review the result in the TUI
and press Enter to submit. Ctrl+_ undoes the entire import. If the editor
fails, the original draft and cursor stay in place. The TUI removes its
private temporary directory on return.

## Command palette

Type `/` and pause for 500 ms to open the command palette. **Division**
is first, so pressing Enter on `/` divides Y by X before or after the
palette appears. Type more letters to filter, or press Tab for immediate
completion. Use ↑ and ↓ to choose a suggestion. Enter fills in the command,
then a separate Enter runs it. Esc closes the palette and keeps your text.

Type `/run ` and pause for 500 ms to browse files, or press Tab immediately.
Choose a directory to continue inside it. Choose a file to review the
path, then press Enter to run it. Paths can contain spaces.

Selecting a command that can take another argument adds a space.
For example, completing `/llm retr` leaves you ready to type `test`.
A complete command such as `/llm status` ends at the last letter.

After these commands, type a space and pause for 500 ms or press Tab.

| Command | Suggestions |
| --- | --- |
| `/config` | Actions, preference keys and available values. |
| `/import`, `/export` | Transfer types and paths. Session imports need a new session name before the path and are unavailable with `--fresh`. |
| `/export object` | Stored names, then a destination path. |
| `/session` | Session commands. Only `help` is available with `--fresh`. |
| `/session use`, `/session delete` | Existing session names, except with `--fresh`. Deletion still requires confirmation. |
| `/full` | `regs`, `results`, `stack` and `vars`. Type a level number to inspect it directly. |
| `/llm` | Model commands with descriptions. For example, `capabilities` shows local information and `test` sends a calculation to the solver. |
| `/help` | Calculator operations and slash commands with short descriptions or usage syntax. Saved programs and functions are labeled. |

Palette, shortcut and action searches ignore case. Exact names appear
first, then names starting with the query, then names containing it.
The `/help` palette also searches descriptions, usage and examples after
name matches. Try `/help square root`. File suggestions preserve the
directory path and insert the filename with its original spelling.

Type to filter. Enter accepts a suggestion for review. If you've typed
an exact match, Enter runs it directly.

<img src="../screenshots/tui-dark-help.png" width="850" alt="Dark TUI theme with the /help sin palette listing matching commands and their descriptions.">

Use `/config list` to inspect terminal preferences. Try `/config set precision 16`,
`/config get precision`, or `/config unset precision`. Tab completes keys and
values. The TUI also opens suggestions after 500 ms. See
[configuration commands](sessions.md#configuration-commands).

Use [`/import` and `/export`](terminal-transfer.md) to move sessions, named
objects and numeric tables. Pause after the command and a space to pick
the type, then complete the filename. Press Enter at a replacement prompt
to keep the existing file.

See [slash commands](cli.md#slash-commands) for the full list shared by
the CLI and TUI, with examples.

## Ask a question

Use `/help /ask` for setup, a sample question and how to review the result.
Use `/help /llm` to see which commands work locally and which contact a
provider. Both help topics work offline.

The `/ask` header displays `AI MAY MAKE MISTAKES - CHECK RESULTS`.
Check the proposed calculation and units before accepting the result.
See [what to expect from local models](models.md#what-to-expect-from-local-models)
for a worked example, common mistakes and accuracy figures.

Use `/llm retrieval status` for [local index diagnostics](models.md#retrieval-diagnostics).
Check cached vectors with `/llm retrieval verify` and restore missing or damaged entries with `/llm retrieval repair`. Run `/llm retrieval prune` to apply cache limits locally. Use `/llm retrieval probe` to check an unversioned model with one diagnostic request.

Try `/help percent.discount` for an offline example. See
[keyword examples](models.md#keyword-examples) to enable or adjust solver hints.

Run `/llm status` to check local readiness. If sqlite-vec is unavailable,
`/ask` shows recovery instructions before sending anything to a model.
Enter `/ask` to [configure the three models and vector retrieval](models.md#configure-ask)
if setup is incomplete. Enter each command while the instructions are visible.
Esc returns to the calculator and keeps settings already saved. When setup
is complete, type `/ask What is half of 42?`
and press Enter. The question stays in the calculator input box.
Tab completes the command. After the space, ↑ and ↓ move through wrapped
question text without recalling history. Question and RPN editors both use a `?` prompt.
Check `/llm status` before asking. Conversion questions also go to the
provider. For a local conversion, enter `36_km/hr 1_m/s convert` directly.

Loopback skips question approval. For remote HTTP and HTTPS, check the
provider, URL, connection and models. The prompt shows the API key variable
name when configured. Remote HTTP exposes questions and any key in clear text.
The `[y/N/always]?` input stays visible while you scroll. If the footer says
**Scroll to answer**, use ↓ or PgDn until **Enter Submit** appears.
Type `y` or `yes` in any letter case and press Enter to approve. Enter alone
declines. Esc cancels at any point.
Session approval covers both `/ask` and `/llm retrieval test` until settings change,
you reload the configuration, switch sessions or exit.

While waiting for an answer, a spinner shows the request number and elapsed time.

Type `/llm ` and pause or press Tab to see command descriptions. The
[model tests](models.md#inspect-and-test-models) share a separate diagnostic approval. Esc cancels the current test and any remaining steps.
At a provider prompt, type `always` to save that approval. See
[provider approvals](models.md#provider-approvals) for certificate checks
and how to revoke each permission.

Use `/llm usage` to see [session requests and token totals by model](models.md#session-usage).
For [clarification](models.md#clarifying-a-question-or-correcting-rpn), edit
the prefilled question and press Enter to submit it. The panel counts only
revisions, starting at `Round 1 of 4`.
PgUp and PgDn scroll the explanation. Invalid RPN opens a separate editor.
Use ↑ and ↓ to scroll the original proposal. The **Answer:** line at the top of
`/ask` shows a green ✓ with the result or a red ✗ with the current error as
you type. **Enter Check** highlights an error.
Change the rejected RPN and leave exactly one result on the stack. When the
footer shows **Enter Review**, press Enter to review the corrected answer.
In session mode, press Enter again at **Accept** to add it to the stack.
Edits stay local.
Esc or Ctrl+C cancels and returns to the calculator. Questions and answers
stay out of history, completion and saved drafts.

You can also choose `/ask` in **Ctrl+O** while keeping an ordinary draft.
Review the question, RPN, units and answer. The answer stays at the top
while you scroll through **Evaluation Result** during editing and review.
The result unit includes its name when available, such as `miles per hour (mph)`.
Other calculated units use the symbol alone. Model suggestions are marked unverified.
Check the math against the question. A valid expression can still be wrong.

- **E** or **e** opens the RPN editor. Changes recalculate locally and clear
  any suggested unit. Press Enter to review a valid revision.
- **Enter** (Return) accepts once in the default `session` mode. After editing,
  press Enter again when the review appears. This adds one undo step,
  saves the expression and value in `/results` and records the RPN in history.
  Its numbers can reveal private information even after undo.
- **Esc** discards the conversation. In [preview mode](models.md#session-or-preview)
  acceptance is unavailable. Enter and Backspace leave the stack alone during review.

## Calculator panels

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

In **Alt+M** → **STO**, storing in A–F or a named variable removes X from
the stack. Use `dup` before storing to keep a copy. **RCL** pushes a copy
of the stored object. For example, `3 7 stoA` leaves 3 on the stack and
stores 7 in A. Enter `A` to put 7 back above 3.

### Matrix Writer

In the [TUI Matrix Writer](matrices.md#tui-matrix-writer), **r** and **c** insert a row or column after the selection.
**R** and **C** delete the selected row or column. Press **z** to resize
(`3x4` for a matrix, `4` for a vector). New cells start at zero.
Paste numeric CSV or TSV at the selected cell with your terminal’s paste shortcut.
A tab selects TSV. Otherwise commas separate columns. The whole block must be
rectangular and valid. To enter a single decimal comma, edit the cell first.

### Statistics

For a fit, enter `[[1 3][2 5]] stosig`, open **F8** and type `lr`.
Enter pushes the intercept into Y and the slope into X together.
In F8, `sig+` appends X, `sig-` removes the latest row and `rclsig`
recalls a copy. The `stosig` and `clsig` actions ask for confirmation. In **Edit data**,
Ctrl+O applies the draft as one undoable edit.

## Stack Inspector

Press **F11** or choose **Stack Inspector** from Ctrl+O. Up moves deeper,
Down moves toward X, and Page Up and Page Down move a screen at a time.
Home selects the deepest level and End selects X. Esc returns to the
original draft and cursor.

At 15 rows or taller, a stored-value preview follows the selection.
In the inspector, press **Space** to switch between the list and the
selected value's type, displayed text and stored literal. For expressions,
the type shows how `eval` handles angles. ALG uses the session angle
setting and FUN always uses radians. See the [mode comparison](cli.md#entry-modes).

Use Up, Down or the page keys to scroll long values. Stored words include
bits hidden by the current word size.

For matrices and vectors, **Space** opens a read-only grid. Move with
the arrows and scroll long cell details with Page Up or Page Down.
**Y** copies the stored cell, **A** copies the array literal and **T**
copies tab-separated rows. **Esc** returns to the same stack level.

In the browser and non-array detail view, **Enter** duplicates the selected level (pick), **R**
moves it to X (roll), and **D** deletes it after confirmation. A successful
change returns to the draft and takes one calculator undo step. At 100
levels, roll and delete remain available.

Press **Y** in the stack browser to copy the stored literal with `wl-copy`
on local Wayland or `pbcopy` on a local Mac. Over SSH or if the clipboard is unavailable, Y opens
a plain, scrollable value for native terminal selection. In this fallback
the table shows spaces between cells. Use the array literal to preserve
row boundaries when copying a wrapped table. Esc goes back.

### Copying terminal text

With terminal mouse support and a local clipboard helper, drag over
text to copy what you see. Double-click a number or triple-click a line.
Esc cancels a drag. **Ctrl+O → Native selection** returns mouse selection
to the terminal for the rest of the session. SSH, missing clipboard support
and failed writes use native selection automatically.

## Scrolling long reports

Look for **↓ 12 more** along the bottom border or **↑ 6 more** at the top.
These counts include wrapped rows. The right border marks your position,
and **7–12 of 24** shows which rows you can see. On narrow screens the
range shortens to **7–12/24** or disappears to leave room for the title
and warnings. Both arrows can share the bottom border. The indicators
disappear when the text fits.

In a report, use Up and Down for one row, PgUp and PgDn for a page,
Home and End for either end, and Esc to return. The mouse wheel works
when TUI mouse tracking is active. While editing a question, use PgUp
and PgDn to scroll the report without moving the cursor.

## History and results

Ctrl+R searches history as you type. Repeat Ctrl+R for older matches,
or use Up and Down. Enter loads a match for review. Press Enter again
to submit. Esc or Ctrl+G restores the original draft and cursor.

**Alt+H** opens command history and **Alt+R** opens saved results.
Tab switches between them. Type to filter, use ↑ and ↓ to move, or press
Home for the newest match and End for the oldest. Esc returns to your draft.

| Key | History | Results |
| --- | --- | --- |
| Enter | Load the command for editing | Push the saved value |
| → | Edit the command | Edit the expression |
| Space | Add a space to the filter | Inspect the saved value |
| Ctrl+Y | Copy the command | Copy the stored value |
| Alt+Y | Copy the command | Copy the expression |

Copying leaves the draft untouched. The copied text excludes entry numbers
and mode labels. If the clipboard is unavailable, select the text in the
terminal and press Esc to return to the browser.

Ctrl+R and Alt+H show the saved mode beside each history match. Editing a
command or result expression uses its original mode for one draft. Submit
or cancel to return to your previous mode. Older entries without a recorded
mode use the current one. Calculations use the current settings, variables
and stack. See [History and autosave](cli.md#history-and-autosave).

For example, if you calculated `sqrt(side)` in ALG when `side` was 25
and later changed it to 81, Enter still recalls 5. Press → followed by
Enter to recalculate and get 9.

Open `stack`, `regs`, `vars`, `status`, `/results` or `/history` and
scroll with arrows or Page Up and Page Down. Esc returns to the prompt.
Use `/full 1` to inspect a clipped value at stored precision.

## Programs and debugging

**Alt+P** searches named RPN programs and algebraic functions in the active session.
Enter opens the source viewer. R runs the saved name on the live stack.
Ctrl+R tests the saved source or unsaved draft on a copy of the current calculator.
Esc closes the test stack without applying changes. At 90 columns or wider,
the test stack appears beside the source.

In the source viewer or editor, Ctrl+T starts the [debugger](programs.md#debugging-in-the-tui)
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

### Running interactive programs

Incomplete programs continue onto another line. Use `/show` to review
the draft, `/back` to revise the last line or `/cancel` to discard it.
Try `/run docs/examples/echohunt.rpn` from the repository root. Press 0 to
scan and Q to quit the game. Programs read keys directly while waiting.
Esc or Ctrl+G cancels a key wait or a prompt. A frozen LCD stays visible until the
next submission. Use `omarpn-cli` for automation.

## Returning to work

Type `/quit` or press Ctrl+D at an empty prompt to exit. Ctrl+Z suspends the calculator and `fg` resumes it.

**Alt+S** browses saved sessions. Enter switches to the selected session.
Tab opens actions, including **Set as default** for the next launch.
Copy and rename act on the active calculator. Delete acts on the selected
inactive session. The same browsers are available from Ctrl+O.

If a requested session is missing at launch, choose `+` to create,
`-` for unnamed, another session name, or `--fresh`. Enter alone exits.
If a save fails at exit, use `+` to retry, a new name to save a full copy,
or `!` to discard pending changes. See [recovery](sessions.md#recovering-unsaved-work).

Without `--fresh`, the TUI shares the CLI's saved sessions and history.
Close a named session in one before opening it in the other with
`--session NAME`. The CLI options `--no-config`, `--no-startup`, `--full`
and `--no-color` also work here. If a session is locked, enter another
session name, type `--fresh` or press Esc to exit.

Desktop sessions are separate. If a resize notice appears, enlarge the terminal to resume. Run `omarpn-tui --help` for all options.
