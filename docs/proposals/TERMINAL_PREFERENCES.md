# Terminal preferences, history and sessions

**Proposed for [TUI Phase 5](TUI.md#phase-5-milestones).** The CLI and TUI
already share [startup configuration](../manual/sessions.md#startup-configuration)
and [session management](SESSION_MANAGEMENT.md). This proposal adds interactive
`/config` commands to both clients and connects the TUI browsers to the same
services. The desktop profile remains independent.

## One configuration service

Keep a registry in the shared terminal library. Each setting defines its
built-in default, accepted values, validation, display name, help text and
when changes apply. Use it for file parsing, interactive commands, completion
and F12. Keep filesystem access outside the calculator core. Separate
inspection from permission to write so a future frontend can expose a
read-only subset.

Distinguish the **built-in default**, **saved preference** and **live
value**. For example, a restored session can be in RAD while the configured
angle for new sessions is DEG. Show both values and say when a change
requires a new session or restart.

| Settings | Accepted values | Effect |
| --- | --- | --- |
| `angle`, `base`, `word_size` | `deg/rad/grad`, `bin/oct/dec/hex`, 1–64 | Initialize new sessions. Preserve restored and current modes. |
| `default_session` | Valid session name | Select on a subsequent launch. Unset for the unnamed session. Respect explicit `--session` and `--fresh`. |
| `precision` | 1–20 significant digits | Apply immediately in automatic notation. Preserve stored digits. |
| `notation`, `places` (new) | Proposed `auto/fixed/scientific/engineering`, 0–15 decimal places | Apply immediately. Use places for nonautomatic formats. |
| `separator`, `group` (new) | Proposed `auto/comma/point`, `on/off` | Apply immediately to displayed numbers. Preserve machine output and input syntax. |
| `history_size`, `undo_size`, `results_size` | 1–10000, 1–255, 1–255 | Apply on next launch. Warn that lower limits can discard older entries on save. |
| `stack_depth`, `prompt` | 1–100, existing [prompt syntax](../manual/sessions.md#configurable-prompt) | CLI presentation. Keep the TUI responsive to tile size. |
| `color`, `highlight` | `auto/never/always`, `on/off` | Terminal presentation. Respect command-line and environment overrides. |

For operational settings, announce deferred changes explicitly. Reloading
configuration must never switch sessions, rerun startup scripts or truncate
the current undo stack. Keep temporary changes available on F12's Calculator
tab. Persistent changes go through Preferences or an explicit command.

## Interactive commands

| Command | Behavior |
| --- | --- |
| `/config` | Summarize current configuration and pending changes. |
| `/config list` | List all supported keys and their values. |
| `/config get NAME` | Show the saved value, built-in default, effective value and scope. |
| `/config set NAME VALUE` | Validate and persist one value. Preserve spaces in a prompt. |
| `/config unset NAME` | Remove the override and restore the built-in default for that scope. |
| `/config reset` | Confirm before removing all recognized overrides. Preserve unrelated content. |
| `/config reload` | Reread the file, report invalid settings and refresh applicable preferences. |
| `/config path` | Show the resolved configuration file location. |
| `/config help` | Explain commands, keys, ranges and when changes apply. |

For example, these commands change display precision, set defaults for new
calculators, raise the command history limit and select a startup session.

```text
/config set precision 16
/config set angle rad
/config set word_size 32
/config set history_size 500
/config set default_session engineering
/config get default_session
/config unset default_session
```

Offer subcommands, valid setting names, enumerated values and saved names
for `default_session` in CLI Tab completion and the TUI's delayed palette.
Rank exact matches, prefixes and then substrings case-insensitively. Insert
canonical spelling. Display contextual descriptions and valid ranges.
Completing a suggestion must never perform a write. Include `/help /config`
and update live highlighting while preserving raw command history.

## Safe persistence

Keep the existing human-readable, unversioned
`$XDG_CONFIG_HOME/omarpn-cli/config` file. Never edit `startup.rpn`.
Reading defaults should work without creating a file.

1. Validate the request before writing. Reject values that cannot round-trip
   through the line-oriented parser, including embedded newlines or comment
   delimiters that would silently truncate a prompt.
2. Lock the configuration independently of session locks. Reread the latest
   file under the lock and merge only the requested edits. Preserve comments,
   whitespace, unrelated settings and unknown keys. Respect the existing
   last-valid-assignment rule. Unsetting a key must remove all its overrides.
3. Check for intervening external edits before atomic replacement. Abort and
   report a conflict if the source changed. Do not claim that an advisory
   lock coordinates editors that ignore it.
4. Apply live changes only after a successful save. On validation, lock or
   write failure, preserve the prior settings and calculator state.

Keep these commands interactive. Batch, JSON, keypad and RPN execution
cannot write preferences. Under `--no-config`, neither read nor change the
file. Keep `--fresh` independent of saved calculator sessions while honoring
normal configuration loading. Disable saved-session management in that mode.

## TUI browsers

**F12 Settings** gains Calculator and Preferences tabs. Calculator retains
Phase 4's live modes and temporary display controls. Preferences shows saved
overrides, default values and change timing. Enter edits a setting, Esc
cancels, and a distinct restore-default action unsets one override. Expose
the same validation and errors as `/config`.

**History and Results** share a tabbed browser. Proposed shortcuts are
Alt+H and Alt+R, with Ctrl+O equivalents. Keep Ctrl+R for reverse command
search and Ctrl+P/N for draft history. Filter without renumbering entries.
Esc restores the draft, selection and cursor. Enter loads a command for
editing or recalls a result at stored precision. Offer inspection and copying
of values and expressions, including structured arrays. Make re-execution
explicit because time, random values and variable bindings can change.

**Alt+S Sessions** shows active, default, unnamed and locked indicators
independently. Preview X, stack depth, registers, variable and program counts
and history sizes without running startup scripts. Validate the saved format
and integrity before previewing. Recheck locks at switch time. Resolve a
pending draft before switching and keep the workspace intact on failure.

Reuse `/session` semantics for new, switch, previous, copy, full copy, rename
and confirmed deletion. **Set as default** calls the same service as
`/config set default_session NAME`. Choosing the unnamed session clears the
override. Update the default marker without switching calculators. Rename
and delete continue to warn about a configured default and leave the file
alone unless the user explicitly changes it.

## Session validation and recovery

**Proposed change for 5G–5I.** Today, opening a missing name at launch can
create its directory, and a missing snapshot can load as an empty calculator.
Phase 5 must avoid silently discarding, overwriting or recreating data when
its condition is uncertain. Apply these rules in the shared terminal session
service so typed commands, configuration, completion and the TUI agree.

### 5G — Validate names and inspect safely

- Accept a session name only if it matches `[A-Za-z0-9][A-Za-z0-9_-]{0,63}`
  in full. Preserve case. Represent the unnamed session separately. Reject
  absolute and relative paths, separators, dot components, traversal, control
  characters and embedded NULs before building any path, including lock paths.
- Accept only an absolute `XDG_STATE_HOME`, otherwise use the standard home
  fallback. Confine operations to the [session storage layout](SESSION_MANAGEMENT.md#storage-and-concurrency).
  Check the application state directory, sessions directory, individual
  directories and files, including the unnamed session. Reject symbolic
  links, dangling links, unexpected file types and nonregular data files.
- Inspect without creating directories, running startup scripts or writing
  snapshots. Distinguish missing, incomplete, inaccessible, busy, damaged
  and unsupported sessions. A permission error must never imply absence.
  Validate the format, SHA-256 digest where present and decoded contents
  before displaying values. Keep supported legacy sessions readable.
- Treat a listing as a snapshot. If an entry disappears or changes during
  browsing, refresh the list, discard stale details and explain what happened.
  Keep selection tied to the session name so a neighboring row cannot become
  the target of an action intended for the missing session.

### 5H — Recover explicitly

| Condition | Required behavior |
| --- | --- |
| First use or explicit creation | Allow normal first use of the unnamed calculator and explicit creation through `/session new`. Keep creation separate from resume. |
| Missing name supplied with `--session` | Offer explicit creation if absent. A missing directory alone cannot distinguish first use from external deletion. |
| Invalid configured default | Warn and fall back to the unnamed calculator if safe. Ignore the invalid name before constructing paths. Leave configuration unchanged. |
| Previously configured default is missing | Explain the missing name and offer the recovery choices below. Never silently recreate it. |
| Missing target of switch or previous | Report unavailability, refresh names and keep the original workspace active. |
| Directory exists but snapshot is missing | Mark incomplete unless known to be a new unsaved workspace. Preserve remaining files and require an explicit decision before initialization. |
| Valid snapshot but no history | Load with empty command history. Warn if history was expected. Empty histories are normal for new sessions and state-only copies. |
| Snapshot is corrupt or from a newer format | Explain the failure, preserve the original files and offer another session or fresh mode. Do not autosave over the snapshot. |
| Active files or directory disappear or are replaced | Suspend automatic writes to the affected target. Keep live state and pending history. Offer retry, saving to a new name or explicit recovery after revalidation. |
| Lock contention, permission changes or disk full | Identify the failed operation, retain unsaved changes and preserve the previous version of any file whose replacement failed. Allow retry. |

For a missing configured default, offer **Open unnamed**, **Choose another
session**, **Recreate NAME**, **Start fresh** and **Quit** in both terminal
clients. Require an affirmative choice to recreate. Cancel or EOF must
never create or replace data. Recovery does not change the preferred
startup session. Use **Set as default** or `/config` for that separately.
If the user renames or deletes the default, warn that a later launch will
offer recovery. A session created by another process while the prompt is
open must never be overwritten.

### 5I — Revalidate at the operation boundary

- Recheck identity, containment, permissions and file types immediately
  before each operation, including after confirmation. Use directory-relative
  operations with no-follow semantics where needed to prevent a path swap
  between validation and use. Fail safely if the target cannot be verified.
- Reacquire or verify locks for the operation. Hold the original workspace
  lock while preparing a switch. Check the destination under its own lock.
  Never rely on a preview's busy indicator. Keep stale-lock recovery based
  on process liveness. Hold both name locks for rename.
- Preserve draft, cursor, stack, memory, modes, results, command history,
  undo/redo and active and previous session names on failed or canceled
  switches. Resolve draft changes before switching. Block switching if
  pending saves fail. Never discard unsaved work on a failed exit save
  without explicit confirmation while the terminal remains interactive.
- Use private files (0600) and atomic replacement per file. Report partial
  success if only one of state and history was saved. Retry without duplicating
  commands. Publish new copies only when complete. Reject existing destinations.
  Confirm deletion under lock, recheck directory contents and identity, and
  refuse active, unnamed, locked or unexpected targets. Never delete recursively.
- Keep `--fresh` isolated from saved session files. Respect `--no-config`
  and `--no-startup` throughout recovery. Listing, completion and machine
  output must remain noninteractive and free of recovery prompts.

## Verification

Use isolated configuration and state directories. Exercise both clients
against the same files. Include concurrent writers, external edits, duplicate
keys, missing and malformed files, canceled resets, failed writes, startup
overrides and `--no-config`. Verify that a preference saved in one client
appears in the other and that a restored session keeps its own modes.

Test narrow layouts, localized labels, search ranking, draft restoration,
full-precision recall, locked and corrupt sessions, canceled switches and
both copy modes. Set a default in the TUI, reopen in the CLI, clear it there
and verify that the next ordinary launch uses the unnamed session.

### Session failure tests

Run the following against temporary state directories in both clients.
Check file contents and live state after each failure, then verify retry
or cancellation and reopening from the other client.

- Exercise invalid names through startup arguments, configuration and
  interactive actions. Include `../work`, `./work`, absolute paths, both
  separator styles, overlong names and a relative state root. Keep a sentinel
  outside session storage and verify it remains untouched.
- Remove a default between launches. Exercise every recovery choice, EOF,
  first use, missing snapshots, missing history and valid state-only copies.
- Remove or replace a directory, snapshot or history during preview,
  confirmation and autosave. Include dangling symlinks, links to the sentinel,
  a nonregular file and unexpected directory entries.
- Acquire a competing lock after listing, simulate stale locks and change
  permissions after opening. Inject write and atomic replacement failures,
  including disk full and a failed history save after a successful state save.
- Test damaged digests, malformed payloads and unsupported versions.
  Verify no preview runs startup, no failed switch changes the draft or
  calculator, and no failed recovery silently edits the configured default.
