# CLI settings and sessions

[← Full-screen terminal calculator](tui.md) · [Manual](README.md) · [Fractions, units and precision →](numbers.md)

[Startup configuration](#startup-configuration) · [Configurable prompt](#configurable-prompt) · [Automatic startup script](#automatic-startup-script) · [Named sessions](#named-sessions) · [Calculation results](#calculation-results)

See [model settings](models.md) for local status, provider tests and the session or preview preference.

## Startup configuration

The interactive CLI and TUI read `$XDG_CONFIG_HOME/omarpn-cli/config` (normally
`~/.config/omarpn-cli/config`). The file is optional. Here are the built-in
defaults, with an example named session commented out:

```ini
# Display
color = auto
highlight = on
stack_depth = 10
precision = 10

# Interactive startup
entry_mode = rpn

# New sessions
angle = deg
base = dec
word_size = 64
# default_session = work

# History
history_size = 100
undo_size = 100
results_size = 100
```

Use one setting per line. A `#` starts a comment. Invalid settings produce a
warning with the file and line number. Other settings still apply.

- `color` accepts `auto`, `never` or `always`. The last enables colors even
  when `TERM` is unset. `--no-color`, `NO_COLOR` and `TERM=dumb` disable colors.
- `highlight` accepts `on` or `off`. Use `highlight = off` to keep colored
  prompts, results and errors while typing in plain text.
- `stack_depth` (1–100) sets how many levels appear automatically (default 10).
  With 17 levels, `⋮  7 more` appears above the top 10. Type `stack` to see
  every level or set `stack_depth = 100` to always show the full stack.
- `precision` (1–20) controls displayed
  significant digits. `--full` shows stored precision.
- `angle` (`deg`, `rad` or `grad`), `base` (`bin`, `oct`, `dec` or `hex`) and
  `word_size` (1–64 bits) apply to new sessions. Restored sessions keep
  their saved modes.
- `entry_mode` (`rpn`, `alg` or `fun`) sets the [entry mode](cli.md#entry-modes)
  at launch, including restored sessions and `--fresh`. For example,
  `/config set entry_mode alg` starts both clients in ALG next time.
  Use `/config unset entry_mode` to restore the RPN default on the next launch.
  Editing or reloading this setting leaves the current mode unchanged.
  The command-line option `--mode rpn|alg|fun` overrides this preference for
  one launch in either client. Startup scripts still use RPN.
- `default_session` selects a [named session](#named-sessions). An explicit
  `--session NAME` takes precedence. `--fresh` uses the configured defaults
  without loading or saving a session.
- `history_size` (1–10000) limits command lines. `undo_size` (1–255) limits
  undo and redo steps combined. `results_size` (1–255) limits saved results.
  Lower limits can discard older entries when the files are next saved.

Use `--no-config` to skip this file. Combine it with `--fresh` for an empty
calculator with built-in defaults. Batch expressions, pipes, `--file`,
`--json`, `--keys` and the desktop app ignore this file.

## Configuration commands

In the interactive CLI or TUI, `/config` summarizes overrides and
`/config list` shows every key. Use `/config get NAME`, `/config set NAME VALUE`
and `/config unset NAME` for individual preferences. `/config reset` asks
before clearing overrides. `/config reload` rereads the file without running
startup, `/config path` shows its location and `/config help` lists valid values.
Keep prompts on one line without a # character. `--no-config` disables file
access through these commands.

Display settings apply immediately. In addition to `precision`, choose
`notation` (auto, fixed, scientific, engineering), `places` (0–15),
`separator` (auto, comma, point) and `group` (off, on). These settings leave
stored precision unchanged. Angle, base and word size initialize new
sessions. Other settings take effect on the next launch.

## Configurable prompt

Add a `prompt` line to `~/.config/omarpn-cli/config` to choose what appears
before each command. Omit it to keep `RPN>` or `RPN[work]>` in RPN.
Use `{mode}` for the active label (`RPN`, `ALG` or `FUN`). With no
mode field, the CLI adds the ALG or FUN label to your custom prompt.
The default FUN prompt is `FUN>`. Use `{mode} {angle}>` to show `FUN RAD>`.

```ini
prompt = {session} [{angle} {base}] ({depth}) >
```

In an empty session named `work`, the prompt follows your calculations.

```text
work [DEG DEC] (0) > 3 4 +
X 1  7
work [DEG DEC] (1) > rad
X 1  7
work [RAD DEC] (1) >
```

| Field | Value |
| --- | --- |
| `{session}` | Active name, `(unnamed)` or `(fresh)` |
| `{angle}` | DEG, RAD or GRAD |
| `{base}` | BIN, OCT, DEC or HEX |
| `{depth}` | Total stack depth, even when `stack_depth` hides levels |
| `{word_size}` | Current word size in bits |

Mix fields with plain text or use a fixed prompt such as `prompt = >`.
The CLI adds a trailing space and applies your color settings. Braces
are reserved for fields. Unknown fields, control characters and empty
prompts trigger a warning and leave the previous setting in effect.

## Automatic startup script

To define variables at each interactive launch, save this example as
`~/.config/omarpn-cli/startup.rpn` (or `$XDG_CONFIG_HOME/omarpn-cli/startup.rpn`):

```text
# Standard gravity and speed of light
9.80665 gravity sto
299792458 light_speed sto
```

At the prompt, `gravity rcl` now pushes 9.80665. The file is optional and
uses the same [RPN script syntax](scripts.md#script-files) as `/run`. It works with or
without a `config` file.

The script runs before the first prompt, after settings and any saved
session have loaded, and when you create a session with `/session new`. It runs for every named session and for `--fresh`.
Changes persist with the session unless you use `--fresh`. A line such as
`2 *` would double the restored x on every launch. Use `sto` to define
variables without leaving extra values on the stack.

If any operation fails, the CLI reports the file and line, restores the
pre-script state and continues to the prompt. If initialization fails during
`/session new`, the CLI keeps the original session active and cancels creation. Startup lines stay out of
`/history` and `/results`. Reapplying definitions that leave the calculator
unchanged preserves undo and redo history.

Use `--no-startup` to skip only the script or `--no-config` to skip both
startup files. Batch commands, pipes, `--file`, `--keys`, `--json` and the
desktop calculator never run the startup script.

## Named sessions

Start or resume a named session from the shell. If a requested name or
configured default is missing, type `+` and Enter to create it, `-` for
the unnamed session, another name to open it, or `--fresh` to work in
memory. An empty response quits. A missing snapshot in an existing named
directory also requires explicit creation. Surviving history is retained.
Recovery leaves the configured default unchanged.

```sh
omarpn-cli --session work
omarpn-cli --session lab
omarpn-cli --list-sessions
omarpn-cli --list-sessions --json
```

The prompt shows the active name, for example `RPN[work]>`. Each name
has its own stack, registers, variables, statistics, modes, last operands,
undo/redo, saved results and command history. Type `/quit` and reopen the same
name to continue. Run `omarpn-cli --no-config` to open the original unnamed session even
when a default name is configured.

OmaRPN reads older sessions and upgrades them when it next saves a change.
Back up your sessions before upgrading if you plan to return to an older
release. Older releases may be unable to read the new format. The CLI and
TUI check the format version and SHA-256 digest before loading a new-format
session. If either check fails, they leave the file untouched. Use
`--fresh` to work without it. Command history remains plain text. A separate private
`history.modes` file records each entry's RPN, ALG or FUN notation.
Missing or mismatched metadata leaves the affected entries untyped.
Keep both files together when moving a session.

### Recovering unsaved work

If an active snapshot or history file disappears or changes unexpectedly,
OmaRPN keeps the calculator in memory and blocks switching. When you quit,
type one of the following responses and press Enter.

| Response | Effect |
| --- | --- |
| `+` | Retry after resolving a temporary problem such as a busy history lock. |
| A new session name | Save a full copy including pending commands, results and undo history. Open that name on the next launch. |
| `!` | Exit with a failure status and abandon pending changes. |

Saving a copy leaves the configured default alone. Snapshot and history
updates are atomic per file. If only history failed, retrying retains the
saved snapshot and merges pending commands once. A closed terminal cannot
show a recovery prompt. Keep it open until the save completes.

Session locks coordinate cooperating clients. Identity checks catch changed
paths between operations. They cannot guarantee protection against a process
with the same filesystem permissions racing the final replacement.

`--list-sessions` always prints `(unnamed)` first. It marks a configured
`default_session` with `(default)`. For example, with two saved names and
`work` configured as the default, the output is

```text
(unnamed)
lab
work (default)
```

Use `--list-sessions --json` in scripts. The first entry, `null`, represents
the unnamed session. A null `default_session` means no named default is set.

```json
{"default_session":"work","sessions":[null,"lab","work"]}
```

If the configured name has no saved directory, the listing marks it
`(default, not saved)` and JSON reports it only in `default_session`.
Listing never creates sessions or runs startup scripts. Add `--no-config`
to ignore the configured default.

Names are case-sensitive and contain 1–64 ASCII letters, digits, hyphens or
underscores. Start with a letter or digit. Named sessions live under
`$XDG_STATE_HOME/omarpn-cli/sessions/NAME/`. Use `--session` only at an
interactive terminal. You can combine it with `--full` or `--no-color`.
Use `--fresh` on its own for a temporary session.

### Managing sessions at the prompt

Use `/session` to inspect your current calculator, or `/session list` to
see the stack depth, number of named entries and last modification time of
each session. An asterisk marks the active session.

| Command | Action |
| --- | --- |
| `/session` | Show counts, history limits, undo and redo depths and active modes |
| `/session list` | List the unnamed and named sessions |
| `/session new NAME` | Create a session with configured defaults and switch to it |
| `/session use NAME` | Switch to an existing session |
| `/session use` | Return to the unnamed session |
| `/session -` | Switch back to the previous session |
| `/session copy NAME` | Copy calculator state without history, leaving the current session active |
| `/session copy NAME --full` | Also copy command history, results, undo and redo |
| `/session rename NAME` | Rename the current named session |
| `/session delete NAME` | Delete an inactive named session after confirmation |
| `/session help` | Show these commands. `/help /session` works too. |

For example, try a calculation in a copy and switch back to the original.

```text
RPN[work]> 42
X 1  42
RPN[work]> /session copy trial
Created session trial
RPN[work]> /session use trial
Switched to session trial
X 1  42
RPN[trial]> 2 *
X 1  84
RPN[trial]> /session -
Switched to session work
X 1  42
```

Both copy modes include the stack, last operands, registers, variables,
programs, functions, statistics and modes. Changes to a copy are independent.
New sessions run `startup.rpn` unless disabled. Copying and switching to
existing sessions skip it. The display settings stay the same across switches.

**Tab** completes `/session`, its subcommands, existing names for `use` and
`delete`, and `--full` after a copy name. Switching reloads arrow-key recall,
**Ctrl+R**, history expansion and completion names. Loaded command history
starts at 1. Session commands stay out of the command history, results and
undo/redo. With `--fresh`, only session details and help are available.

A failed switch leaves the current session active. Creation, copying and
renaming refuse existing names. Delete requires `y` or `yes`. Press Enter
to cancel. **Deletion cannot be undone.** If you rename or delete your
configured default, update `default_session` to avoid a recovery prompt
on the next launch.

See the [session management proposal](../proposals/SESSION_MANAGEMENT.md)
for locking, storage, failure handling and the three implementation phases.

## Calculation results

At the interactive prompt, use `/results` to list saved calculations,
`/results 10` for the ten most recent, or `/results sqrt` to search expressions
without regard to case. For example, in an empty session:

```text
RPN> 10 4 /
X 1  2.5
RPN> 49 sqrt
Y 2  2.5
X 1  7
RPN> /results
    1  10 4 /  →  2.5
    2  49 sqrt  →  7
RPN> clear
RPN> 2 result
X 1  7
```

`2 result` pushes a copy of saved result 2 in one undoable step. You can
continue calculating on the same line, as in `2 result 3 *`. The value keeps
its stored precision, fraction, units and word type. Recalling a random
number gives you the original draw. Running a command again with `!2`
uses command history and evaluates it again.

New terminal results store the expression’s entry mode independently of
command history. The [TUI Results browser](tui.md#history-and-results)
uses this mode when you press **→** to edit the expression. Older sessions
still load. Once you save results with entry modes, older versions of
OmaRPN cannot open that session.

By default the CLI keeps the last 100 results in its session file. Result numbers are
independent of `/history` and stay the same across restarts. Each successful
calculation line saves its final x. Entering a value also counts. Failed lines,
reports alone, stack rearrangements, `undo`, `redo` and standalone result
recalls add nothing. Clearing the stack leaves results available. Use
`--fresh` to keep results local to a single run.

---

[← Command-line calculator](cli.md) · [Manual](README.md) · [Fractions, units and precision →](numbers.md)
