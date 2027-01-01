# Interactive programs

[← Named RPN programs](programs.md) · [Manual](README.md) · [HP 48 User RPL files →](transfer.md)

[Program display](#program-display) · [Single keys and timing](#single-keys-and-timing)

`input` and `msgbox` pause a running program for a terminal response.
Try these at the prompt.

```text
"Move (1–9)?" "5" input
"X wins" msgbox
```

- `"prompt" "initial" input` consumes both strings. Edit the initial
  text or press Enter to accept it. The cursor starts at the end.
  The result is one string, including any leading and trailing spaces.
  Use `""` for a blank starting value.
- `"prompt" { options } input` takes a nonempty list in place of the
  initial string. Options can appear in any order. The default is a blank
  line with the cursor at the end in insert mode.
- `"message" msgbox` consumes one string, displays up to 75 characters
  in the terminal and waits for Enter. It returns no value.

| List option | Effect |
| --- | --- |
| `"text"` | Start with this editable text. Supply at most one string. |
| `n` | Start at character n, counting from 1. Negative positions overwrite instead of inserting. Zero moves to the end. |
| `{ row column }` | Start at a one-based row and column. A negative row selects overwrite. Column zero moves to the end of that row. |
| `rpn` | Request RPL objects or an RPN calculation. This is the default syntax for `v`. |
| `alg` | Request an algebraic expression. Also accepts RPL objects and programs for HP 48 compatibility. |
| `fun` | Request one functional expression with case-sensitive names and bracketed calls. |
| `α` or `alpha` | Request alpha lock. Letters are always available on a terminal keyboard. |
| `obj` | Return an unevaluated object instead of a string. Default to an RPN program when no notation is specified. |
| `v` | Check the selected syntax without executing the reply. On invalid syntax, edit the same text and try again. |

Give at most one cursor position. OmaRPN edits one logical line, counting
Unicode characters in rows of 22 for the two-number form. Positions past
the text move to its end. The flags are unquoted inside lists. You can
still use `obj`, `v`, `rpn`, `alg`, `fun` and `alpha` as variable names outside lists.

Choose at most one notation per prompt. Both terminal clients display
the requested notation next to the question. The surrounding
[`/mode` setting](cli.md#entry-modes) stays unchanged. Without `v` or `obj`,
the notation is a hint and the user can enter free text.

| At the RPN prompt | Type in response | Returned string |
| --- | --- | --- |
| `"Calculation?" { rpn v } input` | `3 4 +` | `"3 4 +"` |
| `"Formula?" { v alg } input` | `sqrt(25)` | `"sqrt(25)"` |
| `"Formula?" { fun v } input` | `Sqrt[25]` | `"Sqrt[25]"` |

For example, `{ fun v }` rejects `sqrt[25]` and lets you correct the case.
It accepts `Sqrt[-1]` because validation checks syntax only. The program
receives the original text, including spaces. It still needs to check
types and ranges before using the reply.

Try `"Move?" { "5" -1 v } input`. Press **9** and **Enter** to replace
the default and return `"9"`. The `v` flag checks syntax only. For example,
`1 0 /` is valid input and returns a string without performing division.
HP 48 export maps `alg`, `alpha` (or `α`) and `v` to `ALG`, `α` and `V`.
The `rpn`, `fun` and `obj` flags are OmaRPN extensions. HP 48 transfers reject
these flags. For portable RPN validation, use `{ v }`.

For example, this program draws a board, asks for a move and echoes it.
Press Enter after each line. Pressing Enter at the move prompt accepts 5.

```text
<< cllcd "1 2 3" 1 disp "4 5 6" 2 disp "7 8 9" 3 disp
"Move?" "5" input "You chose " swap + msgbox >> askMove sto
askMove
```

The CLI prints pending display lines before prompting, even without
`freeze`. Accepting input clears the program display. Responses are
literal text. A reply like `2 3 +` stays a string unless you explicitly
execute it with `str->`. Only execute trusted replies.

### Returning an object

Add `obj` anywhere in the options list to construct an object without
running it. Use `eval` when you want to execute a **trusted** reply.
For example, run `"Formula?" { fun v obj } input eval` and enter
`Sqrt[25]` to get 5.

| Options | Reply | Object returned by `input` | After `eval` |
| --- | --- | --- | --- |
| `{ rpn v obj }` | `3 4 +` | `<< 3 4 + >>` | `7` |
| `{ alg v obj }` | `sqrt(25)` | `'sqrt(25)'` | `5` |
| `{ fun v obj }` | `Sqrt[25]` | `fun'Sqrt[25]'` | `5` |

Object replies must match their notation. In particular, `alg obj`
requires one expression. You can include the delimiters shown above.
With `v`, a conversion failure reopens the reply for editing. Without
`v`, it reports an error and rolls back the operation. An RPN program
can contain commands with side effects. Validation does not authorize
execution or restrict those commands.

### Using a string reply in a program

Without `obj` the returned string carries no notation flag. A program chooses what to do
with it. These examples assume trusted input.

| Program body | Reply | Result |
| --- | --- | --- |
| `"Calculation?" { rpn v } input str->` | `3 4 +` | `7` |
| `"Formula?" { alg v } input str-> eval` | `'sqrt(25)'` | `5` |

In the second example, include both apostrophes in the reply. `str->`
reads the quoted algebraic object and `eval` evaluates it. An unquoted
infix expression or a FUN call can pass prompt validation, but `str->`
only reads RPN. Programs can store or display FUN replies as text.
The `v` flag does not make untrusted text safe to execute.

**Esc** or **Ctrl+G** cancels a prompt and rolls back the enclosing program, even
inside `iferr`. Undo and redo never repeat prompts. Replies stay out of
command history but can appear in saved stack values and results.

Prompts work at the CLI, in `/run` scripts, and with command-line
expressions or `--file` when both input and output are terminals.
Startup scripts may define interactive programs. Calling either prompt
during startup, in a pipe, with redirected input or output, or in
`--keys` or `--json` mode returns an error without reading a response.

## Program display

Use the seven-line display to show a message or draw a board. Try this at
the interactive prompt, pressing Enter after each line.

```text
<< cllcd
" X | O | X" 1 disp
"---+---+---" 2 disp
" O | X | O" 3 disp
"---+---+---" 4 disp
"   |   | X" 5 disp
7 freeze >> board sto
board
```

```text
 X | O | X
---+---+---
 O | X | O
---+---+---
   |   | X
```

| Command | Stack effect and display behavior |
| --- | --- |
| `object line disp` | Consume both values and replace one line. Strings lose their outer quotes. Other objects use display formatting. Lines below 1 select the top, above 7 the bottom. |
| `cllcd` | Blank all seven lines without dropping any stack values. |
| `mask freeze` | Consume the mask and keep selected areas visible when the program returns. Use `7 freeze` for the whole display. |

Use unitless integers for line and mask. Add 1 for status (lines 1–2), 2 for stack
(lines 3–7) and 4 for the menu (unused in the CLI). Zero restores normal
output. Masks outside 0–7 select all areas. Each line fits 22 Unicode
characters. Longer lines show the first 21 followed by an ellipsis.

On a terminal, programs that use `disp` get a seven-line panel at `wait`,
`input` and `msgbox`. Each turn redraws the panel in place. Try
`omarpn-cli --file docs/examples/echohunt.rpn` and press **0** to scan.
Earlier shell output stays above the panel. The border uses the CLI label
color and remains visible with `--no-color` or `NO_COLOR`.

The panel needs at least 27 columns and 10 rows. On a narrow or dumb
terminal, or when the window size is unknown, updates print as plain text
with a blank line between turns. If the window changes size or a prompt
wraps, the next update starts below the previous one.

Direct `disp` and `cllcd` automatically hold the display. Inside a program,
use `freeze` before returning to show the final frame. A frozen stack area
replaces normal result output. Explicit reports such as `stack` still work.
The next interactive submission starts with a fresh display. Redirected
output contains only the final display. Sessions and undo history store
calculator values only.

With display output, `--json` and `--keys` snapshots keep `rows` for the
calculator stack and add `freeze` for the mask and `lcd` for the seven lines
(blank for hidden areas, or an empty list when no text area is frozen).

## Single keys and timing

Try [Lunar Descent](../examples/lunar.rpn),
[Nine Fathom Watch](../examples/README.md#nine-fathom-watch),
[Echo Hunt](../examples/echohunt.rpn), [Fleet Command](../examples/fleet.rpn),
[Signal Lock](../examples/signallock.rpn),
[Rock Paper Scissors](../examples/rps.rpn),
[Tic-tac-toe](../examples/tictactoe.rpn) or [Blackjack](../examples/blackjack.rpn).
See the [example guide](../examples/README.md) for controls and replay.

```sh
build/omarpn-cli --file docs/examples/lunar.rpn
build/omarpn-cli --file docs/examples/watch.rpn
build/omarpn-cli --file docs/examples/echohunt.rpn
build/omarpn-cli --file docs/examples/fleet.rpn
build/omarpn-cli --file docs/examples/signallock.rpn
build/omarpn-cli --file docs/examples/rps.rpn
build/omarpn-cli --file docs/examples/tictactoe.rpn
build/omarpn-cli --file docs/examples/blackjack.rpn
```

| Command | Stack effect |
| --- | --- |
| `key` | Poll once. Push 0 when idle. With a key, push the HP row-column code followed by 1. |
| `0 wait` | Consume 0, wait for a key without Enter and return its HP row-column code with the keyboard plane after the decimal point. |
| `-1 wait` | Same as `0 wait`. The CLI has no HP menu area to redraw. |
| `seconds wait` | Consume a positive duration and pause for that many seconds. Fractional seconds work. |

For example, run `"Press 1" 1 disp 0 wait stack` and press **1**.
The report shows `82.1`. Polling the same key with `key` gives `82 1`,
with 1 at level 1. Use `wait` to avoid exhausting the program instruction
limit in a polling loop. A wait prints pending display lines before it pauses.

| Terminal key | HP position | Plane |
| --- | --- | --- |
| 1–3, 4–6, 7–9 | 82–84, 72–74, 62–64 | 1 |
| 0, decimal point, Space, + | 92, 93, 94, 95 | 1 |
| Enter, Backspace, /, *, − | 51, 55, 65, 75, 85 | 1 |
| A–F, G–L, M–R, S–X, Y–Z | 11–16, 21–26, 31–36, 41–46, 52–53 | 4 uppercase, 5 lowercase |

**Esc** or **Ctrl+G** cancels a key wait. Unmapped keys are ignored. With no terminal,
`key` returns 0 and a blocking key wait fails without consuming script input.
Timed waits work in ordinary CLI runs, including pipes. The CLI rounds delays
up to milliseconds, with a maximum of 2,147,483,647 ms. Startup scripts,
`--json` and `--keys` disable all waits and report no pending key.

---

[← Named RPN programs](programs.md) · [Manual](README.md) · [HP 48 User RPL files →](transfer.md)
