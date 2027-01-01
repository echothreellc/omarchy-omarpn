# Calculator personalities

RPN remains the default. [Algebraic Mode](ALGEBRAIC_MODE.md)
and [Functional Mode](FUNCTIONAL_MODE.md) add two ways to enter
calculations in the CLI and TUI.

> A calculator personality defines how the user expresses a calculation.
> The shared engine owns mathematical operations, numerical precision and
> calculator state.

Use *personality* in the design and *mode* in commands and help. A user
can start a calculation in one mode and finish it in another. For example,
starting with an empty stack, X is on the right. The default CLI prompts are
`RPN>`, `ALG>` and `FUN>`. Named sessions add the session name, as in
`RPN[work]>`. See the [prompt setting](../manual/sessions.md#configurable-prompt)
for custom formats.

| CLI input | Stack after submission |
| --- | --- |
| `RPN> 20` | `20` |
| `RPN> /mode alg` | `20` |
| `ALG> sqrt(3^2+4^2)` | `20 5` |
| `ALG> /mode fun` | `20 5` |
| `FUN> Power[2,3]` | `20 5 8` |
| `FUN> /mode rpn` | `20 5 8` |
| `RPN> *` | `20 40` |
| `RPN> -` | `-20` |

## Who owns what

| Component | Responsibility |
| --- | --- |
| Shared terminal code | Track the active mode, dispatch slash commands, manage drafts and history, and select the grammar for a submission. |
| Personality | Define grammar, names, case rules, argument order, evaluation conventions and the operations available in context. Supply source ranges and vocabulary for errors, highlighting, completion and help. |
| Calculator core | Resolve stored values, execute operations, enforce limits and manage precision, stack, memory, variables, LAST X, undo and redo. |
| CLI and TUI | Show the active mode in the prompt or status line and present shared suggestions, help and errors. |

Keep parsing and evaluation available to both clients through
`omarpn_core`. Dispatch in `src/terminal.cpp` and use the same vocabulary
in `src/terminalinput.cpp`. Pass the selected grammar explicitly. Never
guess from punctuation or retry a failed submission in another grammar.

RPN keeps its existing stack operations and programs. ALG and FUN compile
one expression into ordered operations with source locations. Follow the
[expression transaction rules](ALGEBRAIC_MODE.md#engine-contract).
Evaluate on a private operand stack, then push one complete
`Backend::Value` in one undoable transaction. Record the previous X as
LAST X if present. Preserve exact fractions, units and word types wherever
supported. Never feed rounded display text back into the calculation.
Failure or cancellation preserves the entire state, including redo.

## Equivalent operations and differences

Compare each row from the same initial state with room for intermediate
RPN operands. The expected value is X. Intermediate RPN operations can
affect LAST X and undo differently from a single expression.

| RPN | ALG | FUN | Expected X |
| --- | --- | --- | --- |
| `9 4 -` | `9-4` | `9-4` | 5 |
| `12 3 /` | `12/3` | `12/3` | 4 |
| `2 3 ^` | `2^3` | `Power[2,3]` | 8 |
| `25 sqrt` | `sqrt(25)` | `Sqrt[25]` | 5 |
| `pi 2 / sin` | `sin(pi/2)` | `Sin[Pi/2]` | Approximately 1 in radians |

RPN and ALG follow the calculator angle setting. FUN uses radians for
trigonometry. Pass that convention to the core for the expression only.
Explain it in FUN help and show the effective angle unit alongside the
mode. In a degree session, `Sin[Pi/2]` in FUN and `90 sin` after `/mode rpn`
should both yield approximately 1, even if a failed FUN call intervenes.

Keep aliases local to their grammar. For example, FUN recognizes `E`
as a constant while RPN keeps `e` for exponent entry and `euler` for the
constant. Switching modes never renames stored variables or programs.

## Switching, startup and replay

- Read `entry_mode` once at interactive launch (`rpn` by default, `alg` or
  `fun`). An explicit `--mode rpn|alg|fun` overrides it for one launch.
  Only explicit settings changes update the preference. Keep the active
  mode local to the running client across calculator session switches.
  Save no mode in calculator snapshots or undo records.
- Use `/mode` to inspect the current mode and list the choices.
- Accept `/mode rpn`, `/mode alg` and `/mode fun` at a fresh prompt. Selecting the current
  mode again has no effect. Preserve idle Enter, guarded Backspace, bare
  division, immediate Tab and the TUI's 500 ms slash delay.
- Save raw history lines without prompt labels, color escapes or generated
  syntax. Store each entry’s notation separately. Use it only while
  editing and running the recalled draft. Return to the original mode
  on submission or cancellation. Use the current mode for older entries with unknown notation.
  Confirm expansions from disk, another mode or an unknown mode.
  Recalling `Sqrt[25]` switches the prompt to FUN for review. Execution
  uses current calculator state. In Results, Enter recalls the stored
  value directly. Right Arrow opens the expression in its original mode
  for one draft, independently of command history.
- Keep startup scripts, imports, stored programs, unflagged batch input
  and keypad actions on their existing grammars. Explicit batch options
  apply to one invocation. The desktop keypad stays unchanged.
- Keep `/ask` proposals and edits in RPN under Story validation. MCP tools
  select notation per request through `calculate_rpn`, `calculate_algebraic`
  or `calculate_functional`. The rename to `calculate_rpn` removes `calculate`.
  Follow the [MCP contract](MCP.md#proposed-personality-tools). Adding a
  terminal personality grants no additional operations to either path.

## Adding and testing a personality

1. Specify the switch, visible label, grammar, supported values and
   conventions. Check HP naming conflicts and existing user bindings.
   Document unsupported constructs and how users recover from errors.
2. Map calls to core operations with explicit arity and operand order.
   Reuse existing arithmetic and execution limits. Review any new core
   operation separately from its spelling in a personality.
3. Add equivalent examples to the table and engine tests. Compare stored
   values at full precision for identical operations. Use independent
   references and appropriate tolerances for approximate results.
   Test expression pushes at 99 and 100 levels, failures after partial
   evaluation, LAST X, undo and redo.
4. Exercise the opening sequence, mixed-mode history, restart and session
   switching in both terminals. Verify completion, translated help,
   highlighting on and off, raw history and the TUI indicator at 40 × 10.
   Check that batch output and restricted requests remain isolated.

Introduce shared switching with [ALG.2.2](ALGEBRAIC_MODE.md#delivery-and-acceptance).
Add FUN when its numerical evaluator is ready. Expose only implemented
modes in prompts, help and completion.
