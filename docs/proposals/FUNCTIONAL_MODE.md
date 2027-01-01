# Functional Mode (FUN)

Implemented through FUN.1. Functional Mode lets CLI and TUI users write nested
calls such as `Sqrt[Power[3,2] + Power[4,2]]` and use the result immediately
in RPN. The evaluator runs offline in OmaRPN's native engine with no new
runtime dependencies. Reserve **OmaMath** as a possible future name for
the language. Use **Functional Mode** in help and **FUN** in the interface.

See [Calculator personalities](CALCULATOR_PERSONALITIES.md) for shared state,
switching, history and the differences between modes.

## Three ways to enter a calculation

| Entry mode | Switch | Input yielding 5 |
| --- | --- | --- |
| Reverse Polish (default) | `/mode rpn` | `3 2 ^ 4 2 ^ + sqrt` |
| Algebraic | `/mode alg` | `sqrt(3^2+4^2)` |
| Functional | `/mode fun` | `Sqrt[3^2+4^2]` |

All three use the same stack, variables, memory, precision and undo history.
For example, starting with an empty stack, X is on the right.

| Submission | Mode after submission | Stack |
| --- | --- | --- |
| `7` | RPN | `7` |
| `/mode fun` | FUN | `7` |
| `Log[2,1024]` | FUN | `7 10` |
| `/mode alg` | ALG | `7 10` |
| `sqrt(25)` | ALG | `7 10 5` |
| `/mode rpn` | RPN | `7 10 5` |
| `- *` | RPN | `35` |

Follow the [algebraic entry proposal](ALGEBRAIC_MODE.md#dedicated-algebraic-mode)
for switching at a fresh prompt. Show FUN in the CLI prompt and TUI status
line. Repeating `/mode fun` is harmless. The mode survives session switches until
exit. Switching leaves LAST X, undo history and saved sessions untouched.
Keep bare `fun` available as a user name. Use `--mode fun` for one launch
or explicit batch input. Desktop controls, unflagged batch input,
startup scripts, programs and transfers keep their existing syntax.

## FUN.1 — Numerical expressions

Accept one expression per submission. Use brackets for calls, commas
between arguments and parentheses for grouping. Require explicit
multiplication. Use algebraic precedence, including right-associative
powers and `-2^2` yielding −4. Never supply X as a missing argument.

| Input | Meaning | Expected result |
| --- | --- | --- |
| `Power[2,3^2]` | Raise 2 to the ninth power | 512 |
| `Factorial[5]` | Factorial of a nonnegative integer | 120 |
| `Log[E]` | Natural logarithm | Approximately 1 |
| `Log[2,8]` | Base first, argument second | Approximately 3 |
| `Sin[Pi/4]^2 + Cos[Pi/4]^2` | Angles in radians | Approximately 1 |

Match built-ins and constants by case. Suggest `Sqrt` for an unknown
`sqrt[9]`. Read existing numeric variables using shared lookup rules.
Resolve `Pi` and `E` locally in FUN without reserving new RPN names.
Use radians for FUN trigonometry even in a degree session. Preserve the
session angle setting for the next RPN or ALG calculation.

Share source locations, precedence handling and ordered evaluation with
`src/algebra.cpp`. Map each supported call to reviewed core operations with
explicit argument counts and operand order. Evaluate on a private stack
under existing execution limits. Preserve exact values where supported and
use MPFR at full working precision throughout. Commit one complete value
as a single undoable action under the ALG engine contract.

Report the offending input span for malformed brackets, unknown calls,
unsupported syntax, wrong argument counts and domain errors. Never retry
failed input as RPN. For example, `Sqrt[9] + Log[1,8]` must leave the
entire state and undo history intact, including any previous X.

### Terminal acceptance

- Share dispatch, completion, highlighting and command help between the
  clients. Complete `Sq` to `Sqrt[` in call context. Preserve raw history
  and verify identical evaluation with highlighting disabled.
- Test the switching example, undo and redo across switches, a failed
  nested call followed by a valid call, and `Sin[Pi/2]` in a degree session
  followed by `90 sin` in RPN. Both sine results should be close to 1.
- Check bare division, idle Enter, guarded Backspace, immediate Tab and
  the 500 ms palette delay. Check the FUN indicator at 40 × 10.
- Before implementation, review names against HP conventions and existing
  bindings. Verify examples in both clients before publishing manual entries.

## MCP servers

Expose `calculate_functional` under the [MCP personality contract](MCP.md#proposed-personality-tools).
For example, `{"expression":"Sqrt[Power[3,2]+Power[4,2]]"}` returns 5.
Publish only functions supported by the restricted evaluator. Preserve
case, argument order and source locations during compilation. Reject
assignments, user definitions and terminal commands.

Test `{"expression":"Sin[Pi/2]","angleUnit":"rad"}` against the equivalent
`calculate_rpn` call. Reject missing units for trigonometry and conflicting
angle units. Check malformed brackets, unsupported calls, excessive nesting
and expanded operation counts across all transports.

## Later phases

**FUN.2** would add assignments, user-defined functions, lists, ranges and
bounded numerical iteration. Define scope, rollback and session persistence
before allowing writes. Coordinate list behavior with the
[vectors and matrices proposal](VECTORS_AND_MATRICES.md).

**FUN.3** would explore native symbolic expressions, simplification,
differentiation and selected integrals. First define how unevaluated
expressions interact with stored values, domain assumptions and execution
limits. Until then, unknown symbols produce errors.
