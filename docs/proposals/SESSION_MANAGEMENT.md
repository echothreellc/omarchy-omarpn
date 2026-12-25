# Managing OmaRPN sessions from the calculator prompt

**Design proposal · Implemented in the development branch.** See the
[roadmap](../../ROADMAP.md#v070) and
[CLI reference](../manual/sessions.md#managing-sessions-at-the-prompt).

The behavior below describes the existing clients. The proposed
[Phase 5 validation and recovery rules](TERMINAL_PREFERENCES.md#session-validation-and-recovery)
change how missing sessions are handled at launch. They require an explicit
decision before recreating a missing default or initializing an incomplete
workspace. Rename and delete still leave the configuration unchanged.

A session is an independent calculator workspace. A user can keep a work
calculation open, try an alternative in a copy, and go back to the original
without restarting the CLI. The shell options `--session NAME` and
`--list-sessions` continue to work. The desktop calculator has separate state.

## Example workflow

Start with `omarpn-cli --session mortgage` in a terminal. Assume a new
session with no startup script.

```text
omarpn[mortgage]> 250000
X 1  250000
omarpn[mortgage]> /session copy alternative
Created session alternative
omarpn[mortgage]> /session use alternative
Switched to session alternative
X 1  250000
omarpn[alternative]> 20000 -
X 1  230000
omarpn[alternative]> /session -
Switched to session mortgage
X 1  250000
```

A second `/session -` returns to the alternative with 230000 on the stack.
Copying alone leaves the source active.

## Phase 1 — Inspection, creation, switching and locking

| Command | Behavior |
| --- | --- |
| `/session` | Show details of the active calculator. |
| `/session list` | List the unnamed session and all named sessions. Mark the active row with `*`. |
| `/session new NAME` | Create an independent calculator with configured defaults, run initialization and switch to it. |
| `/session use NAME` | Resume an existing session. A misspelling cannot create a new one. |
| `/session use` | Return to the original unnamed session even if a default name is configured. |
| `/session -` | Exchange the current and previous sessions. The previous name lasts for this CLI process. |

Session names are case-sensitive. Use 1–64 ASCII letters, digits, underscores
or hyphens, starting with a letter or digit. The unnamed session has no name
and uses the prompt `omarpn>`. Opening `--session NAME` from the shell still
creates a missing name.

### What travels with a session

| State | Switch or resume | `copy` | `copy NAME --full` |
| --- | --- | --- | --- |
| Stack, fractions, units and binary words | Restore | Copy | Copy |
| Registers A–F and named variables | Restore | Copy | Copy |
| RPN programs and algebraic functions | Restore | Copy | Copy |
| Statistical observations | Restore | Copy | Copy |
| Angle mode, number base and word size | Restore | Copy | Copy |
| LAST X and LASTARG | Restore | Copy | Copy |
| Command history | Restore | Empty | Copy |
| Searchable calculation results | Restore | Empty | Copy |
| Undo and redo | Restore | Empty | Copy |

Display precision, stack display depth, terminal colors and configured
history limits apply across sessions. Each session has its own contents.
Configuration and `startup.rpn` remain shared files.

### Information and listing

The detail view reports stack depth, variables, programs, functions,
observations, command history and result counts with limits, undo and redo
depths, angle mode, base and word size. The list is a compact overview.

```text
  Session      Stack depth  Variables  Last modified
  (unnamed)              0          0  -
  alternative            1          0  2026-12-24 09:15
* mortgage               1          0  2026-12-24 09:14
```

The list counts all named entries in the Variables column, including programs
and functions. The detail view separates those three counts. Times use the
local clock and the more recent of the calculator and history files. A new
named session can fall back to its directory timestamp. An unavailable
snapshot is marked in the list. Listing never runs startup code or changes
another calculator. Shell `--list-sessions` shows `(unnamed)` first and marks the configured
name with `(default)` or `(default, not saved)` if its directory is absent.
The interactive asterisk identifies the active session, which can differ
from the configured default. For scripts, `--list-sessions --json` returns
a `sessions` array starting with `null` for the unnamed calculator, followed
by saved names. The separate `default_session` field is the configured name
or `null`. With `--no-config` it is always `null`.

### Opening and switching

1. Acquire the destination lock while keeping the current session locked.
2. Save pending calculator changes and command history. If saving fails,
   report the failure and keep the current session open.
3. Prepare a separate calculator. For an existing session, validate the saved
   state and load bounded history. For a new session, apply configuration
   defaults and run the optional startup script. A failed initialization
   cancels `new` before the session is published.
4. Install the prepared state, change the active and previous names, and
   release the old lock. Replace the line editor history, refresh completion
   names and show the destination stack and prompt.

Switching to an existing session never repeats `startup.rpn`. Starting a
new CLI process still runs it once after loading the initial session.
`--no-startup` and `--no-config` apply for the process lifetime. A startup
failure at launch restores the pre-script state and leaves a usable prompt.

History numbers restart at 1 when a file is loaded, including on a switch.
Arrow keys, Ctrl+R and history expansion then use only the loaded commands.
Within each loaded history, numbering advances as old entries fall off.
Session commands stay out of command history, results and calculator undo.
Undo cannot switch sessions or reverse a filesystem operation.

### Storage and concurrency

Use the existing CLI state directory under `$XDG_STATE_HOME/omarpn-cli`,
falling back to `~/.local/state/omarpn-cli`. The original calculator uses
`session` and `history` there. Named calculators use the same filenames under
`sessions/NAME/`. State and history files are written privately with mode
0600 and replaced atomically per file.

Each persistent calculator, including the unnamed one, has an exclusive
`QLockFile` in the parent state directory. Lock filenames stay outside the
directories that move. Acquire locks without waiting and use process liveness
for stale lock recovery. Opening, switching to or deleting a busy session
fails immediately. Two terminals can use different sessions. Older clients
without session locking should be closed before managing their files.

`--fresh` keeps the calculator in memory. It allows information and help
only. Session commands are interactive shell operations and cannot run inside
calculator programs, scripts, piped calculations or JSON requests.

## Phase 2 — Copying, renaming and deleting

| Command | Behavior |
| --- | --- |
| `/session copy NAME` | Snapshot the current calculator state with empty histories. |
| `/session copy NAME --full` | Also include the current command history, saved results, undo and redo. |
| `/session rename NAME` | Move the active named session and update its prompt. Preserve history and all state. |
| `/session delete NAME` | Ask for confirmation before deleting an inactive named session. |

Creation, copying and renaming reject existing destinations. Write a copy
in a temporary directory and publish it by renaming the directory when all
writes succeed. A copy has no continuing link to the source. Renaming holds
both name locks during the move. The unnamed calculator can be copied but
cannot be renamed or deleted.

```text
omarpn[mortgage]> /session delete alternative
Delete session 'alternative' and all its history? [y/N] y
Deleted session alternative
```

Only `y` or `yes`, ignoring case, confirms. Enter or EOF cancels. Refuse
deletion of the current session, locked sessions, symbolic links and
directories with unexpected files. Delete only the calculator and history
files and the empty directory. A deleted previous session clears the shortcut.
When renaming or deleting the configured default, warn that the old name
will be recreated on a later launch unless the user updates `default_session`.
Leave the configuration file unchanged.

## Phase 3 — Completion, help and presentation

- Complete `/ses` to `/session`, then offer subcommands. For example,
  `/session re` completes to `/session rename`.
- Complete existing names after `use` and `delete`. Offer `--full` after a
  copy destination. Refresh candidates from disk for each completion.
- Show the same command reference with `/session help`, `/help /session`
  and `omarpn-cli help /session`.
- Align list columns, highlight the current session with a plain asterisk
  and preserve the existing prompt color and accessibility settings.

## Verification

Exercise real pseudo-terminals with isolated state and configuration
directories. Verify prompt changes, switching back, command recall, result
and undo isolation, copies with and without history, private permissions,
startup behavior, completion, rename collisions and deletion confirmation.
Hold a second terminal open to check lock contention and recovery after exit.
Try invalid names, corrupt snapshots and symbolic links, then verify the
original session still works. Run the CLI, headless and desktop suites and
the shared engine coverage checks.
