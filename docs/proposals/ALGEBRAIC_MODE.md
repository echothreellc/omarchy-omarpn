# Algebraic entry and RPN/ALG switching

Proposed for review. RPN remains the default. Both entry styles use the same
calculator, stack, variables, angle settings and undo history. The desktop
keypad and its bindings stay unchanged.

See [Calculator personalities](CALCULATOR_PERSONALITIES.md) for the shared
terminal and engine contract across RPN, ALG and [FUN](FUNCTIONAL_MODE.md).

## Single-Tick Algebraic Entry

In an interactive RPN prompt, start a calculation with one apostrophe and
press Enter. The result is immediately available to the next RPN operation.
A closing apostrophe still asks for an object.

| Submission | Stack after submission, X on the right |
| --- | --- |
| `10` | `10` |
| `'2+3*4` | `10 14` |
| `-` | `-4` |
| `'2+3*4'` | `-4 '2+3*4'` |
| `eval` | `-4 14` |

**Prerequisite (implemented)** — An unmatched apostrophe alone no longer
requests continuation. Until single-tick evaluation ships, the parser reports
an invalid expression for `'2+3`. A trailing backslash still continues a line.

The [HP 48G User’s Guide](https://literature.hpcalc.org/official/hp48gseries-ug-en.pdf)
describes a key that inserts both delimiters under “To key in an object using
delimiters”. OmaRPN added [automatic continuation](https://github.com/echothreellc/omarchy-omarpn/commit/c16e2c61e21c895719afb9f4c33165b8c8741c16)
in the CLI. Single-tick evaluation is another deliberate terminal extension.

Document both changes when they ship. The old behavior shipped in v0.7.0
and v0.8.0. A first line such as `'2+3` will eventually commit 5 even if the author
intended to add more. To keep an object, supply both quotes before submitting.
Use explicit newlines in the TUI or load complete multiline source with
`/run`. Keep existing saved objects and script syntax unchanged.

In `src/terminalinput.cpp`, classify a whole draft before deciding whether to
continue. Use lexical context from the tokenizer, including escaped strings
and nesting.

- Only a first nonblank apostrophe without a matching close selects direct
  entry. Remove that marker for parsing and map diagnostics back to the draft.
- A lone tick, `'2+`, `'sqrt(9` or `'f(x)=x+1` gives an editable error on
  Enter. Never guess a missing operand or retry failed input as RPN.
- Route balanced forms such as `'rate' rcl`, `'2+3' eval` and
  `'f(x)=x+1' define` through the existing RPN parser. Reject a stray
  unmatched quote after other tokens. An apostrophe in a string is data.
- An open enclosing program, array or list still controls continuation.
  Inside it, retain the object's original grammar. Never evaluate a fragment
  during paste, completion, highlighting or draft navigation.

## Dedicated Algebraic Mode

Use `/alg` and `/rpn` as idempotent interactive switches. Show the active
notation in the CLI prompt and TUI status line, including at 40 × 10.

### Existing names and compatibility

Neither `alg` nor `rpn` is currently a standalone command. The existing
[`alg` option](../manual/interactive.md) in `"Enter expression" { alg } input`
applies only to that prompt. Preserve its handling in `Backend::inputFlags`
and HP 48 transfers. There is no existing mode command to repurpose.

Both names can already identify stored variables and programs. Before
adding bare `alg` and `rpn` switches, decide how users will access existing
bindings with those names. Test recall and invocation after restoring an
older session. Slash commands avoid this ambiguity.

### Switching example

| Submission | Active mode | Stack after submission |
| --- | --- | --- |
| `3 4 +` | RPN | `7` |
| `/alg` | ALG | `7` |
| `sqrt(3^2+4^2)` | ALG | `7 5` |
| `2^3^2` | ALG | `7 5 512` |
| `/rpn` | RPN | `7 5 512` |
| `swap /` | RPN | `7 102.4` |

ALG accepts one unquoted expression per submission. Each success pushes
one value. There is no implicit X, running total or automatic multiplication.
Use `/rpn` for quoted objects, definitions, stack commands and programs.
Reject `3 4 +` in ALG with a hint to switch. In ALG, `1/3` means division.
Use RPN for exact fraction literals. Keep bare `/` as the existing stack
division shortcut in both modes. Keep the 500 ms TUI palette delay and Tab.

Dispatch slash commands first. Switch only at a fresh prompt, leaving draft
controls, idle Enter, guarded Backspace and Ctrl+D intact. Mode is local to
the running terminal and survives session switches until exit. Switching
does not change undo, LAST X or the saved calculator. Keep raw history,
including apostrophes, free of ANSI and synthetic quotes. Recalled lines
use the visible current mode. Show expanded history for review before
execution when its original notation is unknown or differs.

In `src/terminal.cpp` share dispatch between clients. Offer algebraic names,
functions and constants in expression context, preserving name case.
Highlight operators, calls and errors from the same source ranges with color
optional. Translate prompts and hints and update the TUI menu and footer.

For batch work propose `omarpn-cli --alg 'sqrt(3^2+4^2)'` returning 5.
Here the shell removes the quotes. Require one expression argument, allow
`--json` with its current snapshot schema, reject `--keys` combinations and
keep normal batch isolation. Leave unflagged arguments, pipes, startup,
imports, scripts and program editors on their current grammars even in ALG.

## Engine contract

Expose a direct expression operation in `omarpn_core`. Share the parser,
source spans and ordered terms in `src/algebra.cpp` with [quoted eval](../manual/programs.md#algebraic-functions).
Keep notation selection outside serialized backend state. Accept only an
expression at the root, with existing variable lookup and algebraic calls.
Preserve right-associative powers, `-2^2 = -4`, `root(81,2) = 9`, scientific
notation, explicit multiplication and existing recursion and operation limits.

Run terms on a private operand stack with the caller's calculation settings
and read access to its bindings. Require one result. Commit the complete
`Backend::Value` through one backend transaction without formatting or
reparsing it. Record pre-submission X as LAST X when present, otherwise
leave LAST X alone. Internal steps must never consume caller operands or
leak intermediate LAST X, results or undo entries. At 99 levels allow a
multi-step expression to fill level 100. At 100 reject the push. On syntax,
lookup, domain, limit or cancellation failure preserve all state including
redo and return the original source range. Keep existing RPN eval semantics.

## MCP servers

MCP algebraic support can ship as soon as the shared expression compiler
and restricted MCP execution path are ready. It does not depend on
single-tick entry, CLI or TUI mode switching, or changes to `/ask`.

Add `calculate_algebraic` alongside `calculate_rpn` under the
[MCP personality contract](MCP.md#proposed-personality-tools).
Tool choice selects notation per call.
Never switch a connection or share a terminal session.

```json
{"expression":"sqrt(3^2+4^2)","significantDigits":12}
```

Return the same real string result (`"5"`) and metadata as the equivalent
`calculate_rpn` request. Require a bounded expression string, reject unknown
fields, and reuse `angleUnit` and `significantDigits` validation. Require
an angle unit for trig. Keep all existing token and typed tools unchanged.

Expose a syntax-only compiler from the core. Limit source bytes before
parsing and enforce nesting, token and work budgets during compilation.
Lower permitted terms to canonical tokens for the existing restricted
`calculate_rpn` path in `src/mcp/calculate.cpp`. Validate every generated token
and charge expanded operations. For unary minus emit zero, operand, subtract
with explicit grouping in the compiled order. Reject names, user calls,
definitions, aliases outside the approved vocabulary, quotes and programs.
Never invoke unrestricted terminal evaluation. Preserve exponent limits,
error envelopes and request isolation. Publish syntax and limits in tool
discovery and review the [threat model](MCP-THREAT-MODEL.md) before exposure.

## /ask and review

Keep [the solver contract](../manual/models.md) in RPN in both modes.
Label the editable proposal RPN and route it directly to Story validation.
For example, an ALG user can review `3 4 +`, accept 7 once and immediately
enter `2+3`. Capture the original restricted target before dispatch, check it
again at acceptance and discard stale or cancelled replies. Require one real
preview. Preserve consent, retrieval and sharing settings. Mode changes
must neither send a request nor reinterpret an edit.

A later read-only infix preview could render validated operations with
explicit grouping. Show only RPN if any operation lacks a faithful mapping.
Require operation-order round trips before enabling this view. Defer model
generated infix and editable ALG proposals to separate review.

## Delivery and acceptance

0. **ALG.0.1 Quote continuation (implemented)** — Remove implicit continuation
   in both terminals and test explicit continuation and recovery.
1. **ALG.1.1 Engine** — Test direct evaluation, operand order, precedence,
   stored functions, typed results, precision, stack boundaries, rollback,
   LAST X and undo/redo in `tests/omarpn_tests.cpp`. Run `bin/coverage`.
2. **ALG.2.1 Single tick** — Enable direct evaluation in both clients.
   Cover the migration table, malformed input, nested drafts, cancellation,
   history, completion and color off in `tests/terminal_tests.cpp`,
   `tests/cli.sh` and `tests/tui.py`. Update both manuals and release notes.
3. **ALG.2.2 Mode switching** — Exercise the switching table, history replay,
   session changes, resize, scripts, batch isolation and JSON. Update help,
   translations, README examples and shell completions. Test ALG review,
   edits, rejection, stale replies and repeated acceptance with loopback
   providers in `tests/llm.py`. Run `bin/test`.
4. **ALG.3.1 MCP** — Can ship before ALG.2.1 and ALG.2.2. Compare
   equivalent expression and token calls across
   transports. Test missing angle units, forbidden calls, excessive depth,
   expanded budgets and interleaved clients. Update discovery, the manual
   and harness, then run the MCP-enabled CTest suite.
