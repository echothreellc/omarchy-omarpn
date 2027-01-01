# Shell completion for the CLI and TUI

**Milestones 1A–1G implemented.** See [shell completion](../manual/cli.md#shell-completion)
for setup and the [terminal roadmap](../../ROADMAP.md#terminal-experience) for status.
Fish completes at the end of the current token. Zsh uses the shell’s
`COMPLETE_IN_WORD` setting. The adapters follow each shell’s native
filtering, so substring matches can differ from the interactive palette.

Press Tab in Bash, Zsh or Fish before launching either terminal client.
Both clients offer launch options and saved session names. The CLI also
offers script paths, calculator vocabulary, help topics and units. Each
shell keeps its own menu, key bindings, quoting and description style.

Once the calculator opens, the [CLI editor](../manual/cli.md#editing-and-completion)
and [TUI palette](../manual/tui.md#command-palette) keep their current behavior.
Shell completion adds no calculator commands, keys, configuration files or
session fields. It never submits the command line.

## What Tab should do

Each example shows the text before the cursor. A trailing space starts a new word.

| Input | Expected choices |
| --- | --- |
| `omarpn-cli --` | Supported long options with short descriptions where available |
| `omarpn-tui --s` | `--session`, with no CLI batch options |
| `omarpn-cli --session eng` | Matching saved names such as `engineering` |
| `omarpn-tui --fresh --` | Remaining compatible options, excluding `--session` and `--fresh` |
| `omarpn-cli -f docs/examples/h` | `docs/examples/hypot.rpn` |
| `omarpn-cli -f docs/examples/hypot.rpn 3 ` | Leave the next literal to the user |
| `omarpn-cli 49 sq` | Include `sq`, `sqrt` and `square` |
| `omarpn-cli 100_km 1_mi con` | Include `convert` and `conj` |
| `omarpn-cli help sq` | Matching help topics with summaries |
| `omarpn-cli 100_k` | Include `100_km` and `100_kg`, preserving `100_` |

A single match can fill the word. For multiple matches, let the shell
expand a common prefix or present choices. Inserting a directory keeps
the next component open. A completed value may receive a trailing space
when the cursor is at the end of the word and outside quotes.

## Recognizing the invocation

Use the launch grammar in [cli.cpp](../../src/cli.cpp) and
[tui.cpp](../../src/tui.cpp). Share option metadata with parsing and help
where practical. Test the suggestions against the actual binaries. Prefer
the documented invocation forms even where the parser accepts extra flags.

| Context | Completion rules |
| --- | --- |
| Shared interactive launch | Offer `--fresh`, `--session NAME`, `--no-config`, `--no-startup`, `--no-color` and `--full`. Offer `-h` and `--help` for standalone help. |
| Session value | Consume exactly one name. Use the same validation and discovery as the session browser. Include the unnamed selector only where accepted. Resume option completion afterward. |
| TUI | Stop at launch options. Never offer calculator expressions, scripts or CLI output modes. |
| CLI calculation | Offer `--json` or `--full` before operands. After the first operand, complete RPN words and units. A negative number or subtraction operator is a valid operand or operation. |
| CLI script | Offer `-f` and `--file` as aliases. Complete one path, then respect [script arguments](../manual/scripts.md#pass-arguments-from-the-shell). Leave literal positions alone except for explicit unit suffixes. Preserve support for trailing `--json` or `--full`. |
| CLI session listing | Offer `--list-sessions` with only `--json` and `--no-config`. No positional values follow. |
| CLI transfer | Offer `--import-hp48` and `--export-hp48` in first position. Complete one ordinary path without an RPN extension filter, then stop. |
| CLI keypad | Offer `--keys` in first position. Suppress RPN and option suggestions in the keypad stream. Key ID completion can follow separately. |
| CLI help | Recognize `help`, `/help`, `-h` and `--help`. Complete documented topics, then stop. |

Hide repeated flags and aliases of flags already used. Exclude conflicting
pairs such as `--fresh` and `--session`, or `--full` and `--json`. Suppress
redundant `--no-startup` after `--no-config`. A pending option value takes
priority over new flags. Check words on both sides of the cursor for
conflicts while excluding the word being replaced. When the context is
ambiguous, leave the line unchanged. Completion never changes what the
launcher accepts.

## Candidate sources and ranking

- **Calculator words.** Reuse the static vocabulary behind
  [terminal input](../../src/terminalinput.cpp), including operations,
  aliases, constants, A–F registers, register stores, statistics, matrix
  commands and batch reports. Keep interactive slash commands out of
  ordinary expressions. Use existing help summaries for descriptions.
- **Units.** Recognize a numeric prefix and underscore with the shared
  literal rules. Match only the suffix against the unit registry. Keep
  signs, exponents, digits and the underscore verbatim. Preserve symbol
  case and distinguish units that differ only by case. Do not infer
  dimensions by running earlier operands.
- **Sessions.** Enumerate valid saved names only for a session operand.
  Preserve spelling and validate the selected name again at launch.
  Missing, unreadable or disappearing entries should leave completion usable.
- **Paths.** Delegate to native filename completion. Offer directories and
  `.rpn` files for scripts. Support absolute and relative paths, `~/`,
  spaces, Unicode, hidden paths when explicitly requested and repeated
  descent into directories. Keep manual entry of other filenames possible.

For calculator words and help topics, rank case-insensitive exact matches,
then prefixes, then substrings. Put help description and usage matches
after all name matches. Prefer exact casing within a group, deduplicate
identical insertions and use a stable order for ties. Keep distinct aliases.
For flags use prefix matching. Preserve native path matching. If a shell
filters or sorts again, prioritize correct insertion over custom ranking.
Do not change global shell settings to force ordering.

## Shared provider

Add a small query handler to `omarpn_terminal` with a private entry point
in each installed executable. Both adapters invoke the executable being
completed, so TUI completion does not depend on a separate CLI executable
being on PATH. Dispatch before normal startup, configuration, terminal
initialization, session locking or script execution.

Version 1 uses the following private protocol.

1. Invoke `omarpn-cli --complete-v1 INDEX` or `omarpn-tui --complete-v1 INDEX`.
   The executable determines the client. Keep this internal switch out of
   normal suggestions. Recognize it only in first position.
2. Send UTF-8 words as NUL-terminated fields on standard input. Omit the
   executable. INDEX is the zero-based active word. Send that word as two
   consecutive fields, the prefix before the cursor and the suffix after it.
   Send both empty fields for a new word. Other words each occupy one field.
   This avoids mixing byte, character and Qt string offsets.
3. Return UTF-8 records on standard output, one per line, with three
   tab-separated fields for kind, insertion and description. Candidate kinds
   are `option`, `mode`, `session`, `command`, `topic` and `unit`. Insertions are
   complete unquoted replacement words. Descriptions are optional plain text.
   Reject control characters in insertions and flatten description whitespace.
4. A single `script-path` or `path` record with empty remaining fields asks
   the adapter for native file completion. Never serialize filenames through
   the line protocol. An empty successful response means no suggestions.
5. Bound request size, field count and response size. Reject malformed
   fields, invalid indices and unsupported versions without emitting
   candidates. On failure or a missing provider, silently leave the line
   intact. Keep diagnostics, ANSI sequences and prompts out of the protocol.

For example, completing `omarpn-cli 49 sq` sends index 1 and the fields
`49`, `sq`, and an empty suffix. One possible response record is
`command<TAB>sqrt<TAB>Square root`. Only `sqrt` goes into the command.

Adapters read the shell's current command segment and preserve empty
arguments and quoting boundaries. Support separate operands first and
complete the last RPN token inside a quoted expression when the shell
exposes the necessary boundaries. Keep the earlier expression, surrounding
quotes and later words intact. If a replacement cannot be made safely,
decline it. Never split a quoted script literal into calculator commands.

## Isolation and responsiveness

Run one short-lived provider per request. Pass data through a pipe, never
through evaluated shell source. Do not expand substitutions, source user
files, call an interactive editor or run a calculator expression. Escape
each insertion exactly once for the active shell and quoting context,
including operators such as `*`, `>` and `|`. Ignore shell aliases and
functions when invoking the installed provider.

Use static registries or a fresh in-memory calculator. Do not call the
interactive completion path wholesale. Avoid session contents, history,
startup scripts, saved variables, user programs, network services and
persistent caches. Session discovery may read directory entries only.
Reuse `CliSessions::names()`, which filters directory entries by name and
excludes symlinks. Skip session previews and configuration loading. Never
acquire a lock or create a state directory on Tab.

Measure cold and repeated requests on both supported architectures, with
an empty state directory and many sessions. Record median and slow requests
separately. Investigate visible delays before adding caching. Ordinary
option and command requests must not scan the session directory.

## Shell integration and packaging

Use thin native adapters. Keep calculator vocabulary and option decisions
in the provider. Shell code owns cursor handling, escaping, path completion
and presentation. Install through CMake under `CMAKE_INSTALL_DATADIR` and
respect the install prefix and `DESTDIR`.

| Shell | Integration | Relative install paths |
| --- | --- | --- |
| Bash | Programmable completion using `complete` and `COMPREPLY`. Return insertions only. Request filename handling only for paths. | `bash-completion/completions/omarpn-cli` and `omarpn-tui` in the same directory |
| Zsh | A completion function using `compadd` and native path helpers. Show descriptions and preserve groups where possible. | `zsh/site-functions/_omarpn-cli` and `_omarpn-tui` |
| Fish | Native `complete` definitions with insertion and description pairs. Disable unrelated file suggestions. | `fish/vendor_completions.d/omarpn-cli.fish` and `omarpn-tui.fish` |

Install each adapter only when its target is built. Cover the combined
and CLI-only Arch packages and builds with the GUI disabled and TUI
enabled. Share adapter logic without requiring the other client's files.
Do not require all three shells at build time or modify user startup
files. Document shell activation, custom prefixes and troubleshooting
in the [CLI](../manual/cli.md) and [TUI](../manual/tui.md) manuals when
the feature ships.

## Milestones and acceptance

Implement and verify each milestone in a separate commit.

| Milestone | Deliverable | Acceptance check |
| --- | --- | --- |
| 1A | Shared request parser, candidate model, versioned provider and early dispatch | Test empty words, split cursors, Unicode, malformed and oversized requests, quiet errors and both executable identities. |
| 1B | Launch grammar, session names and native path directives | Table-test both clients, alias conflicts, missing operands, script literals, listing and transfer modes. Verify read-only discovery. |
| 1C | Commands, topic summaries, ranking and unit suffixes | Compare candidates with registries. Test aliases, case-sensitive units, negative numbers, substring ordering and quoted input. |
| 1D | Bash adapter | Exercise a clean Bash session, spaces, tilde, redirection characters, cursor movement and no stray filenames. |
| 1E | Zsh adapter | Exercise a clean Zsh session with completion initialized, grouped descriptions, paths and safe quoting. |
| 1F | Fish adapter | Exercise Fish completion queries and interactive insertion, descriptions, paths and escaping. |
| 1G | Installation, packages, manual and regression coverage | Inspect staged files, run packaged clients on x86-64 and ARM64, measure responsiveness and verify ordinary launches. |

## Release checks

Run provider tests without any particular shell installed. Run each adapter
in a clean shell with isolated configuration and state. Report missing
shells as skips locally and exercise all three in CI. Include real Tab
keypresses for quoting and cursor behavior alongside deterministic candidate
checks. Verify that completion leaves no output in the terminal after
the menu closes.

Use fixtures with spaces, literal dollar signs, wildcards, quotes and
command substitution text. Confirm that no marker command runs and that
completion leaves existing state, lock files and history untouched. Repeat
with no state directory and with an already locked session. Confirm that
an invalid startup script never runs.

Run `bin/test` and compare existing CLI batch output, JSON, keypad streams,
script arguments, interactive completion and TUI palette behavior before
and after installation. Verify that removing the completion files leaves
both executables usable.
