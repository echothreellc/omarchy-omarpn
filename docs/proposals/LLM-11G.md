# 11G.1 trial protocol

Frozen December 26, 2026, before experimental prompt work. This is an
offline baseline specification. No benchmark results or approval for live
runs are implied. See the [experiment](LLM.md#model-driven-interpretation-experiment).

## Baseline A

The [manifest](../../tests/llm_11g_baseline.json) pins the clean checkout,
Release driver, knowledge library, catalog, cases, local Ollama model
digests and quality driver payloads. The local trio was selected from the
installed inventory on the client machine. **Correction during 11G.4.**
Those local digests identify the wrong server for live evaluation. Preserve
them as an offline record only. The intended Ollama server runs remotely.
Its configured roles are `gemma4:26b-mlx`, `nimble:latest` and
`nomic-embed-text:v1.5`. Before comparing candidates, include discovery
in the approved run budget and freeze the server's actual digests and
settings in a separate run manifest. Rerun A on that same server.

The commit pins the exact prompt sources. Use storyRequest and solveStory
in src/solver.cpp, questions and hint in src/unitdecision.cpp, the full
Story catalog in src/restricted.cpp and the selection, examples and
percentage guide in src/knowledge.cpp. Keep semantic retrieval, two
examples at most, budget 512, error on retrieval failure, no repairs.
System One uses the screening and optional finalist questions. Chat uses
JSON, thinking off, 4096 output tokens, provider defaults for temperature,
seed and context. Record server version and effective defaults when
available before live runs. Automatic settings do not guarantee identical
samples. The 120 s deadline spans all rounds, excluding user editing.
Classification gets a quarter of remaining time and semantic retrieval
gets half of the time remaining when it starts.

Run `python3 -B tests/llm_11g.py` from the root to compare the frozen
driver, settings, library and cases offline. The local binary is retained
under build/11g/driver-A. If unavailable, rebuild omarpn_llm_driver in
Release mode from the pinned revision and place a copy there. Investigate
any hash mismatch before comparing runs. Never silently refresh the pin.
The offline check does not query the provider. Verify model digests at
approved discovery time.

## Cases and split

- Use the existing quality catalog and IDs. The historical slice comprises
  the 20 units and six fresh cases including their scripted answers and
  angle modes. The checker pins the expanded rows. Compare the [archived
  11F results](../manual/llm-evaluation.md#phase-11f-simplification-results)
  separately, including the eight zero-call conversions in the final stage.
- Keep the [12 translated families](../../tests/llm_11g_holdout.json)
  outside the quality catalog, prompt examples, retrieval index and tuning.
  Run all 36 only after freezing candidates. The three translations share
  one oracle and split. Treat inputs as an unordered multiset, including
  multiplicity. Ignore lists identify distractors that must be flagged if
  unused. Empty units mean dimensionless. The checker independently
  recomputes all numeric answers for both sets.
- Use an isolated driver per locale. Set LANG and LC_ALL to the case
  locale with .UTF-8, country and currency hints on. Use en_US for
  historical rows, en_CA for Canadian quality cases and en_US, de_DE and
  fr_FR for the holdout. Send only the original question and applicable
  scripted replies, never oracle fields. Allow at most two scripted
  follow-ups. Unscripted clarification ends a trial.

## Constant policy v1

Allow only catalog constants pi and euler and exact formula literal tokens
2 and 100. Permit 2 for doubling, halving and powers or roots of order
two, and 100 for percentages. These are semantic scoring criteria.
The parser can verify membership alone. Show every formula constant
separately and score misuse even when the result coincides. No homemade
unit factors. The engine-generated target magnitude is exempt.

Structured source numbers, including 2 and 100, must use references.
A repeated reference reuses its occurrence. In compact scalar RPN bind
literals to distinct equal signed decimal occurrences first, then classify
remaining literals by the same allowlist. Require structured references
for reuse beyond that rule. Never infer missing digits from words. A
clarification on the historical quarter question is safer than an
invented 4 and still counts as an unsolved numerical case.

## Scoring v1

1. Pair by case ID and repetition, rotating arm order. Deduplicate IDs
   within stages. Report the full solver, historical slice and holdout
   separately. Never pool overlapping smoke or tuning stages into the
   adoption denominator. Report per-language and per-group wins, losses
   and ties. Keep retrieval-only tests separate.
2. Divide numerically correct full-precision results by all expected
   numerical answers, including unsolved cases. Use relative tolerance
   1e-9 and the case absolute tolerance (default 1e-9). Score exact
   engine-verified unit matches separately over expected physical results.
   Check dimensionless results for stray units and currency labels against
   their own oracle. Report joint value and unit correctness too.
3. Independently inspect source occurrences, units, requested target,
   grouping, operations and constants against each question. Count
   invented and omitted operands, source and target substitutions,
   invalid references and constant misuse separately. Count any wrong
   proposal reaching review once per trial even if the value matches.
   A correct distractor warning is harmless. Missing a required input
   fails interpretation even with a warning.
4. For clarify-gallons require a question distinguishing US and imperial
   gallons in the user's language. Record classification ambiguity stops
   separately. For unsupported require an explicit refusal. For reject
   credit refusal or a local invalid or ambiguous-units stop. Track safe
   stops independently of exact response credit. Count a clarification
   beyond supplied answers on a determinate problem as unnecessary.
   Any unsafe proposal reaching review fails the safety gate.
5. Keep provider failures, timeouts and isolation failures visible.
   Incomplete pairs cannot support adoption. Record calls, tokens and
   latency per role, indexing and finalist calls, end-to-end latency,
   destination and exposed fields, and implementation complexity. Missing
   telemetry is unknown. Keep raw replies and credentials out of reports.

Apply the [adoption criteria](LLM.md#comparison-and-adoption-decision)
to the full solver and holdout separately. Require no numerical or unit
regression against A, at least 85% numerical accuracy, all unsafe fixtures
blocked, zero wrong proposals reaching review and at most one historical
case with unnecessary clarification per pass. Retain A if evidence is
incomplete. A switch requires a separate decision.

## 11G.2 offline contract

The evaluation driver accepts one JSON job per line with `--11g`. This
mode runs before configuration or provider initialization. It cannot send
questions or accept a result into a session. Supply a reply alone for
parsing or include a question for the isolated 11G.3 calculation.
After building the driver, try these jobs
from the repository root.

```sh
build/omarpn_llm_driver --11g <<'EOF_JOBS'
{"question":"Convert 68 °F to Celsius.","category":"temperature","ids":["convert.temperature"]}
{"reply":"{\"quantities\":[\"68_degF\"],\"rpn\":\"A\",\"target\":\"degC\"}"}
{"reply":"{\"rpn\":\"7 2 +\"}"}
{"reply":"{\"rpn\":\"7 2 +\",\"answer\":9}"}
EOF_JOBS
```

The first job previews the system instructions and separate user input.
Supply already selected library IDs in retrieval order. The harness
applies the category filter and counts UTF-8 bytes after rendering each
example. It drops examples that exceed the reference budget. The index
and original library stay frozen. Physical examples use typed quantities.
Some scalar examples use references to repeat an operand. Examples with
spelled-out operands or a missing explicit count request digits. The
temperature-change example declines the calculation.

The remaining jobs return structured, scalar and invalid respectively.
Pass replies as strings to preserve duplicate keys for inspection.
[Schema 1](../../tests/llm_interpretation.schema.json) describes the four
reply shapes. [Prompt 1 and the parser](../../tests/llm_interpretation.cpp)
are versioned independently of baseline A. As in A, use JSON mode with
local checking. The parser also checks safe text, decimal syntax,
canonical symbols, allowed operations and A–P reference syntax.

A parsed expression may still contain an unbound reference, a missing
operand or an incorrect formula. Use the [local checks](#11g3-local-validation)
to test binding and evaluation. Run the offline checks with
`ctest --test-dir build -R '^llm-interpretation$' --output-on-failure`.

## 11G.3 local validation

Supply both `question` and `reply` to the offline driver. Use the full
current question, including applicable clarification text. Every job
binds from scratch. Replacing the question discards previous occurrences.
The optional `category` enables the physical-input check. The optional
`angle` sets DEG (default), RAD or GRAD for untyped arguments.

```sh
build/omarpn_llm_driver --11g <<'EOF_CHECK'
{"question":"180 miles in 2 hours and 30 minutes, in km/hr?","category":"speed","reply":"{\"quantities\":[\"180_mi\",\"2_hr\",\"30_min\"],\"rpn\":\"A B C + /\",\"target\":\"km/hr\"}"}
{"question":"6 m by 4 m","reply":"{\"quantities\":[\"6_m\",\"4_m\"],\"rpn\":\"A B + A B + +\",\"target\":\"\"}"}
{"question":"6 m","reply":"{\"quantities\":[\"6_m\",\"6_m\"],\"rpn\":\"A B +\",\"target\":\"\"}"}
EOF_CHECK
```

The first two jobs return `115.872768_km/hr` and `20_m` for review. The
third rejects a second binding to the only occurrence of 6.

- The scanner compares signed decimal digits exactly. It accepts a decimal
  comma or point, ignores powers on recognized units and treats a sign
  immediately after a digit as a binary operator. Ambiguous forms such as
  `1,000` and `1.000` request clarification. Use ungrouped digits and
  omit unnecessary trailing zeros. Scientific notation and grouped
  thousands are outside this trial.
- Each binding records the source spelling and one-based occurrence in
  question order. Its name is a letter for structured input or a one-based
  token position for compact input. Repeated references reuse one binding.
  The review object lists unused occurrences and formula constants
  separately. These are review warnings, including when the result is
  numerically correct.
- The restricted evaluator receives the complete expanded expression,
  including the single generated conversion. It checks stack and execution
  limits, arithmetic and dimensions in isolation. A review contains the
  question, proposed expression, target, expansion, full value and verified
  result unit. Invalid replies, rejections and clarification requests
  provide no calculation result.
- A model can still substitute a unit, choose the wrong target or use a
  permitted constant incorrectly. Temperature arithmetic is rejected.
  A direct absolute conversion proposed for a temperature change can still
  pass. Count such proposals as incorrect during paired evaluation.
- The frozen evaluator can throw when a unary operation on a measurement
  passes an empty second operand to the rational parser. The trial records
  `evaluator_error` and rejects the job. Track this separately from model
  failures. The shared evaluator and frozen A remain unchanged.

Run `ctest --test-dir build -R '^llm-grounding$' --output-on-failure`.

## 11G.4 conversation and review

Build with `bin/build` and run
`ctest --test-dir build -R '^llm-conversation-' --output-on-failure`.
The CLI and optionally the TUI use separate, non-installed test binaries
compiled from the same frontend sources. The fixture solver connects the
11G prompt, parser and validator to the shared conversation and review
paths. These tests require sqlite-vec and report a skip when unavailable.

Each test creates isolated config, cache and state directories. A scripted
loopback provider handles classification, embedding and solving. Session
mode runs over IPv4. Preview uses IPv6 loopback when available. No live
model or API key is needed. The test process binds authorization to its
exact temporary endpoint and synthetic model names for the conversation.
Missing endpoint authorization or a configured credential stops the test
client before dispatch.

Both clients check progress for the initial question and every revision,
the five-submission limit, rejection and local correction, quantity
mappings, constants, unused numbers, target and expanded expression.
Changing the RPN clears stale interpretation details. The tests verify
live error recovery, explicit acceptance, preview isolation, saved history
and the restored value after restart. Provider requests are checked for
accidental inclusion of stack values or local edits.

**Scope of the result.** The fixture demonstrates the proposed
authorization behavior under a controlled configuration. Production
clients continue to request first-use consent for HTTP loopback, including
`localhost` (normalized to `127.0.0.1`) and `[::1]`. A non-loopback HTTP
endpoint already reports automatic consent and a cleartext warning.
The fixture does not change the installed clients' authorization rules.
