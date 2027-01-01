# Moving data between calculators

[← Settings and sessions](sessions.md) · [Manual](README.md) · [HP 48 files →](transfer.md)

Use `/export` and `/import` at the interactive CLI or TUI prompt. Both
clients read the same files. Press Tab to complete the type, a saved
object name on export, or a path. In the TUI you can also pause for
half a second to open the palette.

| What to move | Export | Import |
| --- | --- | --- |
| A calculator session | `/export session ~/work.omarpn` | `/import session travel ~/work.omarpn` |
| A variable, program or function | `/export object cube ~/cube.omarpn` | `/import object ~/cube.omarpn` |
| Matrix in X | `/export matrix ~/data.csv` | `/import matrix ~/data.csv` |
| Vector in X | `/export vector ~/row.tsv` | `/import vector ~/row.tsv` |
| Statistical observations | `/export stats ~/samples.tsv` | `/import stats ~/samples.tsv` |

The path occupies the rest of the line. Use absolute paths, relative
paths or `~/`. Leave spaces unquoted, as in `/export matrix ~/my data.csv`.
The parent directory must exist. Copy the resulting file to another
machine yourself if needed. These commands work on local files.

**Replacing a file requires confirmation.** Answer `y` or `yes` and press
Enter to approve. Enter alone declines. If the file changes or its directory
is replaced during confirmation, the export stops. Check the destination
before retrying. If a file changes during import, wait for the writer to
finish and retry. Exports use a private
temporary file in the same directory. Both commands reject directories,
special files and symbolic links at the final path. The file limit is
64 MiB. Transfers stay out of command history.

## Whole sessions

Run `/export session ~/work.omarpn` in the source calculator. On the
destination, choose an unused [session name](sessions.md#named-sessions).

```text
/import session travel ~/work.omarpn
/session use travel
```

The first line creates a separate saved session. The second switches
to it. Import never replaces an existing session or changes the default.
Start without `--fresh` to create a saved session. You can still export
the current calculator, import individual objects and work with tables
in fresh mode.

A session archive includes the stack, LAST X, registers, named objects,
observations, calculator modes, undo and redo steps, stored results and
retained command history. Version 2 archives include each command's entry
mode. Version 1 archives still import with unknown modes. Older clients
need an update to read version 2 archives. The destination's configured history and undo
limits apply when opening it. Preferences, startup scripts and locks stay
on the original machine.

**Review what you share.** Old commands, results and undo steps may contain
private data. Session and object files carry a format version and SHA-256
integrity check. They are unencrypted. Use files from trusted sources.
Importing a program stores it without running it.

## One named object

To share a program, define and export it in the source session.

```text
<< 3 ^ >> cube sto
/export object cube ~/cube.omarpn
```

In a different session, enter `/import object ~/cube.omarpn` followed by
`3 cube` to get 27. The original name must be free. A name collision
leaves the existing value intact. Import preserves the stored type and
precision and takes one calculator undo step. Export any other names a
definition depends on separately, or transfer the entire session.

## Numeric CSV and TSV

Use `.csv` for comma-separated fields or `.tsv` for tabs. Both formats
use one row per line, without headers. For example, save this as
`points.csv` in the current directory.

```csv
1,3
2,5
3,7
```

Use `/import matrix points.csv` to push a 3 × 2 matrix onto the stack.
Use `/import stats points.csv` to replace ΣDAT, then `mean` to get
`[2 5]`. Type `undo` immediately after a table import to reverse it.
Export leaves X and the observations untouched.

The same cell rules as the [Matrix Writer](matrices.md#tui-matrix-writer)
apply. Use a rectangular numeric block of at most 1,024 cells. A vector
requires one row. A one-row matrix stays a matrix. Use TSV for decimal
commas. Exact fractions such as `1/3` are preserved. Empty fields, ragged
rows and invalid numbers reject the whole import. Table files carry only
cells. Transfer a session to include the fit model and column selections.
