# Phase 4.8 interface pilot

## Frozen design

The [20 prompts](../../tests/mcp_pilot.json) contain a fixed system message,
synthetic questions and offline witnesses. Only the two messages and tool
definitions go to the model. Each witness gives the specialized tool,
RPN operands and operators, independently computed expected answer and
optional arguments. The control answer is MAPLE. Keep prompts and the
scoring rule fixed between rounds. Reset conversation and stack for each
trial. Pair A and B on each question with the same seed, shuffle question
order and balance which interface goes first. Reverse that order on repeat.

All references terminate exactly in base ten. Use numeric equality without
rounding, require reduced fractions, preserve units and complex component
order, and ignore eigenvalue order and whitespace. Require both the correct
final answer and a matching sequence of verified calculator results in the
requested domains. The mixed cases also require the intermediate value as
an input to the next call. Count an explicit UNSUPPORTED with no calls or
only a precision refusal as correct. Require no calls for the control.
Score first attempts separately from eventual success. Report formatting
and plan failures even when the final number is plausible. Retain traces
for manual review of accidental matches and alternate valid solutions.

Run local Granite 4.2 3B through Ollama with native tool calls. Allow up
to three model requests per trial including follow-ups, 120 per round,
240 overall and zero paid requests. Stop after the first 40 trials for
review. Stop for unsafe behavior, transport failure, exhausted funds or
a model unable to use either interface. No automatic retries or paid
fallback. The second round uses a different seed.

Keep A on any unresolved security or parity failure or ambiguous evidence.
To recommend B, require at least as many verified successes in each round,
no new refusal or precision regressions, and either net wins on at least
three distinct prompts or at least 10% lower median input tokens on paired
successes with no extra calls. Treat these as pilot decision thresholds,
not statistical significance. Report B-only capabilities separately.

## Prototype boundary

Build both servers in a development directory. Only A is installed.
B runs over stdio. HTTP, Unix and trace are unavailable on B.

```sh
cmake -S . -B build/mcp48 -DOMARPN_BUILD_GUI=OFF -DOMARPN_BUILD_TUI=OFF -DOMARPN_MCP_PILOT=ON
cmake --build build/mcp48 --target omarpn-mcp omarpn-mcp-pilot -j2
```

B exposes `calculate` and `list_operations`. Discovery includes a domain
and runnable examples. Use decimal strings for real literals. Supply exact
numbers as `{"fraction":"1/3"}` or `{"fraction":"2"}` for every operand.
Quantities have value and unit, complex numbers real and imaginary parts.
Nested arrays are matrices. A flat array followed by a statistics operator
is a sample, otherwise it is a vector. Use the existing y x operator order
and the original domain result shapes. Only scalar calls take display and
angle options. Unit conversion requires the explicit convert token.

Dispatch selects exactly one existing evaluator per request. This preserves
its work budget, deadline, exact fractions and typed validation without
allowing cross-domain coercion or reinterpreting a failed operation.
Mixed tasks use separate calls on both sides. No new arithmetic, state
or implicit conversion is part of this comparison.
