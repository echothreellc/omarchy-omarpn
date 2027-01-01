# Named RPN programs

[← Script files](scripts.md) · [Manual](README.md) · [Interactive programs →](interactive.md)

[Local variables and parameters](#local-variables-and-parameters) · [Conditionals](#conditionals) · [Multiple branches](#multiple-branches) · [Handling errors](#handling-errors) · [Loops](#loops) · [Algebraic functions](#algebraic-functions)

Store a sequence of operations under a name and use it inline at the prompt:

```text
RPN> << 3 ^ >> 'cube' sto
RPN> 3 cube 4 square +
X 1  43
```

You can also write `« 3 ^ » 'cube' sto`. HP’s `«`, `»` and `→` are
interchangeable with `<<`, `>>` and `->`, including in scripts. Keep spaces
around these symbols. Use [multiline editing](cli.md#multiline-editing) at the
prompt. Script files can span multiple lines inside a program too.
The calculator displays program delimiters and local bindings as `<<`,
`>>` and `->` in `rcl`, `vars` and `/help cube`.

From a shell, quote the whole expression to protect the delimiters from redirection:

```sh
omarpn-cli '<< 3 ^ >> cube sto 3 cube 4 square +'
```

Programs use the current stack, modes and memory. Try `<< + 2 / >> avg sto`
followed by `10 20 avg` to get 15. A program can call another by name.
For example, `<< cube 2 * >> twiceCube sto` makes `3 twiceCube` return 54.
Calls look up the current definition at execution time. A bare name
evaluates its stored object. Numbers, strings and lists return their values,
programs run and expressions evaluate. A quoted name stays on the stack
until consumed. Use `rcl` to fetch an object without executing it.

```text
42 'score' sto
score 1 + 'score' sto
'score' eval
```

The last line returns 43. You can also evaluate an anonymous program with
`4 « dup * » eval` to get 16. Nested program objects stay unevaluated until
called, so `« « sq » 'power' sto 5 power » eval` returns 25.

| Command | Effect |
| --- | --- |
| `vars` | List programs and numeric variables together |
| `/help cube` | Show the definition without changing the stack |
| `cube rcl` | Push the program itself onto the stack |
| `3 cube rcl eval` | Execute the recalled program on 3 to get 27 |
| `cube rcl backup sto` | Copy the program to another name |
| `cube purg` | Delete the definition |

When x is a program, `eval` removes it and runs that copy on the remaining
stack. Redefining or deleting the original name after `rcl` leaves the
recalled copy intact. A failed `eval` restores the program and its inputs.
Undoing a successful `eval` also restores both. Nested calls share the same
execution limits as calls by name. For fractions, `eval` still converts to
decimal, so `1/8 eval` returns 0.125.

Programs share the naming rules and storage of [named variables](objects.md#named-variables).
Storing a number or program under an existing name replaces its previous value.
Names complete with **Tab**. Definitions persist per session. Use
[`startup.rpn`](sessions.md#automatic-startup-script) to define common programs on launch.
Script files can define and call programs too.

A successful call is one undo step. A failure restores the state immediately
before the call, including operands, registers, variables and modes. Earlier
operations on the same line remain in effect. A call can nest up to 32 levels
and execute up to 10,000 instructions before returning or accepting a key
through a blocking `0 wait` or `-1 wait`. Each such key starts a fresh
10,000-instruction allowance. Polling and timed delays do not reset it.
Each definition can contain
up to 10,000 tokens. Program bodies exclude reports,
interactive commands, `undo` and `redo`.

## Editing definitions in the TUI

Press **Alt+P** or choose **Programs** in Ctrl+O. Search by name or
function signature. The browser lists only definitions in the current
session. An equation stored under a second name shows the stored name
alongside the original signature.

| Where | Key | Action |
| --- | --- | --- |
| Browser | Enter | Read the selected source. Use arrows or Page Up and Page Down to scroll. |
| Browser | Tab, then N | Choose a new name and enter a complete program or function. |
| Browser | Tab, then C or R | Copy or rename the selected definition. Existing references stay unchanged. |
| Browser | Tab, then Delete | Confirm removal. |
| Viewer | R | Run the stored name on the live stack, just as at the prompt. |
| Viewer | E | Edit the definition in its own buffer. |
| Viewer or editor | Ctrl+R | Run a copy. Scroll the test stack and press Esc to return. |
| Editor | Enter or Tab | Start an indented line or insert two spaces. |
| Editor | Ctrl+_ | Undo a text edit. |
| Editor | Ctrl+O | Validate and save. The original survives a validation error. |
| Editor | Esc or Alt+S | Return to browsing or open Sessions. For a modified draft choose S to save, D to discard or Enter to cancel. |

For example, enter `3` at the prompt. Open Alt+P, press Tab then N and
name the program `cube`. Enter `<< 3 ^ >>` in the editor. Ctrl+R shows 27
on the test stack. Return with Esc. The live stack still holds 3. Save
with Ctrl+O, then use Esc and Enter to view the saved definition. Press R
to replace the live 3 with 27. Use `undo` at the prompt to reverse the run.

Use the full quoted declaration for an algebraic function, such as
`'diff(a,b)=a-b'` for `diff`. Omit `sto` and `define` in the editor. Use
Rename to change the declared name. Renaming an alias changes only the
storage name. A new name cannot overwrite a stored value.

Test runs use the current stack, memory, modes and definitions. They can
prompt for input. Closing the test stack discards the copy. Neither the
test nor its replies enter the live histories. Each change to a stored
definition takes one calculator undo step. Source indentation is rebuilt
on reopening. Unsaved drafts exist only while the editor is open.

With `--fresh`, saving updates the in-memory calculator for this launch.
**Save pending** means the live definition changed but persistence failed.
Retry with Ctrl+O or use [exit recovery](sessions.md#recovering-unsaved-work)
to save the workspace under another name.

## Debugging in the TUI

Enter `<< 3 ^ >> cube sto << cube 2 * >> twice sto 3` at the prompt.
Open Alt+P, select `twice` and press Enter. Ctrl+T starts a copy of the
calculator and pauses before `cube`. Press S to enter the call and O to
return. Press Tab to see 27 on the test stack. Esc returns to the source.
Press C to finish with 54. Close the result with Esc. The live stack still
holds 3. You can also start Ctrl+T from an unsaved draft.

| Key in paused source | Action |
| --- | --- |
| S or Enter | Execute one instruction, entering a nested call |
| N | Step over the current instruction and its calls |
| O | Run until the current call returns |
| C | Continue to a breakpoint, error or completion |
| ↑ or ↓, then B | Toggle a breakpoint on the selected line |
| Esc | Stop and discard the run |

Ctrl+B also toggles a breakpoint in the viewer or editor. A breakpoint
stops before the first executable instruction on that line, including
repeat visits in a loop. Lines without instructions cannot hold one.
Editing clears breakpoints. They last only while the source is open.
Breakpoints in nested definitions last for the current run.

Tab cycles through the test stack, locals, call frames, LCD and source.
Select a value with ↑ or ↓ and press Enter for exact details or array
cells. Inner scopes appear first. In the frame list, Enter shows the
caller's source. Enter again returns to the active instruction. Stepping
always advances the active call. Esc backs out of an inspection.

When an instruction fails, inspect the error before the call unwinds.
If the status shows `iferr`, press C to let the program handle the error.
Stopping the debugger bypasses error handlers. Normal execution and
recursion limits still apply. Closing the terminal discards the debug
copy and any unsaved draft.

## Local variables and parameters

Use `→` or `->` followed by parameter names and a delimited body. For example:

```text
RPN> « → a b « a square b square + sqrt » » 'hypot' sto
RPN> 3 4 hypot
X 1  5
```

Binding removes one value per name from the stack. The rightmost name
receives x, so here `a` is 3 and `b` is 4. Each use of a local name pushes
a copy of its value. For a subtraction example, define
`<< -> a b << a b - >> >> diff sto`. Then `10 4 diff` returns 6.

Use a binding anywhere in a program to name intermediate values. For
example, `<< square -> area << area 2 * >> >> doubleArea sto` squares
the input and binds the result to `area` for the inner block.

- Use distinct, unquoted names in each parameter list. The usual variable
  naming rules apply. Put spaces around `->`, `<<` and `>>`.
- Within a block, `a` and `'a' rcl` recall the local value. `7 'a' sto` updates
  that local value. `'a' purg` is invalid while `a` is local.
- An inner block can see outer locals and temporarily reuse their names.
  A called program has its own scopes. Locals disappear at the closing
  `>>`, leaving any same-named global variable or program intact.
- Up to 32 blocks can nest per program, counting locals, conditionals and loops. Missing operands or an error
  inside any block roll back the entire call.

## Conditionals

Use lowercase `if … then … else … end` inside a named program. For example,
this program returns the larger of two inputs:

```text
RPN> << -> a b << if a b > then a else b end >> >> larger sto
RPN> 9 3 larger
X 1  9
```

`then` removes the test value from the stack. Any nonzero unitless real
number selects the first branch. Zero selects the optional `else` branch.
Only the selected branch runs. If you omit `else`, a false test skips to
`end`. For example, `<< if enter 0 < then neg end >> positive sto` makes
a negative input positive and leaves other inputs unchanged.

Comparisons work both at the prompt and in programs. They compare y to x
and return 1 for true or 0 for false. For example, `1/2 0.5 ==` returns 1.

| Test | Operator | ASCII alternative |
| --- | --- | --- |
| Equal | `==` | |
| Unequal | `≠` | `!=` |
| Less or greater | `<`, `>` | |
| Less than or equal | `≤` | `<=` |
| Greater than or equal | `≥` | `>=` |

Use real numbers or quantities with the same unit. Convert different units
first and use `b2r` for binary words. Comparisons use stored values, including
exact rational fractions. In the shell, quote the whole expression to protect
`<` and `>` from redirection.

Use `same` to check whether two objects have the same type and stored
contents. It accepts any two stack objects and returns 1 for a match or 0
otherwise. It compares recalled programs by their stored definitions
without executing them. The lowercase command name `same` is reserved.

| Expression | Result | Reason |
| --- | --- | --- |
| `1/2 0.5 ==` | 1 | Equal numeric values |
| `1/2 0.5 same` | 0 | Fraction and decimal |
| `1/2 2/4 same` | 1 | Both fractions reduce to 1/2 |
| `#10d 10 same` | 0 | Binary word and real number |
| `1_m 100_cm same` | 0 | Different stored units |
| `cube rcl cube rcl same` | 1 | Identical program definitions |

The names `if`, `then`, `else` and `end` are reserved. Conditional blocks
can nest inside each other and local blocks. Close each block before
leaving the surrounding scope. The calculator rejects mismatched keywords
when storing the definition. An unhandled error rolls back the call.

## Multiple branches

Use `case … end` to test alternatives in order. Each branch has its own
`then … end`. The final `end` closes the whole structure.

```text
RPN> << case enter 0 < then drop -1 end enter 0 > then drop 1 end drop 0 end >> classify sto
RPN> -3 classify
X 1  -1
RPN> 0 classify
Y 2  -1
X 1  0
```

Each `then` pops a unitless real test value. Zero skips that branch. The first
nonzero result runs its branch and skips all remaining tests and actions.
If no test succeeds, the optional commands after the last branch run.
Here `drop 0` is the default. Use at least one branch and omit `else`.
The lowercase name `case` is reserved. Type `/help case` for a shorter example.

## Handling errors

Use `iferr … then … [else …] end` to recover from a failed command.
The commands after `iferr` run first. On error, execution jumps to `then`.
On success, it jumps to the optional `else` branch or continues after `end`.
Unlike `if`, `iferr` does not consume a test value.

```text
RPN> << iferr inv then drop 0 end >> safeInv sto
RPN> 0 safeInv
X 1  0
RPN> 4 safeInv
Y 2  0
X 1  0.25
```

When `inv` fails, its argument is still on the stack. The handler drops
that argument and pushes 0. Earlier successful commands keep their effects.
A call to another program counts as one command, so an unhandled error in
that program restores the state from just before the call.

An outer `iferr` can catch errors in either branch. Instruction and recursion
limits always stop the whole call. The lowercase name `iferr` is reserved.
Use `/help iferr` for a quick example.

## Loops

Use `first last start … next` to repeat a calculation without naming a
counter. This program doubles 1 three times.

```text
RPN> << 1 1 3 start 2 * next >> tripleDouble sto
RPN> tripleDouble
X 1  8
```

`start` takes the two bounds from the stack. After each pass, `next` adds 1
to the internal counter and repeats if it is still at or below the finish
value. The body runs once even when the start exceeds the finish.

Use `first last start … increment step` to choose the size and direction
of each step without naming the counter. This example doubles 1 at counter
values 5, 3 and 1.

```text
RPN> << 1 5 1 start 2 * -2 step >> powers sto
RPN> powers
X 1  8
```

The body runs at least once. As with `for … step`, each pass must leave
a nonzero, unitless increment on top of the stack for `step` to consume.

Use `first last for name … next` to count upward in a named program.
This example sums 1 through 5:

```text
RPN> << 0 1 5 for i i + next >> total sto
RPN> total
X 1  15
```

The first 0 is the running sum. `for` consumes the two bounds and binds
the start value to a local counter. The first `i` names the counter and
the second pushes its value for addition. `next` increases the counter
by 1 and repeats while the new value is at most the finish value.
As on the HP 48, the body runs **at least once**, even if the start is
greater than the finish. Bounds can be fractional, unitless real numbers.
The counter goes out of scope when the loop ends.

Use `first last for name … increment step` to choose the increment.
For example, sum the odd numbers from 5 down to 1.

```text
RPN> << 0 5 1 for i i + -2 step >> odds sto
RPN> odds
X 1  9
```

`step` pops a nonzero, unitless real increment after each pass. Positive
increments count up and negative increments count down. The loop includes
the finish value if the counter lands on it. The body always runs once.
You can use fractions or compute the increment each time. For example,
`1 8 for i i i step` leaves 1, 2, 4 and 8 on the stack.

Use `while … repeat … end` when the test should run before every iteration:

```text
RPN> << while enter 0 > repeat 1 - end >> down sto
RPN> 3 down
X 1  0
```

Here `enter` duplicates x so the comparison leaves the original number
available. `repeat` removes the test value. Zero skips the body and exits.
Any other unitless real value runs the body, then `end` returns to the test.

Use `do … until … end` to run the body at least once and test after each pass.

```text
RPN> << do 1 + until enter 3 >= end >> up sto
RPN> 0 up
X 1  3
RPN> 5 up
Y 2  3
X 1  6
```

Here `1 +` runs before the comparison, even when the input already exceeds 3.
The test after `until` must leave a unitless real number on top of the stack.
`end` removes that number, repeats on zero and exits on any nonzero value.

Loops can nest and use local variables and conditionals. Iterations and
nested calls share the 10,000-instruction limit. If the limit is reached,
a counter cannot advance at stored precision, or an operation fails,
the calculator restores the state from before the call. Use `/help start`, `/help for`,
`/help step`, `/help while` or `/help do` at the prompt. The lowercase names
`start`, `for`, `next`, `step`, `while`, `repeat`, `do` and `until` are reserved.

## Algebraic functions

Write an equation in single quotes and use `define` to store it. To call
the function, push the arguments from left to right and type its name.

```text
RPN> 'cube(x)=x^3' define
RPN> 3 cube
X 1  27
RPN> 'diff(a,b) = a - b' define
RPN> 10 3 diff
Y 2  27
X 1  7
```

A functional object uses a `fun` prefix directly before the opening quote.
For example, `fun'Sin[Pi / 2]' eval` returns 1 even in a degree session.
The object retains its syntax through storage, recall and session restore.
See [returning an object](interactive.md#returning-an-object) for creation
from a program prompt. This literal is an OmaRPN extension.

Use `eval` to calculate a quoted expression. The quotes keep the expression
on the stack until you evaluate it. You can include spaces inside the quotes
and nest calls to functions created with `define`.

```text
RPN> clear 'diff(cube(3), 2)' eval
X 1  25
```

From a shell, preserve the single quotes by wrapping the line in double quotes.

```sh
omarpn-cli "'hyp(a,b)=sqrt(a^2+b^2)' define 3 4 hyp"
omarpn-cli "'2+3*4' eval"
```

- Use decimal or scientific numbers, parentheses, unary signs, and
  `+`, `-`, `*`, `/`, `^`. Write multiplication explicitly as `2*x`.
  Powers associate right to left, so `2^3^2` gives 512 and `-2^2` gives -4.
- Constants are `pi`, `tau`, `phi` and `euler`. Functions include `sqrt`,
  `sq`, `square`, `inv`, `neg`, `sign`, `fact`, `ln`, `log`, `exp`, `ten`, the trig and
  hyperbolic functions and their inverses, `root(y,x)`, `logx(y,x)` and
  `mod(y,x)`. For [vectors](matrices.md#vector-calculations), use `abs(x)`, `dot(y,x)`
  and `cross(y,x)`. Matrices support `trn(x)` and `idn(x)`. Argument order follows the corresponding stack command.
- Parameters are local. Other names refer to stored values at call time.
  For example, `2 rate sto 'price(x)=x*rate' define 7 price` returns 14.
  Names follow the [variable rules](objects.md#named-variables). The command `define`
  is reserved. Defining an existing name replaces its value or program.
- Use `vars`, `/help cube`, `cube rcl` and `cube purg` to inspect, recall and
  delete functions. A recalled equation can run with `eval` using arguments
  already below it on the stack. Expressions and definitions persist per session.
- RPN programs can call algebraic functions and use local variables in
  quoted expressions, as in `<< -> x << 'x + 1' eval >> >> inc sto`.
  Inside an algebraic expression use mathematical functions and stored
  algebraic definitions. General stack programs run from RPN.
- Evaluation is numeric. Unknown names, wrong argument counts and math errors
  leave the stack as it was before the failing call or `eval`. Calls share
  the program recursion and instruction limits. One undo reverses a call.

---

[← Script files](scripts.md) · [Manual](README.md) · [Interactive programs →](interactive.md)
