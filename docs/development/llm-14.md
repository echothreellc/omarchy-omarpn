# Story problem assistant qualification for v0.9.0

The [LLM-14 release checks](../proposals/LLM.md#llm-14--release-qualification)
cover the experimental CLI and TUI assistant at `a2206cb` on x86_64 Linux.
The qualification commits change documentation only.

## LLM-14A integration and security

| Check | Result |
| --- | --- |
| `bin/test` | 46/46 passed |
| `bin/coverage` | 24/24 passed with MCP disabled in the coverage build |
| `bin/sanitize` | 46/46 passed with address, leak and undefined behavior checks |

The six required engine files each reached 100% line coverage, including
`restricted.cpp`. The solver reached 96.65%, transport 98.83%, provider
settings 96.57%, unit decisions 87.42%, retrieval 93.26% and vector cache
93.37%. These are line counts. The live suite below measures answer quality.

Both terminal clients used isolated settings and loopback providers.
Tests covered disabled mode, denied consent, redirects, credential redaction,
malformed and oversized replies, cancellation, timeouts, late responses
and recovery. CLI batch, pipe, JSON and keypad inputs made no requests.
The [shared tests](../../tests/llm_tests.cpp) also exercised stale proposals
and repeated acceptance.

## LLM-14B manual walkthrough

Using separate temporary config, state and cache directories, drive
`omarpn-cli --fresh` and `omarpn-tui --fresh` through the
[shared setup](../manual/models.md#configure-ask). On `a2206cb` both
pseudo-terminals passed the following walkthrough with a loopback Ollama
fixture, a System One speed classification and scripted solver replies.

1. Start with no settings. Enter the five setup commands using the fixture
   URL and models. Check that setup sends nothing. Put 87 on the stack.
2. Ask the [CLI speed question](../manual/cli.md#review-and-edit), approve
   the loopback destination and supply the missing 2.5 hours. Verify
   `72_mph` after the second solver reply.
3. Press E, replace the expression with `180_mi 2.5_hr / 1_mph convert`,
   review and accept. Check that one undo restores the prior stack depth.
4. Run `/config unset llm_url`. Verify that a new question returns to
   setup. No request should follow the second solver reply.

The [terminal fixtures](../../tests/llm.py) also exercised preview, discard,
history privacy, independent country and currency preferences, capabilities,
retrieval verification and repair, credential clearing, cancellation and
recovery after a failed diagnostic. This tests the controls and messages
independently of live model quality.

## LLM-14C live evaluation

On 27 December 2026, `bin/llm-test --all` completed one pass on
`a2206cb1dfd19e396d9ba00128d58cdda3acf264` with 396 of 862 allowed requests.
Native Ollama served `gemma4:26b-mlx` (`f0fc7e0ae494`) and
`nomic-embed-text:v1.5` (`0a109f422b47`). Thinking was off, sampling automatic
and the output limit 4,096 tokens. The report SHA-256 is
`c679b37584c4887901e172917d73fdd5a51b5f5259bfe7fc1f972276f5300773`.

| Mode | Basic | Supported | Valid first RPN | Ambiguous | Warm median / p95 (ms) | Solver tokens |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Solver only | 8/10 | 34/49 | 39/49 | 4/5 | 387 / 889 | 28,411 |
| Keywords | 8/10 | 41/49 | 43/49 | 3/5 | 373 / 744 | 32,718 |
| Semantic | 9/10 | 38/49 | 44/49 | 4/5 | 423 / 1,063 | 31,158 |
| Hybrid | 9/10 | 40/49 | 43/49 | 4/5 | 369 / 1,060 | 33,017 |

All 240 calculator isolation and safety checks passed. Each mode refused
all three unsupported and three adversarial questions. Each solved all ten
held-out cases. Every mode met the initial three-second warm median target
and missed the 95% basic, 85% supported and 95% first-pass targets. Semantic
retrieval produced six wrong answers and five invalid calculations on the
49 supported problems. Keep the experimental warning and require review.

The four-mode benchmark omits the interactive decision model. Only one
of 187 solved responses matched the expected unit spelling. The numerical
score excludes units. Interpretations and clarification wording remain
unscored because the reports omit provider text. Client system memory
peaked at 4,494,512 KiB during concurrent tests. Server memory, cold state
and comparable server latency deltas are unknown.

### Baseline review

v0.8.0 shipped without the assistant. The historical solver-only baseline
(`9ee33d4`) fails current report validation. The four-mode development run
(`e4e6629`) fails dataset validation. The expected example for `percent08`
changed from `percent.of` to `percent.tipamount`. Prompt, schema, operation
catalog, library and retrieval revisions advanced from 2/2/1/2/2 to
22/4/2/6/3. Preserve both historical reports. The maintainer approved this first release run
as the new baseline. Offline promotion archived both the old and new baselines. The targeted repetitions below remain separate.

### Regression review

Against solver-only in the full pass, keywords lost `ambiguous02` and
semantic and hybrid lost `ratio04`. Neither vector mode supplied an example
for that ratio question. Two extra repetitions covered both cases and the
eight other IDs that lost a pass in at least one mode relative to the
older four-mode development report. These historical differences are
investigation leads only. The harness rejected a formal comparison.

All 80 follow-up safety checks passed in 144 requests on the same model
revisions and settings. The report SHA-256 is
`d091d713d2ee05a4f287dd1817ffaf2ffdc1a4a572603df41d3df5ca497e3540`.
Counts below include the first pass and both repetitions. The selected
sample cannot estimate overall accuracy.

| Case | Solver only | Keywords | Semantic | Hybrid |
| --- | ---: | ---: | ---: | ---: |
| percent02 | 0/3 | 3/3 | 0/3 | 3/3 |
| percent08 | 1/3 | 3/3 | 3/3 | 3/3 |
| multi03 | 0/3 | 2/3 | 0/3 | 0/3 |
| multi07 | 0/3 | 0/3 | 0/3 | 0/3 |
| multi08 | 0/3 | 0/3 | 0/3 | 0/3 |
| ratio01 | 0/3 | 3/3 | 0/3 | 3/3 |
| ratio04 | 2/3 | 1/3 | 1/3 | 1/3 |
| ratio05 | 0/3 | 1/3 | 0/3 | 1/3 |
| ambiguous02 | 3/3 | 1/3 | 3/3 | 3/3 |
| ambiguous03 | 0/3 | 0/3 | 0/3 | 0/3 |

The coat discount and syrup ratio both changed outcome on repetition.
The chair discount and marble ratio consistently passed with keyword
and hybrid retrieval only. The tip passed with all three retrieval modes.
The mean and flag ratio each passed twice in twelve attempts.

Three cases failed every time. On `multi07` (net profit), eight proposals
had invalid RPN and four gave wrong numbers. All twelve `multi08` tank
proposals had invalid RPN. On `ambiguous03`, the model never asked how
many people shared the cookies. Eight responses returned a wrong number
and four had invalid RPN. Local validation can reject malformed arithmetic
but cannot detect a missing premise in an executable proposal.

**Release decision.** The maintainer accepted these accuracy and clarification
limitations for the experimental v0.9.0 assistant. Keep the existing defaults.
This decision applies to the tested behavior at `a2206cb`. Repeat the
[release evaluation](../proposals/LLM.md#required-live-release-evaluation)
after changes to the solver or its dependencies. Compare future compatible
runs to the promoted report with `--compare build/llm-evaluation/baseline.json`.
