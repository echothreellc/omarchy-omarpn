# Script files

[← Variables, lists and strings](objects.md) · [Manual](README.md) · [Named RPN programs →](programs.md)

[Pass arguments from the shell](#pass-arguments-from-the-shell) · [Run a script at the calculator prompt](#run-a-script-at-the-calculator-prompt)

Save the following as `triangle.rpn`:

```text
#!/usr/bin/env -S omarpn-cli -f
# Find the hypotenuse
3 square
4 square    # second side
+ sqrt
```

Run `omarpn-cli --file triangle.rpn` to print **5**. The short form is
`omarpn-cli -f triangle.rpn`. With `omarpn-cli` on your PATH, the optional
first line also lets you run `chmod +x triangle.rpn` and then `./triangle.rpn`.

Scripts launched with `--file` without arguments start empty and share one stack across lines. Use the same
RPN expressions as at the prompt, without shell quoting. Blank lines are
ignored. A standalone `#` starts a comment through the end of the line.
Word literals such as `#FFh` remain valid. A program definition can span
multiple lines between `<<` and `>>` (or `«` and `»`). Put the name and
`sto` on the line with the closing delimiter. Errors in the definition
refer to its first line.

Only the final x is printed by default. End with `stack`, `regs`, `vars` or
`status` for a report. Use `--full` for stored precision or `--json` for a
single final snapshot. The first failed operation stops execution with exit
status 1 and a filename and line number on standard error. Running with
`--file` leaves saved sessions and history untouched.

## Pass arguments from the shell

Use `omarpn-cli -f PATH [--] [LITERAL ...]` or `--file` to push values before
the first line runs. Arguments go on the stack from left to right. With
two arguments, the first becomes Y and the second becomes X.

The [hypotenuse example](../examples/hypot.rpn) contains
`square swap square + sqrt`. Run it from the repository root.

```sh
omarpn-cli -f docs/examples/hypot.rpn 3 4      # 5
omarpn-cli --file docs/examples/hypot.rpn 5 12 # 13
```

With `omarpn-cli` on your PATH, run `./docs/examples/hypot.rpn 3 4` directly from the repository root.
Use one calculator literal per shell argument. Quote values with spaces
or shell metacharacters, for example `'[1 2 3]'`, `'(3,4)'`, `'#FFh'` or
`'"hello world"'`. The inner double quotes identify a calculator string.
Fractions such as `1/3` and quantities such as `5_m` retain their types.

Options can follow the script path. For example, `omarpn-cli -f script.rpn -v`
prints the version and exits before opening the script. Use `--` after the
path to end option processing. Each following argument must still be a
calculator literal. To pass the text `-v`, use `omarpn-cli -f script.rpn -- '"-v"'`.
Prefix a filename that looks like an option with `./`.

Commands and expressions such as `'1 2 +'` are rejected. Put calculations
in the script. An invalid literal or a 101st value stops the launch with
exit status 1 and the argument number on standard error. With `--json`,
the snapshot shows the values accepted before the error.

## Run a script at the calculator prompt

Use `/run PATH` to run a file on the current stack. For example, if
`double.rpn` contains `2 *`, try:

```text
omarpn> 21
X 1  21
omarpn> /run double.rpn
X 1  42
```

Relative paths start in the directory where you launched the CLI. You can
use `~/` or an absolute path. The rest of the line is the path, so enter
spaces without quotes. Only RPN expressions and reports run inside the file.
Shell commands and interactive commands such as `/run` and `/quit` are unavailable.

Successful runs use the current session’s variables, registers and modes.
Each operation keeps its usual undo step. Command history records the
`/run` invocation and `/results` records calculation lines. If the script
fails, the prompt reports the error and restores the calculator, undo/redo
and results to their state before the run.

---

[← Variables, lists and strings](objects.md) · [Manual](README.md) · [Named RPN programs →](programs.md)
