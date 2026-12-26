# Evaluating the story solver

Run the maintainer benchmark from the repository root with the CLI build
dependencies and Python 3. It uses the same transport and restricted solver
as `/ask`. Ordinary builds and tests never contact a live model.

## Plan a run

```bash
bin/llm-test --solver-only --dry-run
bin/llm-test --provider ollama --url http://127.0.0.1:11434 \
  --model granite4.2:3b --cases 5 --repeat 2 --max-requests 31 --dry-run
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
can require three calls with clarification, or four with repair enabled.
Charges and provider logging can apply even on loopback.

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
  --model example:3b --all --repeat 2 --thinking off --dry-run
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

## CLI and TUI parity

Both clients use the same solver configuration. `bin/llm-test --all`
measures that solver once per case and repetition. Run `bin/test` to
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
