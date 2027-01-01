# Command-line calculator

[← Desktop calculator](desktop.md) · [Manual](README.md) · [Full-screen terminal calculator →](tui.md)

[Shell completion](#shell-completion) · [Editing and completion](#editing-and-completion) · [Terminal colors](#terminal-colors) · [Reports and full precision](#reports-and-full-precision) · [Registers and stack operations](#registers-and-stack-operations) · [History and autosave](#history-and-autosave) · [Batch output and exit status](#batch-output-and-exit-status) · [Multiline editing](#multiline-editing)

With the combined package or a standard source install, run `omarpn-cli`
to open the interactive calculator. Desktop and CLI sessions stay separate.

## Entry modes

The CLI and TUI start in RPN by default. Use `/config set entry_mode alg`
to start both in ALG on future launches. Switching with `/mode` or recalling
a command leaves the [startup preference](sessions.md#startup-configuration) unchanged.

Enter `/mode` to see the current mode and all three choices. Type
`/mode` followed by a space. Press Tab in the TUI or Tab twice in the CLI
to see each mode with a short example. Use `/help /mode` to compare results.

The CLI and TUI share these modes. The second column runs immediately.
Enter the literals and `input` commands in RPN mode to defer evaluation.

| Mode | Enter to get 5 | Stored literal | Options for `input` | What `eval` does |
| --- | --- | --- | --- | --- |
| `/mode rpn` | `25 sqrt` | `<< 25 sqrt >>` | `{ rpn v obj }` | Runs the program on the stack |
| `/mode alg` | `sqrt(25)` | `'sqrt(25)'` | `{ alg v obj }` | Evaluates with the session angle setting |
| `/mode fun` | `Sqrt[25]` | `fun'Sqrt[25]'` | `{ fun v obj }` | Evaluates in radians |

For example, enter `"Formula?" { fun v obj } input` and reply `Sqrt[25]`.
The object remembers its notation. Enter `eval` to get 5. The `v` flag
lets you correct invalid syntax. Omit `obj` to receive a string.
Only evaluate trusted replies. See [Returning an object](interactive.md#returning-an-object).

Use `/mode alg` for algebraic input. Enter `sqrt(3^2+4^2)` to push 5, then
`/mode rpn` and `2 *` to get 10. Use explicit multiplication. Each expression
pushes one result in a single undo step. Bare `/` still divides stack
operands. Return to RPN for programs and stack commands.

Use `/mode fun` for case-sensitive calls such as `Sqrt[Power[3,2]+4^2]`.
`Log[E]` is the natural logarithm and `Log[2,8]` gives 3. Use `Pi` and
`E` for constants. Other functions include `Factorial`, `Abs`, `Exp`,
`Sin`, `Cos` and `Tan`. Use `ArcSin` for inverse sine and `Sinh` for
hyperbolic sine. FUN always uses radians. Returning to ALG or RPN
restores the session angle convention. Tab completes `Sq` to `Sqrt[`.
Use `/help Log` for both logarithm forms.

Switching sessions keeps the current entry mode. A recalled command uses
its own mode while you edit and run it. For example, recall `Sqrt[25]`
from RPN. The prompt shows FUN while you edit. Press Enter to get 5,
then type `2 *` at the RPN prompt to get 10. Cancelling the draft or
submitting an invalid expression also returns to RPN. Older entries with
no recorded mode use the current prompt. See [History and autosave](#history-and-autosave).

Use `--mode rpn`, `--mode alg` or `--mode fun` to override the startup
preference for one launch. For example, `omarpn-cli --mode fun` opens a
FUN prompt. The same option selects the syntax for a batch calculation.

```sh
omarpn-cli --mode rpn 25 sqrt
omarpn-cli --mode alg 'sqrt(3^2+4^2)'
omarpn-cli --mode fun 'Sqrt[3^2+4^2]'
```

Each command prints 5. Add `--json` for a snapshot. In ALG or FUN, quote
the whole expression as one argument or pipe one expression per nonblank line. Batch input
defaults to RPN regardless of `entry_mode`. Omit `--mode` with `--file`,
`--keys` and `--list-sessions`. Startup scripts and script files use RPN.

Run `omarpn-cli --version` or `omarpn-cli -v` to print the executable name
and version on one line and exit without reading input or opening a session.
Either flag takes precedence anywhere before the first standalone `--`.

Use `--` to end option processing. Operands on either side stay in order.
For example, `omarpn-cli 5 -- 7` prints 7 because the CLI shows X by default.
Run `omarpn-cli 5 -- 7 stack` to see both values or `omarpn-cli 5 -- 7 +`
to add them. Negative values and subtraction work with or without the
separator. Choose either `--json` or `--full` for output.

<img src="../screenshots/cli-dark.png" width="670" alt="CLI in a dark theme showing an exact half, a complex number in polar form, eigenvalues [3 1] and 100 km converted to miles">

For a CLI-only source install, use CMake, a C++17 compiler, pkg-config,
Qt 6 Core, libedit, GMP, GNU MPC and MPFR 4.2 or later. The CLI runs without a graphical session.

```sh
cmake -S . -B build/cli -DOMARPN_BUILD_GUI=OFF
cmake --build build/cli
cmake --install build/cli --prefix "$HOME/.local"
```

With `~/.local/bin` on your PATH, try these calculations.

```sh
omarpn-cli 12 3 /                  # 4
omarpn-cli '5 fact'                   # 120
omarpn-cli '3 square 4 square + sqrt'  # 5
omarpn-cli '-2.5 100 *'           # -250
printf '12 3 /\n2 +\n' | omarpn-cli  # 6
```

Use `omarpn-cli -f PATH [LITERAL ...]` to [run a script with initial stack values](scripts.md#pass-arguments-from-the-shell). The last argument becomes X.

Use `pi` (π), `tau` (2π), `euler` (Euler’s number), and `phi`
(the golden ratio) as operands. For example, `omarpn-cli 'tau 3 *'` gives
the circumference of a circle with radius 3. In `--keys` mode, `e` still
starts an exponent. Key sequences follow the updated keypad layout.
Use `left space` for EEX, `left .` for Unix seconds and `right .` for
milliseconds. For example, `omarpn-cli --keys 3 left space 4 enter`
puts 30000 at X.

At an empty interactive prompt in the CLI or TUI, Enter duplicates X,
including zero. The copy retains the full value and can be undone with
`undo`. Backspace at an empty prompt removes X immediately. With text
in the prompt it edits the draft. In both terminal clients, holding
Backspace to erase text stops at the empty prompt. After releasing it,
wait 750 ms before pressing again to remove X. An empty stack stays empty. Neither
shortcut adds a command to history.
Whitespace-only input and blank lines in scripts and pipes are ignored.

Each number pushes one operand. Use `dup` to copy the top object,
`sq` to square x and `rand` to push a random number strictly between 0 and 1.
`enter`, `square` and `random` are also accepted. On an empty stack `dup`
reports a missing operand and `enter` does nothing. Random sequences use
Qt’s random generator and do not reproduce the HP seed sequence.
For real x, use `neg` to negate x and `sign` to get −1, 0 or 1 according to its sign.
For example, `-7 neg` gives `7` and `-7 sign` gives `-1`. The keypad’s
**±** key still changes the sign, including during exponent entry.
In `--keys` mode, the legacy key ID `sign` still presses **±**.

Use `fact` to calculate the factorial of the top
value. It must be an integer from 0 through 4000.
Quote expressions containing `*` so the shell leaves it intact. Run
`omarpn-cli` in a terminal for a numbered stack with level 1 at the bottom.

See [model settings](models.md) for local status, provider tests and the session or preview preference.

## Shell completion

In Bash, Zsh or Fish, type one of these lines and press Tab before
launching the calculator. For the session example, include a space after
`--session`. The file example assumes you are in the repository root.

| Type | What to expect |
| --- | --- |
| `omarpn-cli --no-` | Options such as `--no-color` and `--no-config` |
| `omarpn-tui --session ` | Saved session names shared by both clients |
| `omarpn-cli -f docs/examples/h` | The script `hypot.rpn` |
| `omarpn-cli 49 sqr` | `sqrt` |
| `omarpn-cli help sq` | Matching help topics |
| `omarpn-cli 100_k` | Units such as `100_km` and `100_kg` |

Both clients suggest compatible launch options. The CLI also completes
calculator words, register names and reports in expressions. After a
[script path](scripts.md#pass-arguments-from-the-shell), type literals.
Unit suffixes still complete there. A folder keeps the path open for
the next component. Quote shell metacharacters as usual.

The shell controls menus, sorting and insertion. Zsh and Fish can show
descriptions. In Fish, move to the end of the token before completing.
For completion inside a word in Zsh, enable `setopt COMPLETE_IN_WORD`.
The provider ranks exact names before prefixes and substrings. Some
shells further filter the results.

Tab reads saved session names only when completing a session argument.
It never opens a session, reads history, runs startup code or evaluates
your input. For private names such as saved functions, launch the
calculator and use [interactive completion](#editing-and-completion).

### Enabling completion

The Arch package and CMake install a completion file for each installed
terminal client. Start a new shell after installation. For a custom
prefix, put its `bin` directory on PATH and replace `/usr` below with
the install prefix.

- **Bash** uses `bash-completion` for automatic loading. To try the CLI
  directly, run `source /usr/share/bash-completion/completions/omarpn-cli`.
- **Zsh** looks for `_omarpn-cli` and `_omarpn-tui` in
  `/usr/share/zsh/site-functions`. Include the directory in `fpath`
  before running `autoload -Uz compinit && compinit`.
- **Fish** loads files from `/usr/share/fish/vendor_completions.d`.
  For a custom install, source the matching `omarpn-cli.fish` or
  `omarpn-tui.fish` file from that prefix.

If suggestions are missing, check `command -v omarpn-cli` or
`command -v omarpn-tui`. The executable and completion files should
come from the same build. For a source build without installation,
use `build/` on PATH and the corresponding files under
`build/completions/` in place of `/usr/share/`.

## Slash commands

In the interactive CLI and TUI, begin a submission with a slash followed
by a command name. A bare `/` divides Y by X. You can still enter `12 3 /`,
`1/3` and `60_m/s` as usual.

| Command | Purpose |
| --- | --- |
| `/help`, `/help sqrt` | Browse commands or read about one operation. |
| `/config list` | Inspect terminal preferences. Use `/config help` for changes. |
| `/history 10` | List the last ten commands. Omit the count for all retained commands. |
| `/results sqrt` | Search saved expressions. Omit the query to list results or use a count. |
| `/full 2` | Inspect level 2 at stored precision. Omit the level for X. |
| `/run ~/math/example.rpn` | Run a script in this session. Tab completes paths, including names with spaces. |
| `/export session ~/work.omarpn` | [Export a session, object or table](terminal-transfer.md). Confirm before replacing a file. |
| `/import session travel ~/work.omarpn` | Create a new saved session. Use `/session use travel` to open it. |
| `/session list` | List sessions. Use `/session help` for session management. |
| `/quit` | Exit the interactive calculator. |

On a continuation line, use `/show`, `/back` or `/cancel` to manage the
draft. Previous colon spellings and bare `help`, `history`, `results` and
`quit` no longer invoke terminal commands. The bare names are available
for variables and programs. Calculator operations such as `stack`, `regs`
and `2 result` keep their RPN syntax. Shell help remains available with
`omarpn-cli help sqrt` or `omarpn-cli --help sqrt`.

## Editing and completion

[Esc and Ctrl+G](README.md#cancelling-an-interaction) clear an unfinished
line without executing it or adding it to history. On a continuation line,
type `y` at `[y/N]?` and press Enter to discard the whole draft. Press Enter alone to
keep editing. Esc waits briefly for a possible cursor or Alt key sequence.

The CLI leaves function keys to your terminal and libedit configuration.
Type `/help` for commands, `status` for calculator modes or `stack` to inspect
levels. The [desktop shortcuts](desktop.md#keyboard) apply to `omarpn`.

Use **↑** and **↓** to recall commands across launches. Use **←** and
**→** to move the cursor, edit the line, then press **Enter** to run it.
Press **Ctrl+R** and type part of a command to search backward through
history. Press **Ctrl+R** again for an older match, **Enter** to run the
match, or **Esc** or **Ctrl+G** to cancel. Search includes saved commands unless you
started with `--fresh`.

Commands and control words are lowercase and case-sensitive. The register
commands keep their uppercase letters (`A` through `F` and `stoA` through
`stoF`). Only exact spellings are reserved, even inside single quotes.
For example, `pos` searches a list or string, while `POS` and `Pos` are
distinct variable names. Conversion commands accept both ASCII and Unicode
arrows (`->str` or `→str`, `str->` or `str→`, `->list` or `→list`, `list->` or `list→`).
Programs also accept `<< >>` for `« »`, `->` for `→`, and `!=`, `<=`, `>=`
for `≠`, `≤`, `≥`. All eight [games](../examples/README.md) use the Unicode spellings.

Press **Tab** to complete a command, constant, saved variable name or unit.
For example, type `49 sqr` and press **Tab** to complete `sqrt`, or type
`60_mp` and press **Tab** to complete `60_mph`. Matching in RPN input is case-sensitive.
If several choices share a prefix, press **Tab** again to list them.

Slash command completion ignores case. A single match adds a space if another
argument can follow, as in `/config set llm_model `. Tab prefers names starting with
what you typed, then looks for the text anywhere in a name. For paths,
it searches the filename in the directory you entered and preserves the
file's spelling. For `/help`, it also searches descriptions, usage and
examples. Try typing `/help square root` and pressing **Tab**.

Type `/help` to list commands or `/help root` to see operand order and an example.
For `27 3 root → 3`, the rightmost input is x (3) and the number below it
is y (27). Results also show the top of the stack on the right.
Press **Tab** after `/help sqr` to complete `sqrt`. From the shell, use
`omarpn-cli help sqrt` or `omarpn-cli --help sqrt`. Help leaves the stack
and undo history unchanged. Type `undo` to reverse a step or `/quit` to exit.
Ctrl+D also exits at an empty prompt. Enter `/quit` by itself. It stays
out of command history.


## Terminal colors

Interactive output follows your terminal palette. Cyan marks the prompt,
stack levels and labels. Bold green highlights x and red marks errors.
As you type, the CLI highlights commands and program delimiters in cyan,
numeric literals in green, names and quoted text in yellow, and units in
magenta. Numeric literals include fractions, complex numbers, integer
words, vectors and matrices. The editor checks each array as a whole.
For example, `[[3][4]] qr` shows the matrix in green and `qr` in cyan.
Complex pairs work inside arrays. For example, `[3 (0,4)] abs` gives 5.
See [vectors and matrices](matrices.md) for storage and editing.
A ragged matrix like `[[1][2 3]]` stays red until the rows have equal length.

Red also flags malformed numbers, unknown units and unexpected symbols.
A name can be a new variable, so its color does not imply it exists.
Highlighting leaves the input and history unchanged.

Run `omarpn-cli --no-color` or set `NO_COLOR=1` to disable colors.
One-shot commands, pipes, JSON, keypad mode and dumb terminals stay plain.


## Reports and full precision

To inspect the calculator, enter a command at the prompt or put it at the end
of an expression. These commands leave stack values, registers and undo history intact.

The prompt keeps arrays on one line. Run `stack` to expand them into indented grids with numbered rows and columns.

<img src="../screenshots/cli-dark-stack.png" width="700" alt="Dark CLI theme with the same vector and matrix shown inline and expanded beneath Y and X in the stack report">

| Command | Output |
| --- | --- |
| `stack` | Every occupied level, right-aligned up to 100, with `X 1` at the bottom and `Y 2` above it |
| `regs` | All six registers, A through F |
| `status` | Angle unit, base, word size, precision, stack depth, observation count and fit model |
| `vars` | Named variables and their values |

The interactive stack shows one line per array, using dimensions when
the literal is too wide. X is bold green and Y is cyan when color is enabled.
Type `stack` to inspect arrays as numbered tables. Wide tables continue
in column groups with repeated row labels. Use
`/full stack` for the original bracket notation with stored precision.
Pipes, scripts and one-shot commands retain literal output.

At the interactive prompt, use `/full` for a one-time view at stored precision.
For example, after `1 3 /`, type `/full` to see all 64 significant digits.
The next calculation uses your usual display precision.

| Command | Show at stored precision |
| --- | --- |
| `/full` | x only |
| `/full 2` | y, or use any occupied level number |
| `/full stack` | Every level, regardless of `stack_depth` |
| `/full regs` | Registers A–F |
| `/full vars` | Named variables |
| `/full results` | Saved calculations and their results |

These commands use the same formatting as `--full`. They leave the stack,
undo and redo, command history and saved results unchanged.


## Registers and stack operations

For example, `42 stoA` stores 42 in A and removes x from the stack.
When upgrading older scripts, use `42 dup stoA` to retain x. Use `A` to
recall it or `regs` to see `A = 42` alongside the other registers. The same
pattern applies through `stoF` and `F`. With `--full`, all listed levels and
registers use stored precision. With `--json`, `regs` adds a `registers` object
to the snapshot.

Use `n pick` to copy level n to the top or `n roll` to move it there.
Both consume the depth before counting from x (level 1). For example,
`10 20 30 3 pick` leaves `10 20 30 10` on the stack. `1 pick` duplicates x
like `enter`, and `2 pick` copies y like `over`.

Use `lastx` to push a copy of x from just before the last successful
calculation or conversion. For example, `10 4 / lastx` leaves `2.5 4`,
so `*` returns 10. Repeated recalls, stack operations (including `clear`),
memory commands, mode changes and failed calculations leave LAST X intact.
Undo and redo restore it along with the stack. Before the first calculation,
`lastx` reports that no previous X value is available.

Use `lastarg` to recall all operands of that calculation in their original
order. For example, `10 4 / lastarg` leaves `2.5 10 4`. A following `-`
computes 10 − 4 and leaves `2.5 6`. For a unary operation such as `sqrt`,
`lastarg` and `lastx` both recall x. For `%`, `lastarg` recalls y and x even
though the calculation also keeps y. Recall is one undoable step and requires
room for every operand. Older sessions that saved only x recall just that
value until the next calculation.


## History and autosave

The interactive CLI saves the stack, last operands, six registers, named variables, angle unit, number base,
and word size after each change. By default it keeps the last 100 command lines, skipping
consecutive duplicates in the same entry mode. Type `/history` for a numbered list or `/history 10` for
the last ten commands. Numbers keep increasing during a session. After command
101, the list runs from 2 to 101. The history file stores only commands, so
the next launch numbers those same entries from 1 to 100. Listing history
leaves the stack and history unchanged.

Recall restores the input syntax. The calculation uses the current stack,
variables, angle setting, base and word size. For example, replaying
`30 sin` after switching to radians gives a different answer. Replay
`deg 30 sin` to set degrees explicitly. FUN always uses radians. To reuse a
stored value without running its calculation again, use `/results` and
`N result`.

By default the interactive CLI saves up to 100 calculator steps across launches.
Each change counts separately, so `10 4 /` takes three steps. After restarting,
`undo` restores 10 and 4. You can quit, reopen and use `redo` to divide again.
A new calculator change clears redo. Command history is separate, so even
after `clear`, previous values may still be recovered with `undo`.
The CLI stores its own state under `$XDG_STATE_HOME/omarpn-cli/` (default
`~/.local/state/omarpn-cli/`), separate from the desktop calculator.
Only one terminal can open each persistent session at a time, including the
unnamed session. Use a different name or `--fresh` in another terminal.
Close older CLI versions before managing their sessions, since those
versions do not check session locks.

At the interactive prompt, enter a shortcut on its own line to echo and run
a previous command. If the entry comes from disk, has an unknown mode or
uses a different mode, review the target mode and command before confirming.
The original prompt mode stays in effect after expansion or cancellation.
History records the expanded command. A failed lookup
leaves both the stack and history unchanged.

| Shortcut | Command to run |
| --- | --- |
| `!!` | Previous command |
| `!42` | Entry numbered 42 in `/history` |
| `!-3` | Third most recent command |
| `!sin` | Most recent command starting with `sin` |
| `!?sqrt?` | Most recent command containing `sqrt` |

Run `omarpn-cli --fresh` to start empty without reading or writing either file.
One-shot calculations, pipes, `--json` and `--keys` always run in isolation.


## Batch output and exit status

Arguments and pipes print the final top value by default. A [program display](interactive.md#program-display)
can replace it. Use `--full` for stored precision
or `--json` for a final display snapshot. A failed operation stops batch input
with exit status 1. In the prompt, the operands remain available for correction.

**Existing scripts** should add `--keys` to keep the original keypad and JSON
protocol. See [the command-line examples](../development/DEVELOPMENT.md) for details.

## Multiline editing

At the interactive prompt, press **Enter** inside an open program to
continue at `...>`. Nested programs work with
either `<< >>` or `« »`. Closing the outer program pushes a program object.
To store it immediately, include its quoted name and `sto` on the closing line.

```text
RPN> « → a b
...>   « a sq
...>     b sq + sqrt »
...> » 'hypotenuse' sto
RPN> 3 4 hypotenuse
X 1  5
```

In both the CLI and TUI, Enter also continues an open vector, matrix or
list. Finish the last row and close the outer bracket to submit the whole
array. For example, the following matrix has determinant −2.

```text
RPN> [[1 2]
...> [3 4]] det
X 1  -2
```

End any calculation line with a backslash (`\`) to keep writing. For
example, enter `3 square \` and then `4 square + sqrt` to get 5.

At the RPN prompt, type `'2+3` and press Enter to push 5. Paired quotes
as in `'2+3'` keep the expression as an object. Use a trailing backslash
to continue before submitting. Scripts still require paired quotes.
As with other RPN errors, earlier tokens on the line can still run. For
example, `3 'rate` pushes 3 before reporting the missing quote.

```text
RPN> '2 + \
...> 3' eval
X 1  5
```

While the continuation prompt is visible, enter a command on its own line.

| Command | Effect |
| --- | --- |
| `/show` | Review the lines entered so far. |
| `/back` | Remove the last line so you can replace it. Removing the first line returns to the main prompt. |
| `/cancel` | Discard the draft without changing the stack or history. |

Edit the current line as usual. Blank continuation lines are ignored.
The CLI joins completed lines with spaces and runs the command once.
Use **↑** to recall the whole command for editing. **Ctrl+D** on an empty
line exits without running the draft. Script files still use one command
line per submission.

---

[← Desktop calculator](desktop.md) · [Manual](README.md) · [CLI settings and sessions →](sessions.md)

## Ask a question

Use `/help /ask` for setup, a sample question and how to review the result.
Use `/help /llm` to see which commands work locally and which contact a
provider. Both help topics work offline.

The CLI prints `AI MAY MAKE MISTAKES - CHECK RESULTS` after you submit `/ask`.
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
is complete, type `/ask What is half of 42?` at
an idle interactive prompt. Keep typing on the same line after `/ask `.
Press Enter to submit or Esc to cancel. Question and RPN editors both use `?`.
Every `/ask` question, including conversion requests, uses the configured
solver. For a local conversion, enter `36_km/hr 1_m/s convert` directly.
Check the destination with `/llm status`. Loopback skips question approval.
Remote HTTP and HTTPS ask once per configuration and session by default. Review the
server URL, connection and models before answering `[y/N/always]?`. Enter alone
declines. Approval also covers [retrieval tests](models.md#provider-approvals).
Remote HTTP sends questions and any API key unencrypted. Provider logs and terminal scrollback can
contain your question. The CLI excludes it from history and saved sessions.
Scripts, batch arguments, pipes, JSON and keypad modes cannot send questions.

The [model tests](models.md#inspect-and-test-models) share a separate
diagnostic approval. Check the provider with `/llm status` first.
At a provider prompt, type `always` to save that approval. See
[provider approvals](models.md#provider-approvals) for certificate checks
and how to revoke each permission.

Use `/llm usage` to see [session requests and token totals by model](models.md#session-usage).
For [clarification](models.md#clarifying-a-question-or-correcting-rpn), edit
the prefilled question at the `?` prompt. Enter submits the whole revision.
The first edit shows `Round 1 of 4`. Each of up to four revisions restarts
classification, retrieval and solving.
The timeout pauses while you edit. If the RPN fails validation, the `?`
prompt lets you correct it locally. On a colour terminal, the line above
the prompt shows the current error or answer as you type. **Enter Check**
reports the error and keeps the draft. Once the expression leaves exactly
one result, **Enter Review** opens the review screen. With colours disabled,
press Enter to check the expression and see the error or review the answer.
Indexing can add more calls. Each call may incur a
charge. Escape, Ctrl+G, Ctrl+C or Ctrl+D cancels the interaction. Use
`/llm inspect on` before asking to inspect all calls together.

### Review and edit

For example, ask `/ask I drove 180 miles. What was my average speed in miles per hour?`
If prompted for elapsed time, add it to the question. A possible review
looks like this.

```text
Question: I drove 180 miles in 2 hours 30 minutes. What was my average speed in miles per hour?

RPN: 180_mi 2_hr 30_min + / 1_mph convert

Result unit: miles per hour (mph)

Answer: 72_mph

Check whether the calculation answers your question.

Enter Accept • E Edit RPN • Esc Discard
```

Check the quantities, units and formula against your question. OmaRPN evaluates the expression on
an empty stack. It cannot verify that the model chose the right formula or
unit. For example, a discount amount may be correct even when you asked for
the final price.

- Press **E** or **e** to edit the current RPN. Use the arrow keys or Ctrl+A and
  Ctrl+K to replace the line. Press Enter to review the result. A change
  removes the model's suggested unit. Invalid input stays in the
  editor for correction. Edits never go to the provider.
- Press **Enter** at review to accept in the default `session` mode. Only the final
  RPN enters history. The full-precision value goes onto the stack and into
  `/results`. Type `undo` to remove the push. Undo leaves history and results
  intact. If saving fails, the value is already on the stack. Use the normal
  session recovery prompts instead of submitting it again.
- Press **Esc** at review to discard. In `preview` mode you can edit and
  discard only. No stack, history or results changes occur.

Backspace does nothing during review. Press Enter to accept only after
the controls appear. The CLI flushes queued input and ignores bracketed
pastes. A terminal without paste framing cannot distinguish a single pasted
character from a typed key.
