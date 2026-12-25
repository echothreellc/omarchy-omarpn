# Script files

[← Variables, lists and strings](objects.md) · [Manual](README.md) · [Named RPN programs →](programs.md)

[Run a script at the calculator prompt](#run-a-script-at-the-calculator-prompt)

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

Scripts launched with `--file` start empty and share one stack across lines. Use the same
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
