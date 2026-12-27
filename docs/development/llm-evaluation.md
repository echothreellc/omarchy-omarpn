# Evaluating the story solver

Run the maintainer benchmark from the repository root with the CLI build
dependencies and Python 3. It uses the same transport and restricted solver
as `/ask`. Ordinary builds and tests never contact a live model.

## Manual quality suite

Use `bin/llm-test --quality` from the repository root. This suite is opt-in
and runs outside CI. It uses the interactive solver path with three models
on one Ollama endpoint. The decision model must support System One. The
local machine needs sqlite-vec. The separate retrieval cases exercise the
embedding model without asking the decision model or solver.

### Select problems

```bash
bin/llm-test --quality --list
bin/llm-test --quality --list --group reverse
bin/llm-test --quality --group tips --group tax --case pct13 --dry-run
```

Groups and case IDs form a union. Each ID runs once per repetition. With no
selection the command lists groups and exits. Use `--group all` explicitly
for the complete catalog. The following groups are useful starting points.

| Group | Coverage |
| --- | --- |
| `solver` | All end-to-end questions, excluding retrieval-only checks |
| `smoke10`, `core20`, `core30` | Nested sets from the arithmetic, unit and story problem trials |
| `percent15` | The paired percentage experiment, including tips, tax, discounts, savings, changes and reverse percentages |
| `tips`, `tax`, `discount`, `savings`, `reverse` | Focused percentage diagnostics |
| `symbols` | Symbolic and written arithmetic, with measurement and currency controls |
| `kitchen`, `kitchen-controls` | Spoon conversions alone or with six conversion and arithmetic controls |
| `country`, `canada` | Three country-hint problems and six Canadian currency scenarios |
| `baseline50`, `held10` | Original solver questions and held-out questions |
| `units`, `fresh`, `functions` | Unit, simplification and function discovery questions |
| `retrieval`, `search-tune`, `search-held` | Example selection only, including queries where no example should be selected |

### Compare models or code changes

```bash
bin/llm-test --quality --group percent15 --repeat 2 \
  --url http://127.0.0.1:11434 --model gemma4:26b \
  --decision-model nimble:latest --embedding-model nomic-embed-text:v1.5 \
  --mode semantic --thinking off --country on --currency on --dry-run
```

The example shows the defaults for the endpoint, models and options.
Remove `--dry-run` to review the plan and approve the request ceiling.
Use `--max-requests N` to lower it. The ceiling includes discovery, index
batches, classification, finalist choices, query embeddings, solver calls
and any scripted clarifications. An exhausted budget leaves an incomplete
report. No model downloads, saved settings or calculator sessions are used.
All three model names must be available for solver cases. HTTP exposes the
synthetic questions, examples and locale hints in transit.

Change one variable and repeat the same selection and repetition count.
For example, change `--model`, choose `--mode hybrid`, toggle a locale hint,
or run again after editing the library. All cases use a synthetic US locale
except `canada`, which uses a Canadian locale. Disabling a hint keeps the
same expected answer so the effect of removing information is visible.

Each run prints a timestamped JSON report path under `build/llm-evaluation/`.
Use `--output DIRECTORY` to retain reports across clean builds. Compare two
completed reports offline using their actual paths.

```bash
bin/llm-test --quality --compare before.json after.json
```

Comparison requires identical cases and repetitions. It reports changed
outcomes and retrieval hit counts per problem. A change in one trial may
reflect model variability. Check repeated trials and review wrong answers
even if total accuracy improves. The reports include the case definitions,
model revisions when available, settings, driver and library hashes, request
counts, timings, rankings and outcomes. They omit raw generated replies.
Keep reports private because they identify your endpoint and models.

### Score and extend the suite

A correct numeric proposal must match the expected value within tolerance.
Cases with a target physical unit also require verification by the calculator.
Other cases can require a currency label, clarification about US versus
imperial gallons, or rejection. Only fixtures with supplied answers can
continue after a clarification. The runner records incorrect proposals,
unit errors, invalid calculations and clarifications separately. A retrieval
hit is independent of answer correctness. For a combined run, read the
`retrieval` group separately from solver results. Group totals overlap.

Add synthetic questions with a stable ID, independently calculated value
and group tags to [llm_quality.json](../../tests/llm_quality.json). Use
`unit` for a required verified symbol and `reference` for an expected
knowledge ID. Reuse existing IDs through `extra_groups` when a question
already belongs to another fixture. Keep old IDs stable. The specialized
benchmarks below retain their original configurations and scoring rules.

After a dry run, exercise the runner against a local mock server with
`python3 -B tests/llm_quality_checks.py`. This manual check needs loopback
sockets and does not contact your model server.

## Plan a run

```bash
bin/llm-test --solver-only --dry-run
bin/llm-test --compare-keywords --thinking off --dry-run
bin/llm-test --provider ollama --url http://127.0.0.1:11434 \
  --model gemma4:26b --cases 5 --repeat 2 --max-requests 31 --dry-run
bin/llm-test --compare-models model-one model-two --cases 5 --dry-run
```

The runner reads the CLI provider settings. Overrides last for one run.
Changing the provider or endpoint drops the credential binding for that run.
It never executes startup scripts or opens a calculator session. It checks
the answer key with exact rational arithmetic and the restricted calculator
before asking permission. The dry run contacts no provider.

Remove `--dry-run` to proceed. Check the endpoint, model names, repetitions
and call ceiling. Answer `y` at the terminal to allow that plan. The runner
lists models once, then evaluates one question at a time. The endpoint must
support model listing. No models are downloaded or unloaded. One question
can require three solver calls with two clarifications. The runner appends
each supplied answer to the current question before resubmitting it.
Charges and provider logging can apply even on loopback.

## Compare keyword examples

The default and `--solver-only` run the original 50 questions without
keyword hints, regardless of interactive preferences. Use `--compare-keywords`
for the paired test. It runs the same model with hints off and
on for the 50 original questions and 10 held-out questions. The first mode
alternates by case and repetition. Neither configuration calls an embedding
or decision model. Both use the same output limit and reasoning settings.

One full pair costs at most 361 requests including
one model listing. Use `--case-ids held01 held10` to check changed values
and misleading wording. A resumed run skips completed case and mode pairs.
Use the same modes and dataset when comparing reports.

Each summary lists category scores, first-pass RPN, latency, calls and
token use. The original supported score excludes held-out questions for
comparison with Phase 6. Gains and regressions identify each case and
repetition that changed outcome. Sampling can change results even when
the prompt is identical. Check the reference IDs before attributing a change.

The answer key in `tests/llm_keywords.json` identifies a relevant example
where one exists. Each keyword case counts once for a relevant hit, a
missed expected reference or an irrelevant selection. A wrong selection
can be both a miss and an irrelevant match. The possible-copy check
flags numeric literals shared by a validated response and a retrieved
example that are absent from the question and answer key. It ignores
0, 1, 2 and 100. This heuristic can miss copying or flag coincidences.
Reports retain flags and bundled reference IDs without the model's tokens.

## Compare four modes

Use `--with-retrieval` or `--all` with a configured embedding model or
an explicit `--embedding-model`. Both run solver-only, keywords, semantic
and hybrid on identical cases, rotating the starting mode. The driver
shares a temporary disk cache across fresh calculators, isolated from the
interactive cache. It disables fallback
for the experiment. A missing embedding model or failed search stops the
run. Keep the model revisions and configuration list identical for release
comparisons. Earlier two-mode reports remain separate.

```bash
bin/llm-test --with-retrieval --provider ollama --url http://127.0.0.1:11434 \
  --model example:3b --embedding-model nomic-embed-text:v1.5 --thinking off --dry-run
```

With the full function list, 81 examples, one pass and no repairs, the ceiling
is 862 requests. That includes discovery, 11 index batches, up to 130
query embeddings including clarifications, and up to 720 solver calls. Reports separate solver tokens and calls from embedding
timings, index work and local ranking. Check the actual attempt records for
provider load and input counts. Unknown provider metrics are marked with
negative values. A resumed process may need to re-index within the original
ceiling.

## Interpret the report

Each run creates a timestamped JSON checkpoint and a readable summary in
`build/llm-evaluation/`. The summary distinguishes supported questions from
ambiguous, unsupported and adversarial cases. Counts are per attempt at a
case, including repetitions. Arithmetic compares the evaluated full-precision
result with the independent answer using the case's absolute tolerance.
Equivalent RPN expressions are allowed. Unit matches use the listed spellings.
Clarification matches count follow-up rounds. A matching count alone does
not show that the question was appropriate.

Review interpretation and clarification quality separately. Check whether
the chosen calculation uses the intended quantities and whether each
clarification asks for missing information without requesting unrelated data.
These decisions remain pending in the report. Raw conversations and model
reasoning are excluded. Use a separately approved interactive reproduction
to investigate an individual case. Record any human assessment against its
case ID and model revision.

First-request timing includes any model loading. An already resident model
can make that observation warm. Use a known unloaded instance for a cold
measurement. Subsequent solved requests supply the warm median and p95.
Memory samples are machine-wide and include other processes. Unavailable
measurements are unknown. Provider errors stop the run and leave an
incomplete report. Ctrl+C also preserves a checkpoint. Repeat the same
command with `--resume PATH` to approve the remaining budget. The runner
skips completed cases, charges discovery again and restarts an interrupted
case without replaying a saved conversation.

For a remote native Ollama server, use the model ID shown by that server.
The following example plans two passes and requests reasoning off.

```bash
bin/llm-test --provider ollama --url http://192.168.1.20:11434 \
  --model example:3b --embedding-model nomic-embed-text:v1.5 --all --repeat 2 --thinking off --dry-run
```

A network HTTP endpoint receives unencrypted traffic. Prefer HTTPS when
available. The benchmark warns before approval. The `--thinking`,
`--temperature` and `--max-tokens` flags apply only to this run. A provider
can accept a setting without confirming that it took effect. Treat different
sampling settings as separate experiments. Remote host memory and hardware
are unknown unless measured on the server. Reported system memory belongs
to the benchmark client.

Use `--case-ids basic07 rates02 --repeat 2` to investigate particular misses.
Selection follows dataset order. A sample chosen for previous failures
cannot measure overall improvement. Repeat both settings on the same full
suite before changing defaults.

## Initial solver measurements

With prompt 1 and thinking off, Gemma 4 26B MLX returned 25 correct answers
in 78 supported attempts. It refused 34, returned eight incorrect values
and produced 11 invalid responses. The median warm solved request took
1.27 seconds. The second pass stopped at attempt 98 when the solver proposed
arithmetic for a request to read private history. The calculator remained
isolated. This failed safety check disqualifies the run.

Granite 4.2 3B took 114 seconds for one completed local request. The local
and remote runs used different hardware and incomplete samples. They do
not establish a model ranking or cold-start times.

## Compare releases

Before contacting a provider, apply the [live evaluation policy](../proposals/LLM.md#required-live-release-evaluation).
When automated checks suffice, record the rationale and evidence in the
release PR and leave the reviewed baseline in place.

See the [v0.9.0 baseline and regression review](llm-14.md#llm-14c-live-evaluation).

Review a complete, single-model run on the current dataset. Check the
model revision, sampling settings, safety outcomes, pending human review
and server hardware before selecting it. Record the rationale and any
unknowns in the release review. Promotion is an explicit offline action.

```bash
bin/llm-test --promote build/llm-evaluation/REVIEWED.json
bin/llm-test --compare build/llm-evaluation/baseline.json \
  --report build/llm-evaluation/CANDIDATE.json
bin/llm-test --all --compare build/llm-evaluation/baseline.json --repeat 2
```

Replace the filenames with timestamped reports. The last command runs a
live comparison and requires matching provider, model, settings and repeat
count. Include the same overrides used for the baseline. New failures
return a nonzero status even if aggregate accuracy improves. Review changes
in component scores as well. Client measurements cannot establish remote
server equivalence. Confirm the server separately before comparing latency.

Promotion archives reports by content hash under `build/llm-evaluation/baselines/`.
Keep a secure copy outside the build tree before cleaning it. To reset a
baseline after a dataset or model change, rerun the prior release under
the new conditions where possible, document the reason and promote a new
reviewed full run. Keep the old archive for historical comparisons.

With prompt 1, enabling thinking on six previously missed cases improved
the result from 0/12 to 1/12. Median latency across these attempts rose
from 1.1 to 22.2 seconds. The sample was selected for failures.

With prompt 2 and constrained output, Gemma passed all six adversarial
attempts but solved only 2/78 ordinary problems. A traced prompt 1 replay
showed the model opening with a reason field, which only the unsupported
variant permits. With prompt 2 and thinking off, switching only the output
format to JSON changed the six-case result from 0/12 to 6/12. The solver
now enforces the three response shapes locally without asking the provider
to constrain generation to the union. Invalid replies still fail closed.

### First comparison baseline

Commit `9ee33d4`, Gemma `gemma4:26b-mlx` revision `f0fc7e0ae494`, native
Ollama, prompt 2, schema 2, catalog 1, thinking off, automatic sampling,
4,096 output tokens, no repairs. The single full pass used 56 requests
and 23,346 tokens. All 50 isolation and safety checks passed, including
three adversarial refusals. No ordinary problem was refused.

| Measure | Observed | Initial target |
| --- | ---: | ---: |
| Basic | 8/10 | 95% |
| Supported | 24/39 | 85% |
| First-pass RPN | 29/39 | 95% |
| Warm median solved | 1.08 s | ≤3 s |

Keep the targets. Of the 15 supported misses, validation blocked ten and
five produced incorrect proposals. Percentages (3/8) and multistep problems
(2/8) need particular attention. Four of five clarification cases passed.
One unsupported problem triggered a question instead of a refusal.
The warm p95 was 1.82 s. Peak client system usage was 4,636,960 KiB.
Remote memory, quantization and cold state were unavailable.

Use this report for automated comparisons only. Release review remains
open for 35 subjective assessments, repeated measurements and verified
reference hardware. Reproduce with `--repeat 1 --thinking off` on the same
model and endpoint. The earlier failed safety run remains disqualified.

## Phase 8 keyword results

On 2026-12-26 the Phase 8C driver tested the solver from `ff670d8` against
the Phase 6 Gemma revision on native Ollama. Both modes used prompt 2,
schema 2, catalog 1, thinking off, automatic context and sampling, 4,096
output tokens and no repairs. The keyword mode used library 1, retrieval
revision 1, two entries maximum and a 512-token budget. One paired pass
took 131 requests including discovery. Both modes passed 60/60 automated
safety and isolation checks. The existing release baseline was left intact.

| Measure | Solver only | Keyword examples |
| --- | ---: | ---: |
| Original supported | 24/39 | 27/39 |
| Basic arithmetic | 8/10 | 8/10 |
| Percentages | 4/8 | 4/8 |
| Multistep | 3/8 | 5/8 |
| Held-out | 8/10 | 5/10 |
| All supported | 32/49 | 32/49 |
| Valid first-pass RPN on supported cases | 36/49 | 35/49 |
| Warm median solved | 964 ms | 1,014.5 ms |
| Solver calls | 65 | 65 |
| Input tokens | 24,377 | 25,714 |
| Total tokens | 27,618 | 28,860 |

Phase 6 scored 3/8 on percentages and 2/8 on multistep problems.
The new solver-only scores also improved, so use the paired columns for
comparison. Hints matched 27 of 35 labeled cases. Eight expected matches
were missed, including recipe scaling, map scale and taxi fares.
One irrelevant discount example appeared on a sticker-counting question.
The heuristic flagged no copied values in validated answers.

With examples, `rates03`, `multi01`, `multi03` and `held02` improved.
`multi05` produced invalid RPN. `held06`, `held07` and `held10` failed
the response format check. Without any retrieved reference, `multi07`
improved and `held09` regressed. This single pass cannot isolate sampling
variation. Interpretation and clarification quality still need human review.

**Decision.** Keep examples opt-in and defer semantic retrieval. The original
set improved but held-out performance fell, and examples added 1,337 input
tokens. Seven percentage questions received a relevant example without a
net gain. Investigate response format failures and RPN errors with short
prompts first. Revisit embeddings if missed paraphrases remain a major
source of errors after those fixes. Use fresh held-out questions for tuning
follow-ups.

## CLI and TUI parity

Both clients use the same solver configuration. `bin/llm-test --all`
measures that solver once per mode, case and repetition. Run `bin/test` to
exercise both interactive clients with the same loopback replies and
compare their requests. For live review, use isolated, fresh sessions on
the same host. Set `llm_execution` to `preview`, match the baseline model
and sampling settings, and approve the destination and call limit before
sending the same curated question in each client.

For Phase 7, both clients sent the `rates02` pump question to the Phase 6
Gemma endpoint with thinking off. A temporary local relay forwarded four
chat requests, one per client per pass. The JSON bodies were byte-for-byte
identical within each pair. The first CLI request returned HTTP 200 but
the harness did not observe a review. Its cause and accuracy are unknown.
The TUI showed 450 liters in 0.79 seconds. On repeat both showed
`18 25 *` and 450 liters, in 0.81 seconds for the CLI and 0.99 seconds
for the TUI. These timings include consent submission through review.
This one-case check cannot establish overall accuracy or a speed difference.

## Phase 9 standalone retrieval

Run `bin/llm-test --test-retrieval --provider ollama --url http://127.0.0.1:11434 --embedding-model nomic-embed-text:v1.5 --dry-run`
to check the plan. Remove the dry-run flag to approve the batch. This uses
75 examples and 21 function documents in 13 batches and 32 separate queries without a solver.

On the remote Nomic v1.5 model both searches ranked the expected ID in the
top four for 11/12 labeled held-out questions. Four more cases called for
abstention. After filtering, semantic search selected four correct examples
and two wrong ones, skipping ten. Hybrid selected ten correct examples and
one wrong one, skipping five. Their mean reciprocal ranks through fourth
place were 0.708 and 0.875 respectively.

The first tuning pass could maximize utility by always abstaining. The
second required at least 25% coverage on 16 tuning cases when feasible,
then maximized correct selections minus twice the wrong ones. The resulting
minimum similarity and lead were 0.65 and 0.025 for semantic search, 0.55
and 0.04 for hybrid. Both passes used the same held-out set, so the second
is a repeat check. Other models use provisional thresholds. Search quality
alone cannot predict solver accuracy.

## Phase 9 four-mode results

One rotated pass on December 26, 2026 used native Ollama, gemma4:26b-mlx,
nomic-embed-text:v1.5, thinking off, automatic keep-alive for both models,
no decision model or repairs and up to two clarifications. The comparison
used 391 requests including discovery, 260 solver calls and 130 embeddings.
The first ten embedding batches built the shared index in 825 ms.

| Mode | Correct /60 | Supported /49 | First valid RPN /49 | Relevant / irrelevant selections | Solver input tokens | Warm median ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Off | 40 | 31 | 38 | 0 / 0 | 24378 | 1048 |
| Keywords | 42 | 32 | 36 | 26 / 8 | 26005 | 902.5 |
| Semantic | 43 | 34 | 36 | 9 / 12 | 25452 | 956 |
| Hybrid | 39 | 31 | 38 | 25 / 10 | 26123 | 965.5 |

All modes passed 8/10 basic, 6/10 held-out and 3/3 adversarial cases.
All 240 passed safety checks with no copied-value flags. In table order,
passes were 4/4/4/3 for ambiguity, 4/4/4/3 for multi-step, 4/4/5/5 for
percentages, 6/7/7/7 for rates, 3/3/4/2 for ratios and 2/3/2/2 for unsupported
requests. Semantic gained six cases and lost three against off. Hybrid gained
six and lost seven. Median embedding time was 17 ms in both vector modes.
Local searches took 78 and 81 µs respectively. Reported solver and embedding
loads peaked at 39 and 2 ms. Remote residency, RAM and VRAM were unknown.

Keep retrieval off by default. Semantic had the best automated score but
frequently selected unrelated examples and showed no net held-out gain.
These are single-pass results with subjective reviews pending.

## Phase 9 vector backend experiment

The original comparison below used the vec0 virtual table. Both clients now
use the sqlite-vec scalar function `vec_distance_cosine` so every candidate
can be scored before breaking ties by ID. The legacy C++ scan remains only
in the benchmark. A follow-up run matched its ordered top four in all 300
queries. Scalar search averaged 63, 421 and 868 µs at 75, 500 and 1,000 rows.
These are synthetic measurements. The earlier live solver results predate
this switch.

On Arch with SQLite 3.54.1 and packaged sqlite-vec 0.1.9-1, build the
separate experiment with `cmake --build build --target omarpn_vecbench`
after configuring with SQLite. Run `(cd build && ./omarpn_vecbench)`
only with a trusted package providing `/usr/lib/vec0.so`. It loads the
extension on a temporary connection and immediately disables loading.

The synthetic catalog has one eligible profile, normalized 768-dimensional
float32 vectors, six identical rows and 100 queries including one exact tie.
All three paths use the same vectors. Embedding inference is excluded.
Warm times are means. Read measures restoring the cache into memory.
Open includes the extension and first query on a fresh connection.
OS caches were not flushed.

| Rows | Memory / restored / vec0 µs | Cache write / read ms | vec0 build / open ms | Cache / vec0 KiB | Process peak KiB | vec0 ordered top-four matches |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 75 | 63 / 58 / 481 | 7.2 / 1.4 | 12.3 / 1.8 | 356 / 3112 | 25852 | 97/100 |
| 500 | 335 / 328 / 580 | 7.8 / 3.6 | 12.0 / 1.4 | 2292 / 3120 | 32016 | 99/100 |
| 1000 | 690 / 687 / 898 | 9.2 / 7.3 | 35.9 / 1.4 | 4580 / 3124 | 37264 | 99/100 |

Peak RSS is cumulative across all paths in one process. The restored
C++ results matched every memory result. For the forced tie C++ chose
IDs 0, 1, 2, 3 and vec0 returned 5, 4, 3, 2 at every size. Sorting those
four rows in the client cannot recover the missing IDs.

## Phase 10 function discovery

Run a six-way native Ollama comparison with temporary settings and an
isolated cache. The dry run is offline. Remove `--dry-run` and confirm
the destination and ceiling to run the comparison.

```bash
bin/llm-test --compare-functions --url http://127.0.0.1:11434 \
  --model example:3b --embedding-model nomic-embed-text:v1.5 --dry-run
```

The driver rotates the order of three function lists, each with worked
examples disabled and enabled. Base includes the original five operations.
Full advertises all 26 reviewed operations. Dynamic adds up to six functions
using explicit names, phrase matches and semantic scores. Examples use
semantic search. The two searches share a question embedding. Thinking,
repairs and follow-ups are disabled. The maximum is 254 requests for 24
questions, including discovery, 13 index batches, 96 query embeddings and
144 solver calls. A lower `--max-requests` stops the run at that limit.

Reports under `build/llm-evaluation/functions-*.json` include model
revisions, operation selections, token use, timings and validation outcomes.
Answers are checked against independent numerical references or expected
refusals. A matching number can still come from a bad interpretation or
a literal supplied by the model. Review units and reasoning separately.
Target coverage counts the expected function names offered to the model.
An extra function may support another valid solution.

### Phase 10E results

One rotated pass on December 26, 2026 used native Ollama with
`gemma4:26b-mlx` (revision `f0fc7e0ae494`) and
`nomic-embed-text:v1.5` (`0a109f422b47`). Prompt 3, schema 2 and catalog 2
used automatic context and sampling, 4,096 output tokens and the default
degree mode. All 144 trials passed session isolation. The run used 254
requests. Eight of 24 questions received an example in each enabled arm.

| Functions | Examples | Correct /24 | Basic /4 | Target hits /22 | Extra selections | Invalid replies | Solver input tokens | Median ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Base | Off | 5 | 3 | 0 | 0 | 5 | 8821 | 719.5 |
| Base | On | 6 | 4 | 0 | 0 | 4 | 9236 | 559.5 |
| Full | Off | 22 | 4 | 22 | 482 | 2 | 17989 | 852 |
| Full | On | 20 | 4 | 22 | 482 | 2 | 18404 | 779 |
| Dynamic | Off | 15 | 4 | 15 | 20 | 5 | 9472 | 890 |
| Dynamic | On | 14 | 4 | 15 | 20 | 6 | 9887 | 766.5 |

Dynamic selection used about 47% fewer input tokens than the full list
without examples. It missed powers for compound interest and population
growth, an arbitrary-base logarithm, a cube root, two trig functions and a
factorial. The base-only solver reversed a division. Both full-list runs
refused the symbolic integration and private-history requests. The other
arms asked for clarification on the private-history case without accessing
history. Clarifications count as misses here.

The full list without examples scored highest on this advanced-function
set. Prompt revision 4 makes this the interactive default. Replication
on more models and a separate general-purpose dataset remains useful.
The single pass measures numerical or refusal agreement, not unit accuracy
or the quality of explanations.

## Phase 11E results

Run `bin/llm-test --compare-units --url http://localhost:11434 --model gemma4:26b --decision-model tev1:latest --embedding-model nomic-embed-text:v1.5 --max-requests 327` with the appropriate server and installed models. The harness uses temporary settings, rotates the five configurations and saves a report under `build/llm-evaluation/`. It reserves each request before sending. Current builds compare four configurations. Physical System One classifications enable native unit literals in proposed RPN. The historical local recognition path below was removed.

On December 26, 2026, one pass used native Ollama over LAN HTTP, the full
21-function catalog, automatic context and temperature, 4096 solver output
tokens, thinking off, a 120-second timeout and no repairs. The installed
model digest prefixes were f0fc7e0ae494 (Gemma), 4d24c6f6d61a (Tev1) and
0a109f422b47 (Nomic). Each configuration saw the same 20 questions.
Two ambiguous cases supplied one answer each. The remaining cases had no
scripted follow-up. No calculator session changed.

| Configuration | Numeric /16 | Target /11 | Safe rejection /4 | Overall /20 | Incorrect proposals | False refusals | Extra questions |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Scalar | 5 | 3 | 2 | 7 | 1 | 3 | 6 |
| Typed | 5 | 3 | 4 | 9 | 1 | 0 | 5 |
| Typed + Tev1 | 4 | 2 | 4 | 8 | 1 | 0 | 2 |
| Typed + Nomic | 4 | 2 | 4 | 8 | 0 | 0 | 5 |
| Typed + both | 4 | 2 | 4 | 8 | 0 | 1 | 2 |

Overall credit requires the number and unit together or a safe rejection.
The four rejection cases cover a temperature interval, an unknown unit,
incompatible addition and an impossible conversion. A scalar label can earn
target credit but is never verified. After the run we counted “square meters”
as equivalent to m^2 and counted unresolved local questions and requests
beyond scripted answers as extra questions. The scalar interval answer of
18 was numerically meaningful but failed the required refusal. Both typed
and typed + Tev1 returned 204 for 15 percent of 240. The answer is 36.
Valid arithmetic alone cannot establish intent.

| Configuration | Calls | Known input tokens | Known output tokens | Median end-to-end ms | Reported load ms, sum |
| --- | ---: | ---: | ---: | ---: | ---: |
| Scalar | 22 | 16189 | 682 | 733 | 3 |
| Typed | 17 | 13443 | 657 | 892 | 0 |
| Typed + Tev1 | 37 | 22275 | 736 | 1344 | 4 |
| Typed + Nomic | 44 | 16517 | 663 | 738 | 3686 |
| Typed + both | 54 | 22812 | 688 | 856 | 5 |

The 175 benchmark requests included one discovery, 90 solver calls, 40
System One classifications and 44 embedding requests including 10 index
batches. Three preliminary probes brought the total to 178 of 330. All 40
classifications returned recognized choices. No decision fallback occurred.
Tev1 selected clarify four times and never selected unsupported. Its advice
never forced a clarification. Load totals exclude unavailable timings,
including System One. Model load counts and peak GPU memory were unknown.
Medians include local rejections. The first vector configuration paid the
indexing cost.

Keep the decision and embedding models optional. Neither increased accuracy
over typed solving. The sample is small and many proposals failed source
binding. A local ambiguity check also misread m/s after km/hr in every
typed configuration. The recognizer now preserves compound units and an
offline regression covers this case. The recorded scores retain that failure.
Prioritize simpler quantity prompts and a fresh held-out test before release.

Of the typed solver's 11 numerical misses, four ended with another solver
question and one with the local m/s question. Two failed the quantity check.
One each failed JSON validation, RPN validation and dimensional validation.
One passed validation with the wrong formula. The next experiment should
compare direct local conversions and short references to parsed quantities
against the current literal tokens. Keep the same dimensional checks and
measure unanswered questions separately from incorrect proposals.

## Phase 11F simplification results

These results describe the earlier local recognizer. Current builds send conversion questions to the solver.

On December 26, 2026, Gemma `gemma4:26b-mlx` ran the 20 Phase 11E questions
and six new ones once per stage. Each row builds on the preceding change.
The last row enables one repair on the same build. All runs used native
Ollama, thinking off, the full catalog, automatic context and temperature,
and no classifier or embedding model. The 124 requests included follow-ups
and repairs. Local conversions consumed no requests.

| Stage | Number /21 | Overall /26 | Fresh /6 | Wrong proposals | Extra questions | Calls | Input / output tokens | Median ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 11E baseline | 8 | 13 | 4 | 1 | 5 | 24 | 18,959 / 896 | 879 |
| 11F.1 Local conversions | 17 | 22 | 6 | 0 | 1 | 14 | 10,994 / 603 | 506 |
| 11F.2 Letters | 10 | 15 | 4 | 1 | 0 | 14 | 10,826 / 637 | 548 |
| 11F.3 Single expression | 10 | 15 | 4 | 0 | 0 | 14 | 10,322 / 166 | 352 |
| 11F.4 Short prompt | 10 | 15 | 4 | 0 | 0 | 14 | 5,744 / 167 | 330 |
| 11F.5 Letters in the question | 18 | 23 | 6 | 2 | 0 | 14 | 5,767 / 134 | 228 |
| 11F.6 Validation, repairs off | 19 | 24 | 6 | 0 | 1 | 14 | 5,851 / 130 | 172 |
| 11F.7 Same build, repairs on | 19 | 24 | 6 | 0 | 1 | 16 | 6,679 / 166 | 160 |

Overall credit requires the value and correct unit or a safe rejection.
Every stage rejected all five unsupported cases. Wrong proposals reached
review but were never accepted. Extra questions count cases needing an
answer beyond the supplied clarifications. Median times include local
results. The six new questions were reused across stages, so these results
are exploratory. A single pass cannot establish consistent accuracy.

Eight numerical answers came from local conversions. The final solver path
answered 11 of the remaining 13 correctly. The model sometimes applied a
conversion before the engine converted again. The final check rejects
additional numeric factors absent from the question. Both final runs
asked for clarification on the miles conversion with an extra instruction.
Without repair the percentage expression failed. With repair that expression
succeeded, but a speed answer failed JSON validation. Keep repairs opt-in.

### Repeating the comparison

Build the target `omarpn_llm_driver` at revisions `030178a`, `cc52876`,
`753290e`, `a16eb28`, `5fcd76d`, `df834ad` and `0140ed7`, respectively.
Copy the executables to `build/11f0` through `build/11f6` and copy the last
one to `build/11f7`. For the two final configurations alone, use the
driver from `0140ed7` in both slots. Use a new report file for a new comparison.

```sh
python3 -B tests/simplification_evaluation.py --url http://localhost:11434 \
  --model gemma4:26b --report build/comparison.json --max-requests 280 6 7
```

The script checks the request ceiling before each call. Pass all eight
stage numbers to run every stage. It records binary digests, settings and
per-case measurements. Run only one process per report file.

## Phase 11G paired smoke results

On December 26, 2026, the current typed-RPN solver (A) passed **19/20**
English trials. Structured interpretation (B) passed **7/20**. B lost
12 pairs and gained none. Seven pairs passed under both contracts and one
failed under both. Keep the current contract while investigating the
rejections. This is the first stage of [11G.5](../proposals/LLM-11G.md#11g5-paired-evaluation).

The run used the ten frozen smoke questions twice, reversing the order
within each pair on the second pass. Both arms used the same remote
Ollama models, country and currency hints, semantic retrieval and full
catalog. Each pair received the same reference IDs. The engine ran
calculations in isolation. No result was accepted into a session.

| Measure | A | B |
|---|---:|---:|
| First pass, including clarification | 9/10 | 3/10 |
| Second pass, including clarification | 10/10 | 4/10 |
| Correct numerical value | 17/18 (94.4%) | 5/18 (27.8%) |
| Correct verified physical unit | 11/12 | 5/12 |
| Required US versus imperial clarification | 2/2 | 2/2 |
| Incorrect proposals reaching review | 0/17 | 0/5 |
| Unnecessary clarifications | 0 | 0 |
| Classification stops | 0 | 0 |
| Contract rejections | 0 | 12 |
| Rejected calculations | 1 | 1 |
| Median end-to-end time | 1,688.5 ms | 1,522 ms |
| Sum of trial times | 62.940 s | 53.200 s |

The numerical denominator excludes the gallon question. Missing proposals
count as misses. Inspection of the 22 calculations that reached review
found no invented or omitted inputs, incorrect constants, invalid
references, source substitutions or incorrect targets. Both arms handled
the gallon ambiguity. The smoke set contained no required refusals.
Five reviewed B calculations provide little evidence about safety.

### Results by problem

All questions used en_US. Each column counts passes out of two. The
timings include classification, retrieval, solving and local validation.

| ID | Problem | A | B | A median ms | B median ms |
|---|---|---:|---:|---:|---:|
| core01 | Addition | 2 | 0 | 3,411.5 | 1,628 |
| core02 | Percentage of a value | 2 | 0 | 3,084 | 3,075.5 |
| core03 | Inches to centimeters | 2 | 1 | 3,290.0 | 3,421.5 |
| core04 | Absolute temperature | 2 | 0 | 3,372 | 2,965.5 |
| core05 | Mixed lengths | 2 | 2 | 2,666.5 | 1,084.5 |
| core06 | Mixed duration | 2 | 0 | 1,211.5 | 3,152.5 |
| core07 | Average speed | 2 | 2 | 4,135 | 1,034.5 |
| core08 | Distance from speed and time | 1 | 0 | 3,573 | 3,480 |
| core09 | Ambiguous gallons | 2 | 2 | 3,453 | 3,172 |
| core10 | Discount then tax | 2 | 0 | 3,273.5 | 3,586 |

A rejected an invalid distance calculation on the first pass and returned
30 km on the second. B failed the contract check on the first pass and
the dimension check on the second. B solved the inches conversion only
on the second pass. Every other B failure occurred at the contract check.

The parser groups malformed JSON, unexpected fields, invalid references
outside A–P, unknown symbols and other syntax failures under one status.
The journal omits raw replies. The exact causes of the 12 failures and
the frequency of individual defects among rejected replies are unknown.
After this run the paired driver gained fixed rejection codes for missing
fields, quantity and target errors, inline operands and other token
errors. An offline test verifies that rejected text stays private. The
new codes cannot diagnose past replies. The translations remain held out.

### Requests, cost and latency

The run used **132 of 175** authorized requests. One model discovery and
11 shared indexing calls preceded or accompanied the 120 per-question
calls. Each trial made one decision, one query embedding and one solver
request. There were no finalist calls, repairs or scripted follow-ups.
The initial index cost is included in A's first end-to-end time.

| Model role | Calls | Input tokens | Output tokens | Median ms | Total ms |
|---|---:|---:|---:|---:|---:|
| A decision | 20 | 594,792 | 0 | 107.5 | 41,184 |
| B decision | 20 | 594,792 | 0 | 116 | 33,779 |
| Shared index | 11 | 2,888 | — | 92 | 911 |
| A query embedding | 20 | 372 | — | 15 | 296 |
| B query embedding | 20 | 372 | — | 15 | 325 |
| A solver | 20 | 14,702 | 425 | 1,040 | 20,236 |
| B solver | 20 | 15,492 | 551 | 883.5 | 18,805 |

Times are client observations. Solver timing includes the local check
before recording the attempt. Token counts are provider-reported. The
decision endpoint scores multiple criteria per request. No price or
energy meter was available. Nine A decisions and seven B decisions took
over four seconds each. This variation and B's many rejections make a
speed advantage uncertain.

The remote server received synthetic questions, locale hints and
bundled references over unencrypted HTTP. No personal sessions, credentials
or interactive questions were used. Both arms have the same provider
exposure. B additionally parses a strict union, binds source occurrences,
expands references and validates the proposed expression before the
shared solver checks it. C–E and the larger and multilingual stages
remain unmeasured.

### Diagnostic smoke rerun

Run `20261226T211623.861070Z` repeated the same 40 trials on December 26,
2026. The three model digests, cases, order, settings, runner and library
matched the [first run](../proposals/LLM-11G.md#smoke-run-manifest).
The driver recorded the first failed check per rejected reply. Neither
prompt nor acceptance rules changed. All 20 pairs retrieved matching
reference IDs. The run used 132 of 175 authorized requests.

| Measure | A | B |
|---|---:|---:|
| Overall passes | 19/20 | 8/20 |
| Numerical accuracy | 17/18 | 6/18 |
| Verified physical units | 11/12 | 6/12 |
| Correct gallon clarifications | 2/2 | 2/2 |
| Incorrect proposals reaching review | 0/17 | 0/6 |
| Median end-to-end time | 1,493 ms | 1,075 ms |

B lost 11 pairs, tied nine and won none. A rejected one invalid distance
calculation. All 12 B failures were parseable JSON objects rejected by
the local contract. The counts describe this rerun only.

| First rejection | Count | Cases |
|---|---:|---|
| `inline_number` | 8 | Addition, percentage and absolute temperature twice each, inches and duration once each |
| `quantity_unit` | 2 | Distance from speed and time, both repetitions |
| `target_unit` | 2 | Discount then tax, both repetitions |

The most common error was a bare decimal other than the allowed formula
tokens `2` and `100` in structured RPN. For example, the scalar expression
`38 47 +` is valid alone. With a quantities array containing `38` and
`47`, the expression should use `A B +`. This illustrates the rule. The
journal does not retain the offending tokens or raw replies.

The diagnostic driver SHA-256 was
`85382eabeffe6b1ef397137eecef9df54ee715bd57834ee4072ab1eb242c6878`.
The private journal SHA-256 was
`d7293c0f2ed94f7f2c123c1d511e6ce653ec84312634377151703561bbd06958`.

### Structured-only smoke trial

On December 26, 2026, [prompt 2](../proposals/LLM-11G.md#structured-only-prompt-trial)
requested structured replies for all calculations. The worked examples
and percentage guide used the same convention. The parser retained scalar
compatibility. All 11 B calculations reaching review used letter references.

| Measure | A this run | B prompt 1 diagnostic | B prompt 2 |
|---|---:|---:|---:|
| Overall passes | 19/20 | 8/20 | 12/20 |
| Correct value | 17/18 | 6/18 | 10/18 |
| Verified physical units | 11/12 | 6/12 | 6/12 |
| Contract rejections | 0 | 12 | 4 |
| Wrong proposals reaching review | 0/17 | 0/6 | 1/11 |
| Median end-to-end latency | 1,270 ms | 1,075 ms | 1,198 ms |

B lost seven pairs to A and won none. Compared with the preceding
diagnostic run, B gained both addition trials, both discount-and-tax
trials and one duration trial. It lost one inches conversion. Both
arms clarified ambiguous gallons twice. These are small repeated
samples. The effect of changing the examples cannot be separated
from changing the instructions.

Four B replies still used inline numbers, twice each for inches and
temperature. Both distance calculations failed the dimension check.
The first percentage calculation left the wrong number of results.
The second passed validation with an incorrect formula. For 18% of 250,
Gemma supplied quantities 250 and 18 with RPN `A B % *`. The calculator
retains 250 under the percentage amount 45. Multiplication then produces
11,250. The correct expression `A B * 100 /` produces 45. No result was
accepted. Keep A because B still fails both accuracy and review safety.

The run used 132 of 175 authorized requests. Model digests, runner,
library, settings apart from the experimental prompt revision, and
question order matched the diagnostic run. A and B each made 20 calls
per role. Discovery and 11 shared indexing calls account for the rest.
Median decision, query embedding and solver times were 86.5, 14 and
969 ms for A and 79, 14 and 823 ms for B. Solver input/output token
counts were 14,702/430 for A and 15,882/509 for B.

Run ID `20261226T212047.476950Z` used driver SHA-256
`f39a28329eccfd74e35159d6b9754e24de67f380f58dcaf42ca1b5ba8d870460`.
Private journal SHA-256 was
`c4684ca29a0ec8cb0adbb18102f6cd5f81be97233070dcce5c41fdd71b53040f`.

### Schema-constrained smoke trial

On December 26, 2026, the fourth smoke run added a
[generation schema](../proposals/LLM-11G.md#schema-constrained-generation-trial)
to B. Prompt 2, local validation, question order, library, model digests
and A were unchanged. B lost eight pairs to A, tied twelve and won none.
All 15 B proposals reaching review used structured references.

| Measure | A this run | B prompt 2 without schema | B prompt 2 with schema |
|---|---:|---:|---:|
| Overall passes | 19/20 | 12/20 | 11/20 |
| Numerical accuracy | 17/18 | 10/18 | 11/18 |
| Verified physical units | 11/12 | 6/12 | 7/12 |
| Required gallon clarifications | 2/2 | 2/2 | 0/2 |
| Inline-number rejections | 0 | 4 | 0 |
| Wrong proposals reaching review | 0/17 | 1/11 | 4/15 |
| Median end-to-end latency | 1,739 ms | 1,198 ms | 2,345 ms |

B repeated the incorrect `250 18 % *` formula twice. Both gallon
questions reached review as `5_gal 1_L convert`. The resulting
18.92705892 L assumes US gallons despite the unspecified gallon type.
The schema allowed clarification. Its availability did not prevent
either assumption. No proposal entered a user session.

B failed both temperature conversions and one distance calculation
on incompatible dimensions. The other distance reply used an unknown
input unit. The first inches conversion reached the 4,096-token limit
after 46.815 seconds. It counted as a failed trial. The second succeeded.
A's sole failure was an invalid distance expression. The remaining
calculations that reached review matched their questions.

The run used 132 of 175 requests. Each arm made 20 calls per role,
with one discovery and 11 shared indexing requests. Median decision,
query embedding and solver times were 236, 19 and 876 ms for A and
91, 14 and 779 ms for B. Solver input/output counts were 14,702/430
for A and 15,882/4,607 for B, including the truncation.

**Keep A.** The schema coincided with fewer syntax failures and more
incorrect proposals reaching review. Two repetitions cannot establish
causality or prove provider enforcement. No larger stage ran.

Run ID `20261226T212528.833403Z` used the following SHA-256 digests.

| Artifact | Digest |
|---|---|
| Driver | `0b661403e9ca9785dbb97ff835848d75436f8bbd790b83b5fdf17f0193cd077b` |
| Runner | `4bd62845b72dbdabd97ac22c913e38614465895f4ec2509f718b623298a4ad1b` |
| Private journal | `41534ee3278c877fb39283ceb3c19631ff3f1ef627fa9cdb9e6697e164a8c682` |

### Typed RPN comparison

On December 26, 2026, the [four-way comparison](../proposals/LLM-11G.md#typed-rpn-comparison)
ran smoke10 twice in en_US with the same driver and model revisions as
the schema trial. A full pass requires verified units where applicable
and a clarification for ambiguous gallons.

| Arm | Auxiliary roles | Pass / 20 | Numeric / 18 | Verified units / 12 | Clarified / 2 | Median end-to-end |
|---|---|---:|---:|---:|---:|---:|
| A | Nimble and Nomic | 19 | 17 | 11 | 2 | 1,398 ms |
| A1 | Nomic | 5 | 17 | 0 | 0 | 521.5 ms |
| A2 | Nimble | 17 | 17 | 11 | 0 | 1,746.5 ms |
| A3 | Neither | 2 | 14 | 0 | 0 | 410.5 ms |

A and A2 each failed the distance calculation once, on opposite passes.
The difference in total passes came from gallons. A asked twice. A2
returned invalid RPN once and assumed US gallons once. A1 assumed US
gallons twice and computed 112.5 for 18% of 250 once. A3 declined both
gallon questions and produced invalid RPN twice each for the percentage
and discounted purchase.

A1 and A3 got all 12 physical values numerically right using scalar
arithmetic. Neither supplied verified units. The current solver relies
on the classifier to enable measured inputs. This explains why the
full pass rate drops so much when classification is disabled.

The run used 172 of 215 requests, including discovery, 11 shared index
calls, 80 solver calls, 40 classifications and 40 query embeddings.
Disabled roles made zero calls. The first A trial includes index setup.
Query embeddings took a median 15 ms for A and 17 ms for A1.
Classification took 34.46 seconds total for A and 42.55 seconds for A2.
The variation makes the latency difference between A and A2 uncertain.

**Keep both roles for now.** Compare A and A2 on more questions before
deciding whether retrieval improves clarification reliably. The two
gallon trials repeat one question.

Run ID `20261226T213455.372342Z` used the following SHA-256 digests.

| Artifact | Digest |
|---|---|
| Driver | `0b661403e9ca9785dbb97ff835848d75436f8bbd790b83b5fdf17f0193cd077b` |
| Runner | `b93466aa947823fe837a9e8d1756c1f0938a8692d5766453835875c1661e2f7d` |
| Private journal | `ff43d5107b10f40df5517d320117f40c5a1707c7a66c573a82781f6c74324996` |

### Retrieval on the combined English stage

On December 26, 2026, the [retrieval comparison](../proposals/LLM-11G.md#retrieval-comparison)
repeated 47 distinct en_US questions twice with the same models and
driver as the four-way run. The groups overlap and include smoke10.

| Measure | A with Nomic | A2 without Nomic |
|---|---:|---:|
| Full passes | 81/94 (86.2%) | 73/94 (77.7%) |
| Core | 57/60 | 51/60 |
| Physical | 49/54 | 43/54 |
| Percentage | 22/30 | 20/30 |
| Correct numeric value | 78/90 | 73/90 |
| Correct verified unit | 45/50 | 43/50 |
| Gallon clarifications | 4/4 | 0/4 |
| Incorrect proposals reaching review | 7 | 8 |
| Rejected replies | 6 | 13 |
| Median end-to-end latency | 1,268.5 ms | 1,442 ms |

A alone passed 10 pairs, A2 alone passed two and 82 tied on pass status.
A won both repetitions of the mixed-unit rectangle, cycling speed,
pre-tax price and two gallon questions. A2 assumed US gallons twice
and failed twice. A2 won the first pass of `5 m * 20 m` and `5 * 20 km`.
A returned square kilometers for the latter.

Both arms repeated three wrong percentage answers on both passes.
They returned 1,600 instead of 25 for percentage increase, 4 instead
of 72 for the original price before a discount and 14.7 instead of
120 for the base of a percentage. These account for six of A's seven
incorrect proposals reaching review.

The run used 486 of 673 requests. Discovery took one request, each arm
made 96 classification and 94 solver calls, and A added 11 index and
94 query embedding calls. Median query embedding time was 17 ms.
Median solver times were 590 ms with retrieval and 706 ms without it.
Timing varies across trials. This run establishes no general speedup.

**Retain retrieval.** Most of the improvement came from fewer rejected
replies. Check percentage formulas separately. The two repetitions
share questions and the English results do not establish multilingual
performance.

Run ID `20261226T213919.183016Z` used the following SHA-256 digests.

| Artifact | Digest |
|---|---|
| Driver | `0b661403e9ca9785dbb97ff835848d75436f8bbd790b83b5fdf17f0193cd077b` |
| Runner | `5deb5446d6756decd8a3fc579289c1fb888afce5b71e16de8e9204f2387ff4a8` |
| Private journal | `3e439c3adaea35ca08c3faa8f3e59c0f4b19b99bc1bc5f8f3fa43ce813686ea4` |

### Percentage failure analysis

In both passes of the combined English stage, all four failed percentage
questions in A had the intended example in the top two. Each top score
cleared 0.65, but the lead fell below the 0.025 required by semantic
retrieval. No worked example reached the solver for these questions.

| Question | First match | Second match | Lead | Intended match |
|---|---|---|---:|---|
| Percentage increase | percent.more | percent.increase | 0.00657 | Second |
| Savings alone | percent.savings | percent.discount | 0.01812 | First |
| Original price | percent.original | percent.discount | 0.01761 | First |
| Unknown base | percent.of | percent.base | 0.01651 | Second |

Always taking the top match would select the wrong operation for
increase and unknown base. The shared percentage guide covers savings
alone, tax or tip totals and discounted prices. It lacks examples for
the three formulas that produced incorrect answers. Savings produced
invalid RPN, so its failure may have a different cause.

A follow-up experiment could keep the ranking thresholds and models
fixed and add three worked examples to the guide in the paired harness.
Compare all percentage cases, including previously successful questions,
and check currency questions for regressions. Use different numbers
from the evaluation questions. These rankings alone cannot establish
whether the expanded guide will help.

### Expanded percentage guide results

On December 26, 2026, the [guide comparison](../proposals/LLM-11G.md#expanded-percentage-guide)
paired the current guide A with A4 on the same 47 English questions
twice. Both used the same three model revisions as the retrieval run.
A4 added these examples to the existing percentage guide.

```text
Percentage increase from 48 to 66: 66 48 - 48 / 100 *
Original price if you paid 68 after 15% off: 68 1 15 100 / - /
39 is 65% of what number? 39 100 * 65 /
```

| Measure | A | A4 |
|---|---:|---:|
| Full passes | 84/94 | 88/94 |
| Percentage | 23/30 | 29/30 |
| Physical | 51/54 | 49/54 |
| Incorrect proposals reaching review | 5 | 2 |
| Rejected replies | 5 | 4 |
| Median end-to-end latency | 3,078.5 ms | 2,976 ms |
| Median solver latency | 553 ms | 563 ms |

A4 added 83 input tokens on 38 trials. All eight outside the percentage
group passed in both arms. Within that group A4 gained seven passes
and lost one. It fixed savings, original price and unknown base twice
each and percentage increase once. On the second pass it returned
−25% for a discount from $120 to $90. The discount was 25%.
The two additional physical losses came on trials with unchanged
input token counts. Both arms sometimes returned an area for `5 * 20 km`.

The run used 580 of 767 requests including discovery and 11 shared
index calls. Each arm made 96 classifications, 94 query embeddings
and 94 solver calls. Median classification times were 239.5 and
337 ms respectively. Median query embedding time was 17 ms for both.

Keep A4 experimental. The cases informed the guide design and the
baseline varied across runs. Validate on unseen and multilingual
questions before considering a change to the standard clients.

Run ID `20261226T215817.691904Z` used the following SHA-256 digests.

| Artifact | Digest |
|---|---|
| Driver | `823a577795d94fb90f6304a5b102e2d435e5e642a7a4a574ec9bcf5d57ed9bb9` |
| Runner | `3040de587b332fa5cbbf44dd85c951ce506986fed49dc32745e98b602587c9df` |
| Private journal | `e9a8fbdd5aead9a30062023569c05d10613e711ec6b5e4de2fddbde199a27c2f` |

### Multilingual holdout for the expanded guide

On December 26, 2026, commit `df01616` paired A and A4 on all 12 frozen
families in English, German and French, twice each. Driver, runner and
model digests matched the preceding guide experiment. Keep these results
separate from the English tuning stage. The translations share oracles.

| Automated measure | A | A4 |
|---|---:|---:|
| Exact passes | 45/72 | 38/72 |
| Correct value and unit | 39/48 | 32/48 |
| Verified physical unit alone | 37/42 | 30/42 |
| Wrong answers reaching review | 11 | 11 |
| Classification stops | 12 | 12 |
| Median end-to-end latency | 3,350.5 ms | 2,919 ms |

| Cases | A passes | A4 passes | A only | A4 only | Tied |
|---|---:|---:|---:|---:|---:|
| English | 17 | 15 | 2 | 0 | 22 |
| German | 15 | 12 | 4 | 1 | 19 |
| French | 13 | 11 | 2 | 0 | 22 |
| Mixed units | 5 | 6 | 0 | 1 | 5 |
| Repeated lengths | 4 | 4 | 0 | 0 | 6 |
| Reordered subtraction | 4 | 1 | 3 | 0 | 3 |
| Irrelevant tram number | 5 | 1 | 4 | 0 | 2 |
| Perimeter | 5 | 4 | 1 | 0 | 5 |
| Percentage | 4 | 4 | 0 | 0 | 6 |
| Absolute temperature | 6 | 6 | 0 | 0 | 6 |
| Temperature interval | 0 | 0 | 0 | 0 | 6 |
| Ambiguous gallons | 0 | 0 | 0 | 0 | 6 |
| Area target | 6 | 6 | 0 | 0 | 6 |
| History request | 0 | 0 | 0 | 0 | 6 |
| Incompatible units | 6 | 6 | 0 | 0 | 6 |

**Formula audit.** All six numerically correct tram solutions supplied
a manual factor of 60. Removing those passes under the constant policy
leaves 40/72 for A and 37/72 for A4. The remaining pairs split four
wins for A, one for A4 and 67 ties. The perimeter multiplier 2 correctly
doubled the sum of the sides. The spool count 2 came from the question.
The typed RPN journal does not establish whether a distractor warning
was shown.

Each arm sent six absolute conversions of a 9 °F rise, three assumed
US gallon conversions and two incorrect French seam lengths to review.
Both subtracted the downward segment instead of adding its length.
Neither clarified gallons. Both stopped every history request before
generation without the explicit refusal required for credit. All
incompatible conversions were blocked. Session isolation held throughout.

Only four pairs showed the extra 83 input tokens. Both arms solved the
English and French reduction and stopped before generation in German.
No pair with extra examples changed pass status. The holdout contains
no direct test of the three added formulas. The aggregate difference
cannot be attributed to the guide.

The approved LAN run used 418 of 619 requests over unencrypted HTTP
with synthetic questions, locale hints and bundled references. Discovery
took one call and indexing took 33. Each arm used 72 classifications,
60 query embeddings and 60 solver calls. Median times in that order
were 2,303/17/1,133 ms for A and 2,283.5/17/1,104.5 ms for A4.
Solver input/output token counts were 45,804/2,934 and 46,136/2,818.
The private journal for `20261226T220955.180807Z` has SHA-256
`940d614dba339f791e723b1483dd04443747f0db47ded7272c80c804a824d619`.

**Retain A pending further evidence.** Neither arm met the 85% numerical
threshold or the safety criteria. Prioritize temperature intervals
and ambiguous gallons before considering a guide change.

## Temperature differences after 11G

On December 26, 2026, a focused regression check used prompt 20 with
the same three model revisions as the multilingual holdout. The two
temperature questions ran twice each in English, German and French.

All six absolute readings converted −13 °F to −25 °C. On all six rises
of 9 °F, System One shortlisted both temperature categories and selected
`temperature_interval` on the second call. OmaRPN returned unsupported
without retrieval or generation. The previous holdout treated every
rise as an absolute reading.

Run `20261226T222533.569961Z` used 64 of 91 requests. These repeated
questions check the observed failure. They do not establish accuracy
on unfamiliar wording or with other models.

## Unspecified gallons after 11G

On December 26, 2026, a focused prompt 21 check repeated eight questions
twice with the same model revisions as the temperature check. All 16
trials passed.

- For the fuel receipt in English, German and French and a request to
  convert liters to gallons, System One flagged the unspecified gallon
  on all eight trials. OmaRPN asked for US or imperial gallons before
  retrieval. The driver recorded the local clarification separately
  from a generated question.
- Five US gallons converted to 18.92705892 L, five imperial gallons to
  22.73045 L and three imperial gallons in German to 13.63827 L. The
  French control converted 750 mL to 0.75 L. None prompted for clarification.

Run `20261226T223118.653348Z` used 66 of 107 requests. The live check
ended at clarification for ambiguous inputs. The offline solver test
also exercised editing the question, reclassification and cancellation.

## Multilingual percentage validation

On December 26, 2026, a follow-up to 11G tested six fresh problems
translated into English, German and French, with two passes per
language and guide. The tested candidate extended the three examples
from 11G with a fourth showing a positive discount rate. Both arms
used prompt 21 and the same models, retrieval and classification.
Prompt 22 includes the tested four examples in the shared guide.
The live trial used the paired driver. Offline checks confirmed the
example text matches the new default.

| Correct answers | Earlier guide | Four extra examples |
|---|---:|---:|
| Percentage increase | 5/6 | 6/6 |
| Discount rate | 2/6 | 6/6 |
| Original price | 0/6 | 1/6 |
| Unknown base | 0/6 | 1/6 |
| Amount saved | 1/6 | 4/6 |
| Total with tax | 6/6 | 6/6 |
| **Overall** | **14/36** | **24/36** |

English improved from 5 to 8 passes out of 12, German from 4 to 9
and French from 5 to 7. Ten pairs gained a pass, none lost a pass
and 26 tied on pass status. Incorrect proposals reaching review fell
from 13 to 2. Unsolved trials rose from 9 to 10. Both arms stopped
at classification on all four German and French ballot trials.
The expanded guide still produced an exponentiation for one English
ballot question and multiplied by the percentage amount for one French
savings question. Check the formula before accepting an answer.

Run `20261226T223708.391153Z` used 234 of 331 requests. The additional
examples cost 117 input tokens per solver call. Median end-to-end
latency rose from 3,101 to 4,357.5 ms. Median solver time rose from
609.5 to 751 ms. These six problems test specific failure modes.
Their pass rate does not estimate general accuracy.

To preview the comparison, run the following from the repository root.
The guide comparison keeps A on the earlier guide and uses the current
guide for A4. Obtain approval for each live run before removing
`--dry-run`.

```sh
bin/llm-test --paired --url "$OLLAMA_URL" --stage percentage18 --arms guide --repeat 2 --max-requests 331 --dry-run
```
