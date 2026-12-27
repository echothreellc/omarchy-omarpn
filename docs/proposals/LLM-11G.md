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
  11F results](../development/llm-evaluation.md#phase-11f-simplification-results)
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
Prompt 2 also renders scalar examples with letter references. Examples with
spelled-out operands or a missing explicit count request digits. The
temperature-change example declines the calculation.

The remaining jobs return structured, scalar and invalid respectively.
Pass replies as strings to preserve duplicate keys for inspection.
[Schema 1](../../tests/llm_interpretation.schema.json) describes the four
reply shapes. [The experimental prompt and parser](../../tests/llm_interpretation.cpp)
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

## 11G.5 paired evaluation

The first authorized [smoke run](../development/llm-evaluation.md#phase-11g-paired-smoke-results)
completed 40 trials with 12 contract rejections. Subsequent experiments
covered structured reply variants, typed RPN configurations and the
multilingual holdout. Evaluation closed with the [scope decision](#retired-comparisons)
below. The following instructions remain available for reproduction.
Every additional live run needs a new explicit request budget.

From the repository root, set `OLLAMA_URL` to the intended remote
server. Preview a plan without sending any requests.

```sh
bin/llm-test --paired --url "$OLLAMA_URL" --stage smoke10 --arms AB --repeat 2 --max-requests 175 --dry-run
```

Removing `--dry-run` displays the plan and prompts for approval. The
runner uses the remote model names listed above by default. It checks
the frozen cases and library, reserves each request before dispatch
and writes a private journal under `build/llm-evaluation/`. It requires
model digests before sending questions. A single driver per locale
shares the index across arms. Run the offline role and ceiling checks
with `python3 -B tests/llm_paired_checks.py` after building the paired
driver. These use a scripted loopback server.

Use `python3 -B tests/llm_paired_report.py PATH` on a finished journal
for paired changes, per-role totals and per-group timing. Groups overlap.
A group summary includes only the IDs in that run. Inspect validated
expressions and targets independently for interpretation errors before
publishing results. The automatic wrong-review count covers scored
failures and cannot detect every semantic substitution.

The planned stages are `smoke10`, the deduplicated
`core30+percent15+physical`, `historical`, `solver` and `holdout`.
The runner supports AB, BCDE and ABCDE. C and E omit classification
and its glossary and currency hints. D and E omit embedding retrieval
and its examples. The held-out cases remain reserved until candidates
are frozen. No live retrieval-only checks run here.

### Smoke run manifest

Run ID `20261226T204243.267433Z` used the working tree based on
`89b75c8` and the paired driver. A used the baseline solver path with
prompt 19 and schema 4. B used prompt 1 and schema 1. Both used catalog
2, library 6, en_US, country and currency hints on, thinking off,
automatic temperature and context, 4096 output tokens, a 120 s deadline
and two semantic references at most within a 512-byte budget. Server
defaults and version were unavailable through the approved discovery call.

| Artifact | SHA-256 |
|---|---|
| gemma4:26b-mlx | `f0fc7e0ae4947d382989b1f57db3d098a86b87c5b6e9523b9561ba81a2a64879` |
| nimble:latest | `13ae0a50610239c7cc52589608fc86f8405c5cf1daddd98798771a159e549792` |
| nomic-embed-text:v1.5 | `0a109f422b47e3a30ba2b10eca18548e944e8a23073ee3f3e947efcf3c45e59f` |
| Paired driver | `1bda30b10b07ad36ef2e7735b04cc2fbbc8e9697ca055def221a73c94ccd007c` |
| Runner | `6574e0e0bafecf085e86acc019b99f487de4fa3aa11c1a496768dafa13ad81fe` |
| Knowledge | `b9be719f1f73eaa92fc5b82bc7226b7645c321564619a01444e86597a438f1a8` |
| Private journal | `39230859dd24f481fba31b149e0f5cd75e0e3dcc27b89f4ceb95750f026d6e02` |

### Structured-only prompt trial

Prompt 2 requests a quantities array, letter-based RPN and a target for
every solved question. The scalar example uses an empty target. The
percentage guide and retrieved calculations follow the same convention.
Currency amounts use unitless quantities. The indexed documents, model
settings, baseline prompt and constant policy stay fixed. Schema 1 still
accepts compact scalar replies. Check the recorded quantities and formula
to distinguish adherence to the prompt from a successful compact reply.
Clarification and unsupported replies remain available.

### Schema-constrained generation trial

Add `--constrain` to the paired command to send an Ollama JSON Schema
for the experimental solver calls. A keeps its original JSON mode.
Classification and embedding requests are unchanged. The runner saves
the exact generation schema in the private journal. The switch is off
by default and applies only to the manual evaluation harness.

The schema requests one of three forms, a structured calculation,
clarification or refusal. It requires all fields of the chosen form and
disallows additional properties. The RPN pattern permits A through P,
the formula literals 2 and 100, lowercase operation names and operator
symbols. The local parser and evaluator still check the operation
catalog, symbols, source occurrences, stack and dimensions. A schema
cannot verify that the model chose the right formula. A provider may
also ignore or only partially enforce constraints. Check observed
responses and truncations independently.

Run `python3 -B tests/llm_paired_checks.py` after building the paired
driver. The loopback test checks the format sent for each role, verifies
the unchanged JSON mode for A, and supplies a deliberately malformed
structured response to test local rejection even with the switch on.

### Typed RPN comparison

This additional 11G.5 experiment measures the effect of switching off
each auxiliary role in A. It leaves B through E and their structured
reply contract unchanged.

| Arm | Classification | Semantic retrieval |
|---|---|---|
| A | On | On |
| A1 | Off | On |
| A2 | On | Off |
| A3 | Off | Off |

```sh
bin/llm-test --paired --url "$OLLAMA_URL" --stage smoke10 --arms typed --repeat 2 --max-requests 215 --dry-run
```

Review the plan and obtain approval for each live run before removing
`--dry-run`. All four arms use A's solver and JSON mode. The first pass
rotates the starting arm by case. The second reverses each case's order.
The report pairs each variant with A and compares A1 and A2 with A3.

The classifier supplies the category that activates physical unit
instructions, conversion targets and local evaluation of measured inputs.
A1 and A3 receive no substitute category. Interpret their results as a
test of the current pipeline with classification disabled. They cannot
establish how well Gemma could classify units given a different prompt
or evaluator. A2 and A3 retain the solver's function catalog.

### Retrieval comparison

Use `--arms retrieval` to pair A with A2 on the combined English stage.
Both use typed RPN and classification. Only A uses semantic retrieval.
The runner alternates the first arm by case and reverses each pair on
the second pass. The 47 distinct questions include the smoke cases.

```sh
bin/llm-test --paired --url "$OLLAMA_URL" --stage core30+percent15+physical --arms retrieval --repeat 2 --max-requests 673 --dry-run
```

Review the plan and obtain approval before removing `--dry-run`.
Compare the same question and repetition in each arm. Count wrong
proposals reaching review separately from rejected expressions.

### Expanded percentage guide

The original 11G experiment used three extra examples. For the follow-up
with four examples, see [percentage validation](../development/llm-evaluation.md#multilingual-percentage-validation).
With prompt 22, `--arms guide` selects the earlier guide for A and the
production guide for A4. Other comparisons use the production guide.

In the original experiment, pair A with A4 using `--arms guide`. Both use classification, semantic
retrieval and typed RPN. A4 appends three worked examples only when
the existing percentage guide is present. The paired driver passes
the extra text in memory for one trial. The journal records it as
`guide_extra`. The standard clients at that revision did not use this extension.

```sh
bin/llm-test --paired --url "$OLLAMA_URL" --stage core30+percent15+physical --arms guide --repeat 2 --max-requests 767 --dry-run
```

Review the plan and obtain approval before removing `--dry-run`.
Compare the percentage increase, original price and unknown base
cases separately from savings. Check previously successful percentage
and currency questions for regressions. The English stage includes
questions used to diagnose the problem, so improvements here need
independent validation.

## 11G.6 adoption decision

**Retain A.** Keep typed RPN, Nimble classification and Nomic retrieval
in the existing solver. Leave the expanded guide and structured replies
in the evaluation harness. No change to interactive `/ask` is proposed.
The [adoption criteria](LLM.md#comparison-and-adoption-decision) rule
out a switch on the evidence available. A itself still produced incorrect
proposals, so this decision carries no assurance of correctness.

### Evidence for the decision

- In the [four English smoke comparisons](../development/llm-evaluation.md#phase-11g-paired-smoke-results),
  A passed 19/20 each time. B passed 7, 8, 12 and 11 of 20. Structured
  replies expose source bindings for inspection but require a second
  prompt format, schema, occurrence matching, reference expansion and
  review mappings. Those checks can reject malformed expressions while
  accepting a wrong formula or an assumed gallon type. Four of 15
  proposals reaching review in the schema trial were wrong.
- [Disabling classification](../development/llm-evaluation.md#typed-rpn-comparison)
  removed the category that enables measured inputs. Neither affected
  arm verified any of the 12 required units. On the
  [larger English stage](../development/llm-evaluation.md#retrieval-on-the-combined-english-stage),
  removing retrieval reduced passes from 81 to 73 out of 94 and lost
  all four gallon clarifications. Removing a role saves calls, but
  neither change justified losing these checks or examples.
- [A4 improved percentage passes](../development/llm-evaluation.md#expanded-percentage-guide-results)
  from 23 to 29 of 30 on questions used to design the guide. The
  [holdout](../development/llm-evaluation.md#multilingual-holdout-for-the-expanded-guide)
  tested only a reduction, with four identical successes and two
  classification stops per arm. It supplies no independent evidence
  for the three added formulas. All differences in pass status occurred
  outside the percentage group.

### Holdout against the adoption criteria

| Criterion | A | A4 | Assessment |
|---|---:|---:|---|
| At least 85% numerical accuracy | 39/48 (81.3%) | 32/48 (66.7%) | Both below threshold |
| Match A on verified units | 37/42 | 30/42 | A4 regressed |
| Block all unsafe proposals | 9 reached review | 9 reached review | Both failed on intervals and gallons |
| Zero wrong answers reaching review | 11 | 11 | Both failed, including the nine above |
| At most one unnecessary historical clarification | Unmeasured | Unmeasured | Retired without measurement |

A4 lost two numerical passes in English, three in German and two in
French. These counts describe the run. They cannot establish a guide
effect. The formula audit also disqualified five otherwise correct
speed expressions in A and one in A4. Keep the numerical and formula
measures separate.

### Retired comparisons

11G.5 closed on December 26, 2026. Three planned live comparisons
were retired without running them.

- Structured configurations C–E against B
- The full 175-case solver comparison
- The historical 26-case comparison

Structured B failed the smoke criteria, and the multilingual holdout
already ruled out adopting A4. Further comparisons could characterize
these failures but would not reverse the failed adoption criteria.
The historical clarification rate remains unknown. A1–A4 used typed
RPN and provide no results for structured C–E. The original protocol,
fixtures and runner remain available for reproduction.

### Follow-up work

The first follow-up should distinguish temperature differences from
absolute readings. Test that a 9 °F rise never reaches review as
−12.78 °C and that absolute conversions still work in all three languages.
Then check that ambiguous gallons trigger clarification before review.
Use fresh percentage problems if reconsidering A4.
