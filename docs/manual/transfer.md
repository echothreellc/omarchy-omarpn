# HP 48 User RPL files

[← Interactive programs](interactive.md) · [Manual](README.md)

[Command spellings](#command-spellings) · [Transfer limits](#transfer-limits)

For native session archives, named objects and CSV or TSV files, see [Moving data between calculators](terminal-transfer.md).

The CLI can translate a portable subset of User RPL without executing it.
Use lowercase commands in OmaRPN and the HP spellings in calculator files.
Both translation commands read one file and write to standard output. Run
these commands from the repository root after `bin/build`.

```sh
build/omarpn-cli --export-hp48 docs/examples/fleet.rpn > build/fleet.asc
build/omarpn-cli --import-hp48 build/fleet.asc > build/fleet-import.rpn
```

Export produces one HP 48 ASCII transfer object with the
`%%HP: T(3)A(D)F(.);` header and decimal character escapes. Use ASCII
transfer mode. A single program stays a program. A script becomes an outer
program that creates its named definitions and runs the script when evaluated.
The games store helper programs in the current calculator directory, so use
a fresh directory to avoid overwriting existing names.

Import reads that transfer format or a UTF-8 program with HP commands.
It writes an unevaluated program to stdout. Inspect the result before using
`eval` on trusted code. Neither translation opens a calculator session.
To play the imported copy of Fleet Command in your terminal, run

```sh
build/omarpn-cli "$(cat build/fleet-import.rpn)" eval
```

## Command spellings

The two OmaRPN columns below produce the same exported commands. The
HP column shows the characters after decoding the ASCII transfer escapes.

| OmaRPN | ASCII alternative or alias | HP 48 |
| --- | --- | --- |
| `«` and `»` | `<<` and `>>` | `«` and `»` |
| `→` | `->` | `→` |
| `r→c` and `c→r` | `r->c` and `c->r` | `R→C` and `C→R` |
| `→str` and `str→` | `->str` and `str->` | `→STR` and `STR→` |
| `→list` and `list→` | `->list` and `list->` | `→LIST` and `LIST→` |
| `→row` and `row→` | `->row` and `row->` | `→ROW` and `ROW→` |
| `→col` and `col→` | `->col` and `col->` | `→COL` and `COL→` |
| `≠`, `≤`, `≥` | `!=`, `<=`, `>=` | `≠`, `≤`, `≥` |
| `dup` | `enter` | `DUP` |
| `rand` | `random` | `RAND` |
| `sq` | `square` | `SQ` |

Most other supported commands change case only. The exporter also maps
`sqrt` to `√`, `pi` to `π` and `purg` to `PURGE`. It strips script comments
and the shebang. Import normalizes spacing between tokens and uses the
first column above. For instance, `<< -> n << n square >> >>` comes back
as `« → n « n sq » »`.

## Transfer limits

For [interactive prompts](interactive.md), use `{ v }` for RPL validation.
HP 48 transfers support `alg`, `alpha` (or `α`) and `v`. Functional literals are native to OmaRPN.
The `fun`, `rpn` and `obj` prompt flags have no HP 48 equivalent and are rejected in lists.

The translator supports the examples' arithmetic, stack, lists, strings,
real decimal vectors and matrices on one line, array commands, control flow, name operations and display commands. Use spaces between
tokens and ASCII letters and digits in names, starting with a letter.
It preserves name case and string contents. Use quoted targets for `sto`,
`rcl` and `purg`. Avoid names that match HP commands. For example, `POS`
is a valid OmaRPN variable but conflicts with the HP command, so export
rejects it. Use a name such as `cursorPos` instead.

Use `rect`, `abs`, `arg` and `sign` in portable programs. The OmaRPN display
command `polar` is unavailable in HP transfers.

Unsupported objects include units, exact fraction
literals, quoted algebraic expressions and strings with embedded escapes.
Binary objects, serial communication and arbitrary HP libraries are outside
the translator's scope. Names can refer to external definitions, so a
successful conversion alone cannot guarantee that a program will run.

---

[← Interactive programs](interactive.md) · [Manual](README.md)
