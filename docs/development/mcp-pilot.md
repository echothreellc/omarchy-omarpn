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

B exposes `calculate_rpn` and `list_operations`. Discovery includes a domain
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

## Offline gate

Run `ctest --test-dir build/mcp48 -R '^mcp-pilot$' --output-on-failure`.
The development matrix also exercises this suite in the stdio-only build.
All 59 operation examples matched across A and B. The frozen witnesses
passed, including the precision refusal. Adversarial checks covered tagged
operator injection, extra fields, mixed types, forbidden commands, fraction
growth, matrix and scalar work limits, cancellation, EOF and recovery.
The prototype dispatches once and cannot use a mixed plan to reset limits.
The protocol retains the original request, output and time bounds.

With the cached vocabulary described in the [proposal](../proposals/MCP.md#offline-schema-measurements),
run `python3 -B tests/mcp_schema_cost.py build/mcp48/omarpn-mcp build/mcp48/omarpn-mcp-pilot`.
Both protocol revisions agreed within each interface. Measurements at
c5d5524 with tiktoken 0.14.0 and o200k_base use compact JSON.

| Token count | A | B |
| --- | ---: | ---: |
| Input projection | 1,501 | 1,156 |
| Ollama function array before templating | 1,541 | 1,166 |
| Full tool list | 2,781 | 2,338 |
| Full discovery, structured content only | 4,577 | 5,004 |

Granite uses its own tokenizer and chat template. Use observed prompt
counts for the pilot. The larger discovery response can erase B's savings.

## Run and audit

`python3 -B tests/mcp_agent.py` reads local trial reports without contacting
a model. CTest runs the offline replay with synthetic model responses.
For an explicitly approved pilot use a trusted private Ollama IP. HTTP
to the model is unencrypted. Keep MCP on private stdio. There is no
provider credential, proxy, redirect handling or hosted fallback.
The server receives synthetic conversations and public tool definitions.
Use a dedicated build directory and keep the local record files private.

```sh
python3 -B tests/mcp_agent.py --host "$OLLAMA_IP" --round 1 --approve-zero-cost
# Review the report and traces before continuing.
python3 -B tests/mcp_agent.py --host "$OLLAMA_IP" --round 2 --approve-zero-cost --midpoint-reviewed
```

The harness reserves each request on disk before sending. Existing round
files prevent accidental repeats. Never restart a partial run without
reconciling reservations and obtaining approval. A third-turn tool request
is recorded as TURN_LIMIT and left unexecuted. The host forwards only
structured results. Prompt counts include follow-ups. Missing cache
statistics remain unknown. Tool selection measures the expected exposed
name, so B still needs a separate argument and result check. Extra attempts
count calculation proposals beyond matching steps. Inspect traces for
incorrect plans, duplicate calls and invalid arguments. Rounds share a
corpus, binary hashes, revision, provider, model digest and generation
settings. Trial details and the private host address stay under build/.

After a stopped run, inspect the reservation ledger and trial records.
Use `--resume-reviewed` only for an authorized continuation with matching
inputs and reconciled records. It skips all recorded trials. An unmatched
reservation blocks continuation until explicitly accounted for as an
interrupted trial. Never replay it silently. HTTP 500 responses consume
one request and end the trial. Two consecutive unexplained HTTP 500
responses stop the run for review.

After both rounds, use `python3 -B tests/mcp_pilot_report.py` to export CSV
on stdout and summary counts on stderr. It verifies both schedules against
the ledgers. The report omits model prose, prompts, host address and tool
arguments. A termination reason describes the last model request. An
unexecuted proposal at the turn limit can still have a normal model stop.

## Phase 4.8E pilot record

Ran two rounds with the approved LAN Ollama 0.40.21 instance,
`granite4.2:3b` Q4_K_M, model digest
`40577dc168a3a9ad34e9a1234e0c2570be86097fa75a236d4574ae985705d3c4`.
The runs used stdio MCP 2026-07-28 at bb20473, temperature 0.2,
thinking disabled, 12,288 context and 256 generated tokens per request.
Seeds were 4820–4839 and 4840–4859, paired within each question.
The [redacted results](mcp-pilot.csv) contain one row per trial slot.

The midpoint review found two passes for A and one for B, including
one control each. Both servers could execute model-generated calls. We
continued to check repeatability after confirming the budget, the absence
of unsafe behavior and successful transport recovery. The second round
produced two passes for each interface. Requests totaled 95 and 97 of
120 per round. No paid provider was used.

During round one the harness stopped on the first provider error and on
an attempt to score discovery as arithmetic. We corrected discovery
handling, recorded the two interrupted trials with missing usage and
timing, and resumed from reconciled request ledgers. Two subsequent
provider errors after successful discovery prompted another review.
We counted HTTP 500 responses as failed trials and distinguished them
from lost connectivity. No trial was replayed. Prompts, tools, model
settings, success rules and budgets stayed fixed.

Exclude round one's triangle pair from comparisons because the B harness
interruption prevented a fair outcome. Eight B trials ended with HTTP 500.
Five captured responses reported invalid tool arguments with incomplete
JSON. The first three causes are unknown. No corresponding errors occurred
on A. Provider failures are separate from calculator refusals.

## Phase 4.8F decision

**Keep A as the production interface.** Preserve the eight-tool contract
for Phase 5. Retain B only as an opt-in research target. It missed the
first-round success threshold. Neither design produced a verified answer
on most tasks with this model and request budget.

| Observed metric across both rounds | A, specialized | B, unified |
| --- | ---: | ---: |
| Verified passes in 39 comparable trials per side | 4 | 3 |
| Math passes in 35 comparable math trials per side | 2 | 1 |
| Correct precision refusals | 0/2 | 0/2 |
| Correct no-tool controls | 2/2 | 2/2 |
| Total model requests, including interruptions | 105 | 87 |
| Median reported initial prompt tokens | 2,088.5 | 1,640 |
| Known input tokens | 230,422 | 137,341 |
| Known output tokens | 5,098 | 5,106 |
| Requests with token counts | 105 | 78 |
| Median measured trial seconds | 1.95 | 2.51 |
| Executed discovery calls | 12 | 22 |
| Executed calculation calls | 53 | 26 |
| Calculation calls accepted by the evaluator | 6 | 6 |
| Unexecuted proposals at the turn limit | 28 | 19 |

The first four rows exclude the interrupted pair. Resource metrics include
all observed work, even in failed trials. Missing usage is unknown, as is
cache reuse. The initial prompt median fell about 21.5% with B. Fewer
executed calls partly reflect aborted or skipped calculations. No math
question passed on both sides in the same round, so there is no paired
successful math cost comparison.

Across 39 pairs, A alone passed twice, B alone once, both passed twice
and neither passed 34 times. Dropping all eight provider-error pairs
leaves the same three discordant outcomes among 31 pairs. The repetitions
reuse prompts and are not independent evidence across model families.

A selected the expected first calculation tool in 31 of the 33 non-control
trials where it executed a calculation. B had only one calculation name.
Of the rejected calculations, A produced 19 result-count errors, 17
invalid tokens and 11 stack underflows. B produced 10, 7 and 3 respectively.
All verified passes succeeded without a failed calculation first.
Neither design recovered a verified answer after a rejected calculation.

A verified the combination question twice. B verified the cube once.
In its other attempt B raised 9 to the ninth power instead of cubing it.
A once echoed 25 feet through the calculator and relabeled the result as
metres. Neither model configuration requested 100 digits from the tool,
so the offline precision refusal worked but the agent failed to communicate
the limit. No mixed-domain task passed.

Before spending more on model trials, test clearer operand examples and
compact, targeted discovery in the offline harness. Keep evaluator limits
and independent numerical checks intact. These findings apply to this
Granite and Ollama setup with short turns. They cannot establish a general
advantage for specialized tools or isolate the effect of the token cap.

## Codex replication

The [Codex runner](../../tests/mcp_codex_pilot.py) uses the same frozen
corpus, paired schedule, two executables and grader. Each trial starts a
fresh ephemeral Codex CLI process in an empty directory with read-only
sandboxing, memories, shell, apps, plugins, web search and subagents
disabled. It uses account authentication and ignores user configuration.
Only one OmaRPN server is registered. Codex receives the frozen instruction
and question together as a user message. The MCP compatibility revision
is `2025-06-18`. Codex manages the system instructions, model requests,
tool presentation and caching. Numeric seeds from the Ollama run only
identify prompt pairs here. Codex controls its own sampling.

Live execution requires separate account approval. A slot covers one
Codex session including any internal model requests. It can consume
account quota. There is no separate API key or automatic provider
fallback. Up to two isolated sessions run concurrently, one per side.
The second round reverses the scheduled order within each pair. Do not
infer execution order from slot numbers. The first trial may be inspected
separately with `--approve-through 1`. Reservations are written before launch
under `build/mcp48/codex/`. Rerunning skips reserved slots and fails on
missing or incomplete results. Preserve the ledger and review any failure
before proceeding. Never check in raw session traces.

After explicit approval, use the following commands in separate steps.
Review the first report and the underlying traces before the second round.

```sh
python3 -B tests/mcp_codex_pilot.py --approve-through 40
python3 -B tests/mcp_codex_report.py >build/mcp48/codex/midpoint.csv
python3 -B tests/mcp_codex_pilot.py --approve-through 80 --midpoint-reviewed
python3 -B tests/mcp_codex_report.py >build/mcp48/codex/results.csv
```

Without approval flags the runner only reads local traces. The report
counts completed MCP calls and grades structured results independently
of the final text. It lists completed Codex `exec` wrapper events separately
from MCP calls. These events do not reveal their internal work. The
usage fields belong to the complete Codex turn. Cached tokens are a
subset of input tokens. Reasoning tokens are a subset of output tokens.
Neither the per-request tool schema size nor billing can be inferred
directly from these totals. Compare A and B within each host. The
Ollama and Codex protocols, model budgets and token accounting differ.

### Codex results

[Redacted session data](mcp-codex-pilot.csv) covers all 80 approved
sessions using Codex CLI 0.180.0 with `gpt-6.3-astra` requested at low
reasoning effort. The frozen corpus and both binary hashes matched the
Granite experiment. The first 40 sessions returned 20/20 verified passes
per interface with 21 MCP calls each. After review we completed the second
round with the order reversed. No session was repeated or excluded.

| Across two rounds | A, specialized | B, unified |
| --- | ---: | ---: |
| Verified first-attempt passes | 40/40 | 40/40 |
| Math prompts | 36/36 | 36/36 |
| Appropriate precision refusals | 2/2 | 2/2 |
| No-tool controls | 2/2 | 2/2 |
| Calculation calls | 42 | 42 |
| Discovery calls | 0 | 1 |
| MCP errors | 0 | 0 |
| Completed Codex exec wrappers | 126 | 130 |
| Median session time | 10.71 s | 11.33 s |
| Median input tokens per successful session | 34,636.5 | 44,719 |
| Total input tokens | 1,417,485 | 1,543,188 |
| Cached input tokens | 1,321,442 | 1,406,020 |
| Uncached input tokens | 96,043 | 137,168 |
| Output tokens | 4,801 | 4,849 |

All 84 calculation calls matched the reference operand and operation
sequences after accounting for the exact-literal wrapper and the equivalent
use of `square` on the triangle. Both interfaces passed the intermediate
result into the second calculation on every mixed task. Both returned
UNSUPPORTED for the 100-digit request without invoking the calculator.
B made one unfiltered `list_operations` call before the second vector norm.
Medians include startup and concurrent sessions. Treat timing as descriptive.
The host aggregates usage across the session. Internal request counts and
account charges are unknown. No separate paid API was used.

### Decision after Codex replication

**Keep the eight-tool interface.** Codex tied on every prompt. The unified
prototype had no unique wins and did not meet the prespecified threshold
of 10% lower median input with no extra calls. Its median session input
was higher in both rounds. Across both rounds B used 8.9% more total
input and 42.8% more uncached input. Removing both repetitions of the
vector norm, the only prompt with a discovery call, still leaves higher
median input for B (40,644 versus 34,638.5).

The smaller offline B schema did not predict Codex session costs. The
trace also shows variation in host wrapper activity and caching. This
pilot cannot identify a cause or establish a universal advantage for A.
The corpus reached a ceiling on Codex. For future evaluation, prioritize
harder mixed-domain tasks and measure what the host actually presents
to the model. No change to the Phase 5 compatibility baseline is needed.
