# Story problems in the CLI and TUI

**Current implementation.** The 11F English recognizer has been removed. For physical System One categories the solver identifies measurements directly in RPN and the engine performs conversions. The [11G recommendation](LLM-11G.md#11g6-adoption-decision) retains the current solver. The restricted evaluator, shared solver and [terminal provider diagnostics](../manual/models.md) are available. The [interactive CLI](../manual/cli.md#ask-a-question) supports questions, clarification and editable review. The [TUI](../manual/tui.md#ask-a-question) uses the same solver and accepts with Enter. Follow the [roadmap](../../ROADMAP.md#optional-story-problem-assistant). Commands, defaults and limits below are candidates for testing.

A user asks a question in ordinary language. A model proposes a short calculation, OmaRPN evaluates it privately, and the user decides whether to push the result. The user can check the interpretation even when the arithmetic is correct. The desktop, batch modes and calculator library need no model or network service.

See [security risks and mitigations](#security-risks-and-mitigations) for the threat model and release checks.

**Availability requirement.** OmaRPN must remain usable when every AI component is disabled, missing, misconfigured or failing. Test startup, ordinary calculations, preference repair, session save and restore, and shutdown with an unreachable provider and a broken cache. Keep failures local to the affected request. Never wait for a model to exit the calculator.

## Keep requests simple for local models

Give each request one task. The solver translates the question into RPN. OmaRPN validates the reply, performs the arithmetic and manages session state.

Keep prompts short and direct. Use flat JSON with only the fields needed for the reply. Include a short worked example when it helps with the specific calculation. Keep optional reasoning off the critical path.

Before adding instructions, fields or examples, compare accuracy, refusals and latency on a local model against the [solver baseline](../manual/llm-evaluation.md#first-comparison-baseline).

## How `/ask` works in the CLI and TUI

Both clients share the same pipeline. This example uses one native Ollama endpoint
(`http://OLLAMA_HOST:11434`), semantic retrieval, solver thinking off
and session execution. HTTP sends question data unencrypted. Interactive `/ask` requires all three model roles and semantic or hybrid retrieval. Individual diagnostics and benchmark configurations remain independent.

| Role | Example | What it receives and returns |
| --- | --- | --- |
| Decision | `nimble:latest` | Check plain arithmetic and score unit categories in one `/v1/systemone` request. Compare multiple finalists in a second request. Only the selected hint reaches the solver. |
| Embedding | `nomic-embed-text:v1.5` | The latest question becomes a query vector. OmaRPN searches the local SQLite-vec index for worked examples and discards the query vector. |
| Solver | `gemma4:26b-mlx` | Instructions, the original question, available operations and any unit hint or examples. It returns RPN, a clarification question or an unsupported response. |
| Calculator | OmaRPN | The restricted evaluator checks the proposed expression and units on an empty, isolated stack. Only explicit acceptance can change the session. |

```text
/ask QUESTION
      │
      ▼
Nimble · check plain arithmetic and score 19 options
      ├── Plain arithmetic ≥ 0.90 ──► No units used, proceed to Nomic
      ├── Unspecified gallon > 0.75 ──► Ask US or imperial and restart
      ├── Multiple finalists ──► Choose among finalists
      ├── Temperature interval ──► Unsupported, stop before retrieval
      ├── No clear category ──► Edit question and restart at Nimble
      └── Unit category or no units used
      │
      ▼
Nomic · embed the current question
      │
      ▼
OmaRPN · build prompt with examples
      │
      ▼
Gemma · propose RPN
      ├── Clarification or unsupported ──► Edit question and restart at Nimble
      ▼
OmaRPN · validate and evaluate locally
      ├── Invalid RPN ──► Edit RPN locally and revalidate
      ▼
Review the complete expression and result
      ├── Enter ──► Accept once in session mode
      ├── E ──────► Edit locally, revalidate and review
      └── Esc ────► Discard
```

Every `/ask` request uses a configured solver, including conversion questions.
OmaRPN sends the original question without identifying units or replacing
measurements. To keep a conversion local, enter an explicit expression such
as `36_km/hr 1_m/s convert` at the calculator prompt.

### A speed calculation from question to review

```text
/ask A car travels 180 miles in 2 hours and 30 minutes. What is its average speed in kilometers per hour?
```

If speed wins, Gemma receives the speed category and a glossary of speed,
distance and time units. Entries include `mile = mi`, `hour = hr`, `minute = min` and
`kilometers per hour = km/hr`. A separate list of target choices includes only speed symbols. Nomic embeds the question for example retrieval.
OmaRPN sends the original question with the reviewed function catalog and
any hints. The solver describes each input and returns the requested output
unit separately from the arithmetic. For example, it might return

```json
{
  "interpretation": "Divide 180 mi by 2 hr plus 30 min converted to hours. Convert mph to km/hr.",
  "rpn": "180_mi 2_hr 30_min + /",
  "target": "km/hr"
}
```

OmaRPN checks the target symbol, appends `1_km/hr convert` and evaluates the
complete expression on the isolated stack. Review shows the expression that
will be recorded on acceptance.

```text
Question: A car travels 180 miles in 2 hours and 30 minutes. What is its average speed in kilometers per hour?

RPN: 180_mi 2_hr 30_min + / 1_km/hr convert

Result unit: kilometers per hour (km/hr)

Answer: 115.872768_km/hr

Check whether the calculation answers your question.

Enter Accept • E Edit RPN • Esc Discard
```

Check the arithmetic with
`./build/omarpn-cli --no-config '180_mi 2_hr 30_min + / 1_km/hr convert'`.
The engine checks dimensions and applies conversion factors. Verify that the selected measurements and formula match the question.

In `session` mode Enter pushes the result with its calculated unit, adds one undo
step and records the reviewed expression in results and command history.
The question, revisions and model commentary stay out of saved
sessions and command history. In `preview` mode there is no acceptance action.
Local edits never go to a model.

### Requests per question

These counts assume all three models above, a ready index and successful calls.
The initial question and up to four revisions count as five interactive rounds.

| Path | Decision | Embedding | Solver | Total |
| --- | ---: | ---: | ---: | ---: |
| Calculator expression outside `/ask` | 0 | 0 | 0 | 0 |
| Classification stops | 1–2 | 0 | 0 | 1–2 |
| One proposal | 1–2 | 1 | 1 | 3–4 |
| One answered solver clarification | 2–4 | 2 | 2 | 6–8 |
| Two answered solver clarifications | 3–6 | 3 | 3 | 9–12 |
| Four answered solver clarifications | 5–10 | 5 | 5 | 15–20 |
| Edit, accept or discard an existing review | 0 | 0 | 0 | 0 |

For example, “I drove 180 miles. How fast was I going?” needs elapsed time.
The user adds the elapsed time to the prefilled question. OmaRPN sends
the revised question through classification, retrieval and solving again.
Earlier drafts and solver messages stay out of the new request.
Building or refreshing the index can add embedding batches for bundled
references. Use [request inspection](#request-inspection) to check a conversation.

The historical [Phase 11F comparison](../manual/llm-evaluation.md#phase-11f-simplification-results)
measured 19 correct numerical answers out of 21 (90.5%) with Gemma alone,
including eight local conversions. These scores predate removal of the recognizer. The solver handled 11 of the remaining
13 correctly. The earlier five-way comparison used Tev1 before simplification.
Repeat the comparison with Nimble and Nomic on the simplified pipeline
before drawing conclusions about their combined benefit.

## Setup

Both clients use the [shared terminal preferences](../manual/sessions.md#configuration-commands).
Before sending anything, interactive `/ask` checks the URL, three model names
and vector retrieval mode. Incomplete settings open an editable setup view
with this local Ollama example.

```text
/config set llm_provider ollama
/config set llm_url http://localhost:11434
/config set llm_model gemma4:26b-mlx
/config set llm_decision_model nimble:latest
/config set llm_embedding_model nomic-embed-text:v1.5
```

Accept one LLM setting command at a time using the normal configuration
validation and persistence rules. Keep instructions visible while editing.
Esc or successful completion returns to the calculator. Leave the interrupted
question unsent and keep setup input out of command history.

For direct OpenAI access, supply an available Chat Completions model and set the secret in the environment before launching the terminal client. Replace the placeholder below.

```text
/config set llm_provider openai
/config set llm_url https://api.openai.com/v1
/config set llm_model MODEL_NAME
/config set llm_decision_model CLASSIFIER
/config set llm_embedding_model EMBEDDING_MODEL
/config set llm_api_key_env OPENAI_API_KEY
```

The key is optional for unauthenticated servers and required for OpenAI. Read the named variable at request time and use [Bearer authentication](https://platform.openai.com/docs/api-reference/authentication). Never accept a literal key in a command. Reject invalid variable names, missing or empty configured secrets and header control characters before connecting. Show only the variable name and whether it is set. Never log headers, credentials, raw error bodies or request text.

To request a specific context size from native Ollama, add `/config set llm_context_size 16384`.

### Proposed preferences

| Key | Default | Meaning |
| --- | --- | --- |
| `llm_execution` | `session` | Accept reviewed RPN into the current session or use `preview` for private evaluation only. |
| `llm_url` | unset | Base URL, including any provider prefix. Unset to disable. |
| `llm_model` | unset | Solver model name. Unset to disable. |
| `llm_provider` | `openai` | OpenAI-compatible Chat Completions or native `ollama`. |
| `llm_api_key_env` | unset | Environment variable holding the endpoint credential. |
| `llm_context_size` | `auto` | Total context budget in tokens. A positive integer sets an explicit budget. |
| `llm_max_tokens` | `4096` | Maximum generated tokens per solver response. |
| `llm_timeout` | `120` | Seconds shared across all calls in one submission, including clarification. Pause while waiting for user input. |
| `llm_temperature` | `auto` | Provider default. Allow 0 for models supporting low-temperature sampling. |
| `llm_keep_alive` | `auto` | Native Ollama solver residency after a request. |
| `llm_decision_keep_alive` | `auto` | Native Ollama classifier residency. |
| `llm_embedding_keep_alive` | `auto` | Native Ollama embedding model residency. |
| `llm_thinking` | `auto` | Solver reasoning request. Choose `auto`, `on` or `off`. |
| `llm_decision_thinking` | `auto` | Current default. Phase 11 proposes `off` for classification where supported. Honor explicit choices and preserve `auto` elsewhere. |
| `llm_decision_model` | unset | Required /ask classifier on the configured server. |
| `llm_embedding_model` | unset | Required /ask retrieval model on the configured server. |
| `llm_retrieval_mode` | `semantic` | Choose `semantic` or `hybrid` for `/ask`. |
| `llm_retrieval_fallback` | `off` | On embedding failure, continue without examples (`off`), use local `keywords` or stop with an `error`. |
| `llm_retrieval_count` | `2` | Positive integer limiting reference entries per question. |
| `llm_retrieval_budget` | `512` | Positive integer limiting prompt tokens for retrieved references. |

Start with one endpoint. Auxiliary models inherit its provider and credentials. Clear credential and auxiliary bindings on endpoint or provider changes. Report when the saved credential name was cleared. `/llm models` shows the provider, API endpoint and model roles. Mark missing values as “not configured”. If the endpoint is missing, show setup instructions after a blank line and make no request. Otherwise fetch the available models immediately, even without a solver, and separate the list from the settings with a blank line. Public tests require single-use consent. Neither action authorizes personal questions. Require explicit reconfiguration before reuse. Bind consent to the destination and model names, including changes from config reload. Never fall back to a cloud provider. A future multi-server design would need separate credentials and consent for each destination.

No network activity on startup, preference changes, completion or help. Respect `--no-config` and the existing `--fresh` preference behavior. Keep `/llm status` local. Show destination, models, budgets and credential status. Optional `/llm models` and `/llm test` explicitly contact the server, with a fixed public arithmetic example for the test. Never pull models automatically.

### Providers and context

- Append `/chat/completions` to the OpenAI-compatible base. Send model, messages, a supported output limit and nonstreaming JSON. Prefer a strict response schema where supported. Validate the response locally even with schema enforcement. Use the [Chat Completions API](https://platform.openai.com/docs/api-reference/chat/create) with `max_completion_tokens` for OpenAI. Document compatibility differences for other servers.
- Append `/api/chat` to the native Ollama base. Use [format, stream and options](https://docs.ollama.com/api/chat) with streaming off, `format: "json"` for the solver, strict local response validation, `num_predict` and an explicit `num_ctx` when configured. Omit optional sampling and thinking controls in auto mode.
- [Ollama's OpenAI-compatible endpoint](https://docs.ollama.com/api/openai-compatibility#setting-the-local-context-size) leaves context allocation to the server. An explicit budget there only limits what OmaRPN sends. Check the actual allocation with [ollama ps](https://docs.ollama.com/context-length).
- In auto mode leave allocation to the server. Use known model limits when available and a compact prompt otherwise. Label estimates as estimates. Reserve output and message overhead before adding examples. For 8,192 tokens with 4,096 reserved for generation, fewer than 4,096 remain for instructions, question, examples and clarification. Drop optional examples first. Never silently truncate the question or rules. Reject impossible budgets and explain context overflow or truncated output. Keep independent byte limits even when token counts are unknown.

### Reasoning controls and status

Both terminal clients share these preferences. For example, request reasoning for the solver and disable it for a short classification task when both models support those choices.

```text
/config set llm_thinking on
/config set llm_decision_thinking off
/llm status
```

Set either preference to `auto` to omit that role's reasoning parameter and preserve the provider default. A disabled decision model keeps its preference inactive. Embeddings never receive a reasoning parameter.

Use [Ollama's thinking controls](https://docs.ollama.com/capabilities/thinking) with boolean `think` where supported. Some models accept effort levels only. For [OpenAI-compatible chat](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/create), map `off` to `reasoning_effort=none` only where supported. Map `on` to a documented enabled level for the model and report the exact value. Low effort does not establish that reasoning is disabled. Reject known unsupported explicit settings for the active role and suggest `auto`. Surface provider rejections without silently retrying with different settings.

Example local status before any request:

```text
Role       Model            Requested   Sent       Effective
Solver     gemma4:26b-mlx   auto        omitted    Provider default (unknown)
Decision   tev1:0.8b        auto        omitted    Provider default (unknown)
Context    16384            Max output  4096
```

Show the last sent parameter and effective mode only for the current configuration. Distinguish requested settings from provider-confirmed behavior. Mark unconfirmed behavior unknown even when the server accepted the request. Never display, persist or feed reasoning traces to the evaluator. Parse only the final answer. Keep aggregate token counts where available. Apply response limits to the whole reply and report truncation separately from invalid RPN.

### Capability discovery

Use `/llm capabilities` to show the last known evidence per endpoint, model revision and role. List JSON mode, schema constraints, reasoning controls, context limit, embeddings and tool support. Distinguish advertised, verified, explicitly unsupported and unknown. Separate the advertised maximum context from current allocation. Tool support is informational only. Never grant tool access.

Keep the report local. Offer `/llm capabilities test` for consented probes using small public fixtures, with call count and potential cost shown first. Never probe on startup. Check actual response shapes and mark only the behavior observed. A successful request alone cannot prove schema enforcement or reasoning mode. Treat authentication errors and timeouts as inconclusive. Invalidate evidence on provider, URL or model revision changes. Test stale and contradictory metadata.

### Session usage

`/llm usage` reports request counts and provider-reported input and output
tokens per model name and in total for the active session. Count dispatched
calls, including embedding batches, errors, cancellations and diagnostics.
List discovery requests separately. Distinguish missing and partial token
counts from reported zero. Keep counters in memory across configuration
changes and session switches. The command makes no requests, stores no
prompt or reply text and leaves inspection state unchanged.

### Request inspection

`/llm inspect on` arms the next interactive request only. Warn that the screen and terminal scrollback may expose question text. Use `/llm inspect` to view that request's sanitized prompt, retrieved reference IDs, proposed tokens, validation errors, aggregate usage, model settings and time spent loading, retrieving, generating and validating. Mark unavailable measurements unknown.

For `/ask`, one armed inspection covers the initial call, all submitted revisions. In Phase 11 include the sanitized decision request, validated response, elapsed time, token usage and whether the hint was used, ignored or unavailable. Record a bounded error category for malformed replies. Append each attempt to the same report and aggregate usage across the conversation. Show attempts separately, each with its own tokens, validation outcome, input and output token counts, and generation and validation times. Keep the rejected proposal available only in this temporary view. If the provider reports only totals, show those totals and mark per-attempt usage unknown.

Build the view from allowlisted fields in bounded process memory. Exclude credentials, headers, raw error bodies, private reasoning traces and unrelated calculator state. Never write the view to logs, history, sessions or benchmark reports. Clear it on `/llm inspect off`, the next request, cancellation, session or configuration change, or exit. In both the CLI and TUI, use synthetic secrets to test redaction on both attempts. Exercise every cleanup trigger and verify that neither attempt can be recalled afterward. Confirm that an unarmed request leaves no inspection data.

### Model residency

Example native Ollama preferences:

```text
/config set llm_keep_alive 5m
/config set llm_decision_keep_alive 1m
/config set llm_embedding_keep_alive 1m
```

For native [chat](https://docs.ollama.com/api/chat) and [embedding](https://docs.ollama.com/api/embed) requests, omit `keep_alive` in auto mode. Accept positive durations in seconds or minutes and `0` to request unloading after use. Explain that residency affects a shared server and is provider-controlled. Never send separate unload requests at shutdown. Show these controls as inactive for other adapters. Start with sequential calls. Benchmark cold loading, warm latency and peak RAM and VRAM against concurrent independent classifier and retrieval calls before enabling concurrency.

### Failure recovery

| Failure | Interactive behavior |
| --- | --- |
| Solver unavailable or authentication rejected | Stop and identify the affected role without revealing credentials. Never retry rejected credentials. |
| Decision service unavailable | Stop if System One cannot establish a unit category. An unavailable advisory chat classifier may fall back to the original question. Never bypass cancellation, authentication or security failures. |
| Embedding service unavailable | Apply `llm_retrieval_fallback` and report what happened. Never switch providers or models. |
| SQLite or sqlite-vec unavailable | Stop vector retrieval before contacting the provider. Explain how to install sqlite-vec. |
| Invalid expression | Offer a local RPN correction before review. |
| Context too small | Remove optional references before sending. If still too large or rejected by the server, explain how to adjust the budget. |
| Unsupported explicit reasoning mode | Identify the role and suggest `auto`. Never silently change the setting. |
| Cancellation or deadline | Abort pending work, discard late replies and preserve the stack and undo history. |

The current diagnostic tests cover interrupted transfers, invalid responses, HTTP failures, deadlines and user cancellation. After a failure, both terminals must accept another request and ordinary calculations without restarting. The shared review API accepts one provider proposal per request. Only a local edit can replace it. A cancelled or superseded request cannot update a preview or commit a result.

Apply these rules within the original deadline and consent scope. Security violations always stop the request. Mark degraded benchmark runs separately so fallback cannot masquerade as a successful test.

## Decision and embedding models

All three models can receive the question and incur provider costs. The
calculator and individual diagnostics remain usable without full setup.

**Decision model.** For [System One unit classification](../manual/models.md#unit-classification-with-system-one),
ask one `noul` question and 19 independent `score` questions in a single request. Use the 13 menu
categories plus `currency`, `percentage_ratio`, `no_units_used`, `temperature_interval`, `unspecified_gallon` and `ambiguous`.
A winning `temperature_interval` returns an unsupported response before retrieval.
If `plain_arithmetic` returns a probability of at least 0.90, select
`no_units_used` directly. Otherwise, an `unspecified_gallon` score above 0.75
asks the user to specify US or imperial gallons before retrieval,
even if volume also qualifies. For remaining questions keep category
scores strictly above 0.75. Validate every answer before choosing.
One finalist wins directly. For multiple finalists ask a single `choice`
question restricted to those options. Require a final probability of at least
0.70 and a lead of at least 0.15. Use the probabilities, not the provider's
confidence field.

The requested result guides classification. A total after tax belongs to
`currency` even when the inputs include percentages. A discount rate belongs
to `percentage_ratio` even when the inputs are prices. Both use scalar RPN,
as does `no_units_used`. These categories add no currency units or exchange
rate lookup. A physical category supplies a
short glossary of unit names and symbols, including common input categories.
Prompt revision 11 lists one name and symbol per line. It instructs the
solver to copy only listed symbols into RPN and the target, preserving
capitalization and punctuation. Ask for clarification when the required
unit is missing. Prompt revision 13 keeps the single-token `number_symbol`
rule from revision 12 and removes the fixed physical examples. Retrieval
supplies worked unit problems. Revision 14 tells the solver to leave the
original measured quantity unchanged for direct conversions and never divide
by the target unit to convert. The target must be the symbol after `=` in
the glossary, never the unit name. The calculator's unit registry remains unchanged.
The solver must identify each given number's unit or unitless role in the
interpretation and explain how it uses that value. Ask for clarification
when a necessary unit is unclear. For a physical winner require at least one
measured operand in native `number_symbol` syntax. A target alone does not count.
Only OmaRPN may append `1_symbol convert` for a requested `target`.
Reject unknown units, incompatible
operations and labels conflicting with the computed unit. A valid expression
can still omit or misidentify a measurement. No local parsing of the original
question is involved. Other paths retain scalar proposals.
Stop before retrieval for an ambiguous winner, no
finalists, an unclear choice or a failed System One call. The optional chat
classifier for other models retains its advisory action and topic labels.

**Embedding model.** Use semantic search to select reviewed references for the solver. Unless the user explicitly requires an unavailable backend, report any fallback and continue with the compact reference if time remains.

## Mathematical knowledge library and retrieval

Retrieval-augmented generation (RAG) gives the solver a few relevant references within a fixed prompt budget. Build the library before the optional decision model so retrieval quality can be measured on its own. The library also supports offline keyword search without any model.

### Opt-in behavior

Ordinary calculator use and offline reference help require no model, index, SQLite cache or network access. In 9A, configuring `llm_embedding_model` permits explicit index and search commands without a solver. It does not enable embeddings for `/ask`. Unsetting the model cancels indexing and releases the in-memory index. The decision model remains independent.

In 9D migrate the existing `llm_retrieval_keywords` preference. Read `on` as `keywords` and `off` as `off` when the new mode is absent. An explicit mode wins. Write the canonical key on the next settings save. Test both clients with old, new and mixed configurations. The solver stays off unless configured.

| Mode | How `/ask` chooses examples | Extra requests with a ready index |
| --- | --- | --- |
| `off` | Use the full reviewed function catalog without worked examples. | None |
| `keywords` | Use Phase 8 phrase matching and exclusions. | None |
| `semantic` | Rank supported references by embedding similarity. | One query embedding |
| `hybrid` | Retrieve semantic candidates and refine them with deterministic rules. | One query embedding |

Apply fallback only when the requested search cannot run, including insufficient time for indexing. A successful search with no confident match sends no example. Report the requested and effective modes and the reason for any change. Cancellation, declined consent and explicit backend errors stop the request. Never silently switch models or servers.

### Reviewed content

Bundle versioned JSON with both terminal clients. Register bundled resources in `src/knowledge.qrc` and verify headless packaging. Give each entry a stable ID, kind, topic, searchable description, synonyms, required operations, reference text and optional verified example. Cover commands and stack effects, formulas, units, worked problems, common mistakes and everyday terminology. Link operations to the restricted catalog by canonical name. Generate syntax and operand order from that catalog to avoid maintaining conflicting definitions.

Library revision 6 contains 81 searchable questions. Fourteen have a
physical variant and twelve have a percentage variant. Index the question,
title and search phrases once per entry. Changing only the proposed RPN
does not require embedding the same text again. New or changed search
documents are indexed on demand.

When System One chooses a physical category, semantic and hybrid searches
compare only entries with a native example for that category. SQLite-vec
still computes the complete score list against the shared index. Filter it
before hybrid bonuses, selection and the runner-up margin check. For example,
a density reference cannot block a mass conversion. Keep the minimum score
even for a single candidate. If there are no matching entries, send the unit
glossary without a worked example. For Nomic semantic retrieval, use a 0.620 minimum and 0.015 margin
within a physical category. Keep 0.650 and 0.025 for other Nomic semantic
queries. Retain the full candidate set for scalar
requests and unclassified retrieval diagnostics.

After retrieval and function selection, render the example for the current
solver instructions. For physical questions, require a matching category
and send the native RPN and target as a short example reply. For instance,
the `rate.speed` example asks for average speed in kilometers per hour
over 165 km in 2 hours and 30 minutes.

```json
{"rpn":"165_km 2_hr 30_min + /","target":"km/hr"}
```

When the advertised operations include `%`, demonstrate the retained base
amount with `120 25 % -` for a discount or `200 10 % - 5 % +` for a discount
followed by tax. Keep scalar alternatives for offline help and the base
catalog. Recheck the prompt budget after choosing the variant. Omit an
incompatible or oversized example as a whole.

Prompt revision 10 adds one short guide when the function catalog includes
`%` and either System One selects `currency` or `percentage_ratio`, or retrieval
selects a percentage example. Use the same operands to contrast the amount
alone (`320 15 * 100 /`), the total with tax or tip (`320 15 % +`) and the
discounted price (`320 15 % -`). The classification can trigger this guide
even if retrieval skips an ambiguous match. No extra provider call or
question parsing is needed. Under context pressure, drop retrieved examples
first and then the guide before reducing the function catalog.

Validate IDs and operation dependencies in tests. Parse each generated
example reply through the solver contract and execute it using the restricted
calculator. Compare the stored magnitude and unit with the reference answer.
Keep benchmark questions separate from bundled examples.

### Storage and search selection

Both terminals automatically share a disk cache and use `sqlite-vec` for cosine scores. There are no storage or backend preferences.

```text
/config set llm_provider ollama
/config set llm_url http://localhost:11434
/config set llm_model gemma4:26b-mlx
/config set llm_context_size 16384
/config set llm_decision_model nimble:latest
/config set llm_embedding_model nomic-embed-text:v1.5
/config set llm_retrieval_mode hybrid
/config set llm_retrieval_fallback keywords
/config set llm_retrieval_count 2
/config set llm_retrieval_budget 512
```

Ignore the retired `llm_retrieval_backend` key when loading preferences and remove it on the next configuration write.

### Retrieval diagnostics

Expose the same commands, help and completion in the CLI and TUI. None invokes the solver.

| Command | Behavior |
| --- | --- |
| `/llm retrieval status` | Report local state without contacting a provider, opening the cache or building an index. |
| `/llm retrieval build` | Prepare the index, reusing valid entries and embedding missing or changed documents. |
| `/llm retrieval test TEXT` | Show ranked IDs, scores, keyword evidence, exclusions, budget decisions and the selected example exactly as it would appear in the prompt. |
| `/llm retrieval rebuild` | Regenerate the active index and replace it only after validation. |
| `/llm retrieval clear` | Clear owned index data locally. Allow cleanup after the embedding model has been disabled. |
| `/llm retrieval verify` (planned, 13F) | Inspect SQLite integrity and active catalog entries locally without writing, recovering the database or contacting a provider. |
| `/llm retrieval repair` (planned, 13F) | Reuse valid vectors and request replacements only for missing, stale or invalid entries under the usual embedding consent and cancellation rules. |
| `/llm retrieval prune` (planned, 13D and 13H) | Apply retention and size limits locally and report namespaces removed and bytes reclaimed. |

Keep test text inline and private using the same editing, consent, cancellation and history protections as `/ask`. Before 9D, test semantic ranking independently of the solver mode. In 9C show how hybrid rules change the ranking. Report embedding failures directly so a fallback cannot mask a failed diagnostic.

Status shows cache and vector availability, embedding model and revision, dimensions, library size, cached and pending counts, cache bytes, last successful rebuild, any fallback reason. Distinguish disabled, uninitialized, building, ready and failed states. Leave unknown measurements blank.

Keep the approval screen focused on the calculation. In `/llm inspect`, show requested and effective mode, embedding model, cache, candidate count, selected IDs, similarity and keyword evidence, estimated reference tokens, embedding time and search time. Preserve one-shot inspection and redaction rules.

### Building the index

1. On the first authorized search, build a deterministic document string per entry from its topic, description, synonyms, reference and example question. Keep executable examples in the trusted bundle. Record a version for the formatting and any model-specific document and query prefixes.
2. Resolve the cache namespace from the provider, endpoint identity, embedding model and revision, formatting version and language. Hash the exact input for each ID. Compare the bundle manifest on each load. Reuse unchanged entries and embed only missing or changed documents. Exclude deleted IDs immediately. Rebuild the whole namespace if model revision or vector dimension changes. If a mutable tag changes without a detectable revision, allow a manual rebuild.
3. Send bounded batches through [OpenAI-compatible embeddings](https://docs.ollama.com/api/openai-compatibility) or [native Ollama embeddings](https://docs.ollama.com/capabilities/embeddings). Match responses to input positions. Reject incomplete or duplicate positions, inconsistent dimensions, nonfinite elements, zero norms and oversized payloads. Give indexing its own bounded response size based on batch size and dimension. Keep the solver's 128 KiB limit separate.
4. Normalize vectors to unit length and pack them into a contiguous float32 array with a parallel array of stable IDs. Publish a complete snapshot only after validation. Release it on configuration change. Show progress and support immediate cancellation. Reserve time for the solver and apply the configured fallback if indexing cannot fit. Show the current batch and total batch count during indexing. Build and repair bundled references without an approval prompt. Preserve question consent. Keep the existing HTTP warning without an additional transport approval. Never download models or start unsolicited background work.

### SQLite persistence and in-memory ranking

Use the disk cache to share completed catalog embeddings across CLI and TUI launches without repeating inference. Both use the same scoring function on a private in-memory connection.

Proposed cache schema:

```sql
CREATE TABLE catalog_vectors (
    namespace TEXT NOT NULL,
    entry_id TEXT NOT NULL,
    input_hash TEXT NOT NULL,
    dimensions INTEGER NOT NULL CHECK (dimensions BETWEEN 1 AND 8192),
    vector BLOB NOT NULL CHECK (length(vector) = 4 * dimensions),
    PRIMARY KEY (namespace, entry_id)
) WITHOUT ROWID;
```

Use a versioned schema and little-endian float32 encoding. Treat the database as disposable. Check size, IDs, hashes, dimensions and numeric validity again on load. Resolve all reference text and tokens from the bundled library. Store only opaque namespace identifiers and catalog vector records. Never persist user questions, query vectors, matches, model replies, credentials or calculator state.

The trusted terminal cache component owns a fixed file under `$XDG_CACHE_HOME/omarpn/` (default `~/.cache/omarpn/`) with a private directory and owner-only files. Neither models nor the evaluator choose paths or issue SQL. Use bound parameters. Build outside write transactions, then atomically update changed rows and prune removed rows within the namespace. Keep lock waits short for concurrent terminals. Wait briefly for locks. On access failure, report the error and honor the solver retrieval fallback. Replace invalid entries on demand. Reset the private database only on SQLite corruption or invalid database errors. Use the same automatic indexing progress during recovery. Keep the SQLite dependency optional and confined to terminal builds. Clear only the active namespace when identifiable. If the model was removed, show the affected cache scope and require confirmation before clearing all OmaRPN catalog vectors. Never delete unrelated files.

### Evaluate sqlite-vec during R3

**Decision.** Require the packaged [sqlite-vec extension](https://aur.archlinux.org/packages/sqlite-vec) for semantic and hybrid retrieval. The [9E experiment](../manual/llm-evaluation.md#phase-9-vector-backend-experiment) found that `vec0` could truncate tied results before sorting. Score all eligible catalog vectors with `vec_distance_cosine` and sort by score and stable ID before applying limits. Retain the existing cache format.

List `sqlite-vec` as an optional Arch dependency. Load only `/usr/lib/vec0.so` on a dedicated in-memory connection during diagnostics or vector retrieval. Disable C API loading immediately afterward and keep SQL extension loading disabled. Stop before any provider request if unavailable. No extension is required for calculator use, keyword matching or solver-only mode.

### Query and prompt assembly

1. Embed the original question using the same model and revision as the index. Apply the model’s query prefix automatically and version it alongside the document prefix. Discard the query vector after ranking.
2. Filter unsupported operations and units. Rank normalized vectors by exact dot product with stable ID tie-breaking. Keep exact command and unit matches. A flat scan costs O(entries × dimensions).
3. In hybrid mode, use phrase matches, exclusions and operand relationships to refine the candidates. Distinguish “20% of 450”, “20% off 450”, “20% more than 450” and “450 is 20% of what?”. Reject conflicting or duplicate examples. Calibrate both a minimum similarity and a minimum lead over competing interpretations per embedding model on separate tuning cases. Return no example when confidence is insufficient.
4. Reserve space for instructions, current question and output first. Normally include one whole Phase 8 example. Keep the configurable defaults of two references and 512 estimated tokens total. Skip entries that do not fit.
5. Send only compact hints and examples to the solver. Keep vectors, scores, ranking metadata and library JSON out of the prompt. Preserve the response schema, independent validation and explicit approval. Similarity never authorizes execution.

### Diagnostics and implementation milestones

- **R1 — Library.** Ship reviewed entries, schema checks, verified examples and deterministic keyword lookup. Reuse the content for conventional help. Keep future semantic help, formula lookup, example discovery and MCP reference access independently selectable.
- **R2 — Index.** Add model adapters, in-memory ranking and `/llm retrieval test TEXT`. Show ranked IDs, scores and budget decisions without contacting the solver. Apply the same consent, history exclusion and cancellation rules as `/ask`. Test fixed synthetic vectors, ties, poor matches and invalid responses without network access.
- **R3 — Persistence.** Cache catalog embeddings automatically on disk. Keep `/llm retrieval status` local and show mode, model, entry count, dimensions and cache health. Extend build, rebuild and clear to persistent storage, including cleanup after disabling embeddings. Clear only owned records and memory. Test sqlite-vec scoring after cache recovery. Cover disabled retrieval, diagnostics before initialization, strict errors versus automatic fallback, cold starts, cross-client reuse, changed entries, model swaps, concurrent writers, interrupted rebuilds, corrupted rows and privacy exclusions.
- **R4 — Solver integration.** Test prompt limits and unsupported operations. Label relevant IDs for held-out paraphrases and unrelated questions. Measure recall at four, first relevant rank, irrelevant matches, cold and warm latency, API calls, memory and prompt tokens. Compare semantic and hybrid accuracy against solver-only and keyword baselines before adding classifier hints. Retain simple keyword retrieval when extra inference offers no measurable benefit.

## Unit identification and dimensional analysis

**Historical 11F design.** The following three subsections describe the removed
recognition and automatic conversion path. See [the current flow](#how-ask-works-in-the-cli-and-tui)
for current behavior. Explicit calculator unit operations remain available.

**Phase 11 must support typed calculations with the solver alone.** Run local recognition and dimensional checks even when both auxiliary models are disabled. Preserve the full reviewed catalog from Phase 10. Reuse current settings and add no preferences unless the evaluation demonstrates a need.

For example, someone asks “A car travels 180 miles in 2 hours and 30 minutes. What is its average speed in kilometers per hour?” OmaRPN should identify three quantities, group the two time components and keep the requested target separate from the solver proposal.

### From words to quantities

1. Recognize quantities locally first. Build a shared dictionary of names, plurals, abbreviations and compound phrases from the [engine unit registry](../manual/numbers.md#units) and reviewed aliases. Preserve symbol case. Record each matched source span, exact number, canonical unit and measurement group.
2. Bind each proposed measurement to text in the question or a user clarification. Check its value and unit independently against the source, including repeated numbers and mixed measurements. Reject changed values, invented measurements, unsupported units and substitutions such as kilometers for miles. Keep formula constants and engine-generated conversion targets distinct from source measurements.
3. Use an optional decision hint only where context helps. Keep classification separate from quantity extraction. If a model supports structured extraction, test a separate bounded reply of at most 512 tokens and 16 quantities before enabling it. Verify all fields locally. Label-only models need no extraction call.
4. Clarify only unresolved choices that materially change the answer. Examples include US versus Imperial gallons, degrees as angle or temperature, pounds as mass or currency, short versus long or metric tons, weight versus fluid ounces and meters versus minutes. Respect explicit OmaRPN literals. Recheck the interpretation after each answer within the five-round interactive limit.
5. Send the original wording and compact, verified hints to the solver. Include a target only when explicit or confirmed. Show inferred dimensions as assumptions. Keep example retrieval optional.

| Source | Interpretation |
| --- | --- |
| 180 miles | `180_mi` |
| 2 hours and 30 minutes | `2_hr 30_min +` |
| 6 feet 3 inches | `6_ft 3_in +` |
| 32°F | `32_degF` |
| 90 degrees in an angle calculation | `90_deg` |
| kilometers per hour | Target `km/hr` |

### Engine verification

Extend the restricted story profile with validated quantity literals and controlled conversion. Reuse the shared engine's unit parser and arithmetic. Preserve full-precision values and units at every step. Check compatible addition, compound dimensions, cancellation of like dimensions and the supported operations for each quantity. Reject unknown units and invalid combinations. Never attach a label to a bare result to satisfy a requested dimension.

Distinguish absolute temperatures from temperature differences. Apply offsets only to absolute conversions. If the engine cannot represent a requested interval correctly, reject it. For typed trigonometric inputs, an explicit validated angle unit takes precedence over DEG, RAD or GRAD without changing the session mode. Keep the active mode for untyped inputs.

For the speed problem, have the solver propose `180_mi 2_hr 30_min + /`. Keep the target independent of the solver and let OmaRPN append `1_km/hr convert` exactly once. Multiplication in place of division yields length times time and must fail conversion to speed. Preserve the live stack and undo history. Show the validation error with the proposal. Keep RPN corrections local.

### Unit-aware review and acceptance

Use the [speed calculation review](#a-speed-calculation-from-question-to-review)
in both clients. Show the full expression, including any engine-added
conversion. Keep the answer value in normal weight and bold only the label.

| Review state | Meaning |
| --- | --- |
| Verified | The engine calculated a typed result and checked any confirmed target. Display the stored unit. |
| Suggested | A descriptive label such as apples or employees comes from the model. Mark it unverified and keep it out of the stored value. |
| Dimensionless | No unit is needed, including when compatible dimensions cancel. |

Unit verification cannot detect every missing input or incorrect interpretation. After each local edit, clear stale model annotations, recheck the typed calculation against the confirmed target and refresh the review. Keep acceptance disabled on failure. Accept the full value once, preserve its unit through undo, redo and session restoration, and record the reviewed expression with units in history and results. Keep source text and clarification answers private. Preview mode remains isolated.

## Model-driven interpretation experiment

[11G](#11g--model-driven-interpretation) asks whether binding proposed
quantities to numbers in the question reduces incorrect calculations reaching
review. The primary comparison keeps the current three-model pipeline intact
and changes only the solver contract and its validation. A second question
is how much classification and retrieval help with that contract.

Start in the manual evaluation harness. Keep interactive `/ask` unchanged
during the experiment. Add no persistent preference, model requirement or
automatic fallback. Exercise both terminal clients with fixtures before
considering a switch.

### Division of responsibility

| Task | Owner in 11G |
| --- | --- |
| Interpret wording, associate values with units, group mixed measurements and identify the requested result | Solver |
| Choose the formula, ask about missing or ambiguous information and flag unsupported requests | Solver |
| Parse decimal literals, check source occurrences and enforce the engine unit registry | OmaRPN |
| Expand references, enforce the operation catalog, check dimensions and perform conversions | OmaRPN |
| Display the interpretation, handle local edits and protect session state | OmaRPN |
| Confirm that quantities, target and formula match the intended question | User at review |

Send the original question as user data. Use one solver call per submitted
question or revision for interpretation and RPN. Keep automatic repair off.
Do not reintroduce the 11F English vocabulary, phrase matching, local
conversion detection or rewriting of the question into letter references.
Where enabled, System One retains the current classification and ambiguity
checks and supplies the reduced unit glossary. It cannot authorize execution.

**No additional model-use prompt.** Once setup is complete, submitting
`/ask` or a question revision authorizes the configured provider calls for
that submission, including classification, embedding, any necessary index
build and solving. Show progress without pausing for confirmation. Keep
provider and model details available in `/llm status`. Preserve credential
binding, cancellation, deadlines and session isolation. Accepting a result
into the session remains a separate, explicit action.

Keep experimental configurations in the evaluation harness. Never replay
interactive questions across configurations. Before a live benchmark,
show the destination, models, potential costs and request ceiling. Require
explicit approval for the bounded run.

### Experimental solver reply

Version the experimental prompt and schema separately. Give the solver a
short description of canonical unit syntax and one worked example. Keep
the operation catalog. For the [speed question](#a-speed-calculation-from-question-to-review),
the entire proposed reply is

```json
{
  "quantities": ["180_mi", "2_hr", "30_min"],
  "rpn": "A B C + /",
  "target": "km/hr"
}
```

Assign A through P by array position. B and C are separate inputs grouped
by addition. OmaRPN expands the references, appends the target once and
evaluates `180_mi 2_hr 30_min + / 1_km/hr convert`. The result is
`115.872768_km/hr`. A direct conversion uses the same structure, for example
`{"quantities":["68_degF"],"rpn":"A","target":"degC"}`.

Allow source scalars alongside typed measurements in the array. An empty
target means no requested conversion. Retain the compact scalar reply
`{"rpn":"7 2 +"}` for purely scalar problems and apply the same numeric
grounding rules to its literals. Keep the existing clarification and
unsupported variants. Reject mixed variants, duplicate keys, extra fields,
prose and model-supplied results.

### What local checks can establish

1. Bind up to 16 listed quantities to distinct numeric occurrences in the
   current question and applicable clarifications. Validate signs, decimal
   separators and unit syntax using a language-independent scanner. Ignore
   digits in unit powers. Distinguish two equal inputs from two uses of one
   input. Ask for explicit digits when binding is unreliable. Flag unused
   source numbers for review because they may be irrelevant or omitted
   operands. Never silently supply a missing quantity.
2. Require every listed quantity to be used at least once. Allow a bound
   reference to be reused within execution limits. For a 6 m by 4 m garden,
   `A B + A B + +` expresses the perimeter without inventing a third input.
   Reject unknown or unused references, inline measurements and solver-authored
   conversions. In structured replies, express source scalars as references.
   Before tuning, freeze a small, explicit policy for named constants and
   formula literals such as the 2 in `A B + 2 *` or the 100 in percentage
   arithmetic. Show formula literals separately from source inputs. Reject
   unexplained factors, including hand-coded unit conversions. Score misuse
   of permitted constants independently. An allowed number alone cannot
   establish that a formula is appropriate.
3. Validate the target through the unit registry. Apply the existing limits
   after expansion, including the generated conversion. Preserve checks for
   incompatible dimensions, explicit angles and unsupported temperature
   intervals. Never infer an interval from a numeric offset alone.
4. A matching number cannot prove that the model read “miles” correctly.
   Even a dimensionally valid reply can substitute kilometers, omit a quantity,
   invent a target or mistake a temperature change for an absolute reading.
   Show the original question, letter-to-quantity mapping, proposed target,
   complete expression and result together. Distinguish model interpretation
   from engine-checked dimensions. Count silent substitutions as failures
   even if a reviewer could catch them.
5. Request clarification in the user's language. Interactive use allows
   five rounds including the initial question. Benchmarks allow at most two
   scripted follow-ups where fixtures supply them. Treat revisions as user
   data and rebind against the revised question. On validation failure,
   preserve the session and offer local RPN correction where applicable.
   Revalidate edits and refresh diagnostics before review. Preserve preview,
   explicit acceptance and history isolation. Never silently retry another
   configuration.

### Comparison and adoption decision

Freeze the current three-model implementation at the start of 11G.1.
Record the commit, driver and library hashes, model digests, prompts,
locale settings, sampling, context, output limits and deadlines. Rerun A
alongside the experimental configurations. The archived 11F implementation
at `612ec22` and its [26 cases](../manual/llm-evaluation.md#phase-11f-simplification-results)
provide historical context. Report its zero-call conversions separately.

| Configuration | Decision model | Embedding retrieval | Solver reply |
|---|---|---|---|
| A — Current baseline | Yes | Yes | Current typed RPN |
| B — Structured interpretation | Yes | Yes | Bound quantities and RPN |
| C — Without classification | No | Yes | Bound quantities and RPN |
| D — Without retrieval | Yes | No | Bound quantities and RPN |
| E — Solver alone | No | No | Bound quantities and RPN |

Compare A with B first. Preserve the existing operation catalog, locale
hints and retrieval settings. Use the same indexed documents and selection
rules wherever retrieval is enabled. Render selected examples in the
appropriate reply format. Compare B with C and D to measure each auxiliary
model's contribution, then use E to check their combined effect. Disabled
roles make no calls. Record unavailable hints, including category-dependent
glossaries. Keep question-only embedding trials and Phase 12 reasoning
optimization separate.

Use the [manual quality suite](../manual/llm-evaluation.md#manual-quality-suite)
outside CI. Test malformed and plausible but incorrect replies offline
first. Start live evaluation with `smoke10`, then `core30`, `percent15`
and `physical` (27 cases at planning time). Resolve contract failures before
the full `solver` comparison (175 cases). Deduplicate overlapping groups by
ID within each stage. Keep the 32 retrieval-only checks separate. Rotate
configuration order, repeat paired trials, and obtain a bounded request
budget for each live run. Include indexing, finalist choices and scripted
clarifications in the ceiling.

Freeze an unseen set before prompt tuning. Include equivalent English,
German and French questions, unfamiliar wording, repeated and reordered
numbers, irrelevant inputs, mixed units, scalar formulas, ambiguous gallons,
decimal separators, temperature changes, misleading targets and embedded
instructions. Specify expected values, units, clarifications and refusals
independently. Keep translations of the same problem in the same split.

Report paired gains and regressions by language and problem group. Count
invented or omitted quantities, source and target unit substitutions,
incorrect constants, invalid references, incorrect proposals reaching
review, unnecessary clarifications and safe refusals. Check interpretation
independently of the numerical result. Separate classification stops from
solver failures. Report requests, tokens and latency by model, end-to-end
latency, provider exposure and implementation complexity.

**Completion and adoption are separate decisions.** Complete 11G by
publishing the findings and a recommendation, even if A wins. For adoption,
a candidate must match or exceed A on paired numerical and unit accuracy,
reach at least 85% numerical accuracy, reject every unsafe fixture and
produce zero incorrect proposals for review. Allow at most one unnecessary
clarification on the historical 26 cases. Report regressions by language
even when aggregate scores improve. If unsafe interpretations cannot be
distinguished reliably, retain A. Any switch requires a separate decision.

## Response contract

Version the prompt template, response schema and restricted operation catalog independently. Generate the permitted operations, operand order and examples from the active profile. With fixed revisions and inputs, test that repeated generation produces identical prompts. Run every embedded RPN example through the restricted evaluator and compare its full-precision result with an independently checked expectation.

Send the task instructions and the user's question separately. Treat the question as data. Request one JSON object. The preferred solved reply is `{"rpn":"7 2 +"}`.
A solved reply can include interpretation, assumptions and a descriptive
unit. Legacy solved token arrays remain accepted. Never combine both
representations. A model-supplied `unit` is only an unverified label.

For a physical System One category, a solved reply may include `target`.
An omitted or empty target keeps the calculated unit. Otherwise require one
exact symbol from the unit registry. Reject provider expressions containing
`convert`. Append `1_symbol convert` locally, counting both tokens toward the
128-token limit. The engine checks dimensional compatibility before review.
Scalar proposals cannot specify a target. Local edits operate on the complete
expression and never reapply the original target.

Alternatively return exactly `{"status":"clarification","question":"How long did the trip take?"}` or `{"status":"unsupported","reason":"This requires symbolic integration."}`. Require the fields for one variant only. Reject duplicate keys, unknown fields, mixed variants, tool calls, embedded scripts and incomplete responses. Never extract executable text from prose. A solved reply contains no authoritative numeric answer.

Before converting JSON into a Qt object, detect duplicate keys in each object at every nesting level. Compare decoded names so `"tokens"` and `"\u0074okens"` count as duplicates. Test literal and escaped duplicates, nested duplicates and the valid reuse of a key in separate objects. Reject duplicates before evaluation.

Show the model's interpretation and assumptions alongside the evaluated RPN and OmaRPN result. Arithmetic validation establishes that the expression ran successfully. The user still needs to check whether it answers the question. For example, `100 20 100 / *` correctly computes a discount of 20, but the requested price after the discount is 80. Include this distinction in preview tests and score interpretation and arithmetic separately.

Limit the question to 8 KiB, the entire HTTP response to 128 KiB after decompression, each displayed field to 512 characters and assumptions to eight. Bound nesting and response buffering while reading. Sanitize control characters, terminal escapes and bidirectional overrides in all provider text. Render it as plain text with application-owned labels and controls.

## Shared restricted calculation API

Share a small in-memory evaluator with the [MCP calculate tool](MCP.md#shared-transactions-and-recovery). Either feature can ship independently. Keep networking, credentials, session access and user interaction outside `omarpn_core`.

1. Define a reviewed catalog with canonical token, operand and result types, stack effect, examples and allowed profiles. Derive the model reference and MCP calculation descriptions from it. New engine commands remain unavailable until explicitly reviewed.
2. Start the story profile with an empty backend, decimal input and real literals, `+`, `-`, `*`, `/` and `sqrt`. Accept only complete signed decimal strings with an optional fractional part. Limit literals to 64 digits. Use engine precision throughout. Phase 10 adds reviewed scalar functions with explicit angle handling and operand limits. Phase 11 extends only the story profile with validated quantity literals and controlled conversion. Apply the same numeric limits to each magnitude. Keep fractions and statistics outside this profile.
3. Validate the complete array first. Require one token per string, at most 128 tokens, stack depth at most 32, no underflow and exactly one final real value, optionally carrying a verified unit in Phase 11. Count any application-added conversion against these limits. Check operand order with subtraction and division. Dispatch directly to reviewed engine operations. Reject aliases, names, quotes, programs, loops, shifts, registers, mode changes and terminal commands.
4. Evaluate on private state with a 250 ms calculation deadline. Require each nonzero intermediate and final magnitude to be at least 10⁻²⁵⁶ and less than 10²⁵⁷. Check cancellation between operations and bound individual operation costs before dispatch. A deadline alone cannot interrupt a running arithmetic call. Reject errors and nonfinite results. Return a typed `Backend::Value` and display information.
5. On explicit acceptance push the complete value once through a shared backend operation. Preserve prior stack values, modes, registers and LAST X. Record one undo step. Never parse the rounded preview. Discard stale results if the session, entry or revision changed. Reject acceptance during entry or with all 100 stack levels occupied, preserving undo and redo.

MCP may separately permit shared stack reads, keypresses and transactions. The story profile never inherits those permissions. Never pass generated text to `Terminal::Workspace::submit()`, script loading, external editors, filename completion, the shell or an MCP client. A proposal such as `["42","2","*","/save","/tmp/example"]` fails before the first operation.

## Terminal and privacy boundaries

- Recognize `/ask` only at an interactive top-level prompt with idle entry. Treat the question as opaque text before history expansion, program collection, completion or highlighting. Exclude questions, clarification, model commentary, rejected proposals and superseded edits from history, results and session files. In `session` mode, explicit acceptance records the validated final RPN in history and pairs it with the full-precision value in results. Normal session persistence applies. In `preview` mode no calculation is committed or recorded. Terminal scrollback and server logs are outside OmaRPN's control.
- Send only the question, explicit follow-ups, bundled instructions or examples, and optional locale hints for country and currency. `llm_share_country` defaults to `on`. Include the country name when available in decision and solver instructions only. Append the two-letter country code when available in the solver hint. Respect explicit units and flag remaining ambiguity. Omit the hint when set to `off`. Independently, `llm_share_currency` defaults to `on`. Supply the locale currency code only to the solver when System One selects currency. Explicit currencies take precedence. Document that the code may reveal the country. No automatic stack, clipboard, paths, environment contents or session context. Authentication uses a separate header. Confirm the destination and enabled models on first use for HTTPS and loopback. For configured network HTTP, submit questions directly and show the cleartext warning in `/llm status`. Validate HTTPS certificates, reject URL credentials, query strings and fragments, and disable redirects. A local server can forward requests. Users must trust the endpoint.
- The evaluator has no file operations. The terminal still reads preferences and saves accepted results. This API boundary provides no OS sandbox for the terminal or the model server. A strict filesystem confinement requirement would need a separately sandboxed process.
- Share an asynchronous request controller across libedit and ncurses. Keep the UI responsive, allow Ctrl+C to cancel and ignore late replies. Use a request ID and session revision. Keep Qt Network in the terminal adapter. Reject requests from startup scripts, files, pipes, one-shot arguments, JSON and keypad modes. Preserve existing machine output.

### Interactive conversation lifecycle

Phase 5 puts consent, clarification limits, timing, cancellation, review and acceptance in the shared terminal library. The CLI handles libedit input and presentation. Phase 7 connects the TUI to the same controller.

1. **Collect private input.** Keep the question inline after `/ask ` in the normal CLI and TUI input area. Enter submits and Esc cancels. Use `?` for clarification and RPN editing. Isolate the question, clarification answers and RPN edits from ordinary command history, search and completion. Treat follow-ups as data even when they look like commands. Only the final accepted RPN enters normal session history.
2. **Track one conversation.** Allow the initial question and four user-submitted revisions. Count only revisions in the editor, starting at `Round 1 of 4`. Pause the shared timeout for editing. Keep [inspection](#request-inspection) active across all attempts. See [requests per question](#requests-per-question).
3. **Review the calculation.** Show the latest question, RPN, [unit status](#unit-aware-review-and-acceptance), answer and check message in that order. Separate sections with one blank line. Bold only the `Answer:` label in the review body.
4. **Edit locally.** Prefill an in-memory editor with the current RPN and support normal line editing. Revalidate and reevaluate each revision under the same restrictions. Allow repeated edits without network calls. After a change, clear the model's interpretation, assumptions and unit suggestion. Disable acceptance until the current expression passes validation.
5. **Accept once.** In `session` mode require a fresh, deliberate acceptance keystroke after the preview appears. Ignore queued or pasted confirmations. Use Enter in both clients. Review must never trigger idle stack shortcuts. Omit acceptance entirely in `preview` mode. If the value was pushed but saving failed, report “Result added to the stack, but the session could not be saved.” Consume the review so another acceptance cannot push it again.
6. **Recover safely.** Ctrl+C, Escape or EOF cancels the active interaction. Restore terminal settings, invalidate pending replies and preserve calculator state and undo history on cancellation, timeout or failure before acceptance. Allow ordinary calculations and new requests immediately after returning to the prompt.

### Clarification and local RPN correction

Show the current question, the validated solver response if available, any
classification or ambiguity and related example titles, then an instruction
to clarify the question. Separate sections with blank lines. Omit unavailable
sections. Open this editor for unclear units, clarification requests and
unsupported questions. Prefill the latest draft. Enter submits a replacement
question. Esc cancels. Allow scrolling while editing.

For invalid RPN, show the same context with the rejected expression and the
validation error. Prefill a separate local RPN editor. Enter returns a valid
correction to review. Esc discards it. Never send a correction or an automatic
repair request to a provider.

## Security risks and mitigations

### Threat model

Protect questions, credentials, calculator values, session integrity, terminal control, local files and the user's compute and API budget. Assume a pasted problem, model, embedding endpoint, retrieved match or cache file can be malicious. Treat provider errors and model names as untrusted too. Trust the installed application, reviewed operation registry and explicitly approved native dependencies. A compromised local account or provider is outside the protection of an in-process evaluator.

There are three separate decisions. Submitting a question authorizes transmission to the configured endpoint without an extra confirmation. Passing validation permits a private calculation. Accepting in session mode permits one stack change and its usual history and results records. None grants the other two. Cancellation cannot recall a transmitted question. Undo cannot erase provider logs.

Priorities below reflect potential impact before mitigation. Treat high-impact controls as release gates for the feature that introduces the risk.

### High-impact risks

| Risk and failure scenario | Required mitigation | Remaining exposure |
| --- | --- | --- |
| Prompt injection or unintended execution. A pasted question, example or solver reply requests a file read, MCP call or terminal command. | Follow [OWASP prompt injection guidance](https://genai.owasp.org/llmrisk/llm01-prompt-injection/). Give models no tools. Validate the entire typed token array against the story profile before dispatch. Revalidate local edits. Never interpret clarification text as commands. | A malicious reply can still propose plausible, incorrect arithmetic or ask the user for sensitive information. |
| Credential disclosure. A changed config pairs an unrelated environment secret with an attacker's URL. | Before reading or sending credentials, require interactive approval bound to the normalized destination including port and base path, model names and variable name. Keep approval in memory outside preferences. Invalidate it on reload or binding changes. Reject redirects and never echo headers or raw errors. | The approved server receives the credential. Use a dedicated, revocable, scoped key. |
| Unintended network access. An endpoint impersonates loopback, redirects a request or forwards data to another service. | Allow only explicitly configured HTTP(S) destinations. Warn in `/llm status` that network HTTP exposes questions and any API key. Pin HTTP localhost and bypass proxies for HTTP and loopback. Verify TLS for HTTPS. Apply the same rules to discovery, tests, indexing, clarification and retry. Never follow model-supplied URLs. | A local endpoint can log or relay requests. Confirm its deployment before sending confidential data. |
| Private data disclosure. Questions enter history, auxiliary requests, debug output or repair prompts. | Build outbound payloads from allowlisted fields per role. List configured recipients in `/llm status` without a per-question confirmation. Embedding requests contain only bundled text or the explicit query. Exclude drafts, history and state. Never transmit local edits for automatic repair. Keep diagnostics free of payloads and secrets. | Terminal scrollback, process memory, external recordings, accepted RPN and results may persist. |
| Terminal manipulation. Escape sequences alter the clipboard, forge an approval prompt or hide text. | Sanitize every untrusted display field before rendering, including errors and diagnostics. Keep prompts separate and application-owned. Discard pending input when entering confirmation. Require a fresh explicit action and reject stale or duplicate replies. | Plain language can still mislead the user. |
| Native code execution through a substituted SQLite extension. | Prefer a trusted build or an absolute, system-owned package path with trusted parent directories. Never accept user-writable overrides. Use [SQLite C API loading controls](https://www.sqlite.org/c3ref/enable_load_extension.html) only on the dedicated in-memory connection. Keep SQL `load_extension()` disabled and close the loading window on every exit path. | Loaded code has the terminal process's permissions. Package provenance and updates matter even when the feature is optional. |

### Integrity and availability risks

| Risk | Mitigation and limitation |
| --- | --- |
| Incorrect answers or misleading units | Display quantities, assumptions and actual evaluated tokens. Check explicit target dimensions independently. Mark model-suggested units clearly. A valid expression can still answer the wrong question. |
| Cache tampering or retrieval poisoning | Follow [SQLite guidance for untrusted databases](https://www.sqlite.org/security.html). Use defensive mode, disable trusted schema, reject unsafe file ownership and symlinks, bound reads and rebuild invalid caches. Test compatibility with `vec0` before enabling it. Hashes detect stale inputs. They cannot authenticate vectors. Resolve text only from the bundle and keep permissions independent of ranking. |
| Resource exhaustion or unexpected charges | Enforce the [response limits](#response-contract) and [evaluator limits](#shared-restricted-calculation-api) before allocating or executing. Cap total indexing work, concurrent requests, decompressed bytes and retries. Document provider charges at setup and show batch progress during indexing. Stop on cancellation. A provider can still bill work already submitted. |
| Stale or cross-session results | Bind every request and preview to the session, revision, configuration and request ID. Invalidate on cancellation, edit, session switch or configuration change. Commit at most once. Test races with delayed replies. |

### Security verification before release

Use mock providers, disposable configuration and temporary cache directories. Run these checks in both terminal clients for every enabled adapter. Use synthetic secrets only.

1. Capture every outbound request with distinct canaries in stack, registers, history, unrelated environment variables and local edits. Assert exact permitted fields and destination for each role. Verify zero transmissions before consent, after revocation and from noninteractive modes. Test redirected requests, invalid certificates, lookalike localhost names and changed credential bindings.
2. Inject commands, duplicate JSON keys, terminal escape sequences, clipboard controls, misleading Unicode and pasted confirmation keys. Verify no file, shell, clipboard or MCP action, no forged acceptance and no rejected input in saved history. Compare state and undo history before and after each failure.
3. Exercise oversized compressed replies, slow streams, excessive vector dimensions, repeated retries and stale responses. Verify bounded work, responsive cancellation and no double commit.
4. Test corrupt caches, symlinked files and unavailable vector support. Verify SQL extension loading stays disabled and no query text or user vectors enter the database or its journal.

## User manual and terminal parity

Ship each milestone with instructions for both interactive `omarpn-cli` and `omarpn-tui`. Share `/config`, `/ask`, `/llm`, preferences, consent rules and calculation behavior. Show the CLI prompt and TUI panel separately where navigation differs. Keep all functions accessible by command in both clients. Explain that desktop, one-shot arguments, scripts, pipes, `--json` and `--keys` cannot invoke the assistant.

Add a shared story problems chapter under `docs/manual/`. Link it from the [manual index](../manual/README.md), [terminal guide](../manual/cli.md), [preferences guide](../manual/sessions.md), project README and interactive help. Cover each feature as it ships:

- Start with the local Ollama setup for all three models. Walk through one problem from each client, including consent, clarification, inspecting assumptions and units, editing RPN, accepting, undoing, discarding and cancelling.
- Show native Ollama and hosted OpenAI setup, environment-based credentials, context and response budgets, diagnostics and how to disable the assistant. Explain which settings persist across clients.
- Demonstrate how to test the decision and embedding models independently. Explain retrieval limits, SQLite caching, extension availability, extension installation and verification, fallback, status, testing, rebuilding and clearing the cache.
- Describe what leaves the machine, what persists locally, provider logging, retry costs and the limits of mathematical validation. Include recovery steps for unavailable models, failed authentication, timeouts, context overflow, invalid calculations and missing extensions.

Before each release, follow the documented steps with temporary preferences in both clients. Verify the commands, controls, results and recovery paths against the shipped build. Label illustrative model replies and keep unimplemented options in this proposal.

## Testing without installed models

GitHub Actions must verify the integration on a CPU runner without Ollama, model downloads, GPU access, provider credentials or external inference requests. Live model quality is measured separately. The [transport tests](../../tests/llm_tests.cpp), [terminal fixtures](../../tests/llm.py) and [session checks](../../tests/terminal_tests.cpp) cover the features available through Phase 5. Extend these checks as each later feature ships.

### Solver contract regression tests

Run every response variant and failure path in both `llm_execution` modes. Compare the stack, undo and redo history, command history, `/results` and saved session before and after each case. Reopen saved sessions to verify persistence.

| Case | Expected behavior |
| --- | --- |
| Solved, clarified or edited proposal awaiting review | No state change. |
| Clarification request or unsupported problem | No state change or automatic arithmetic repair. |
| Malformed or forbidden reply, cancellation, timeout, discard, stale reply or failed edit | No state change. Verify the exact request count and reject late replies. |
| Eligible arithmetic error | Offer a local correction. A local edit never triggers a request. |
| Final reviewed calculation | In `preview`, leave all records unchanged. In `session`, explicit acceptance pushes the full-precision result once with one undo step. Record only the final reviewed RPN and result under normal history rules. |

### Phase 5 CLI regression tests

Exercise the real CLI in a pseudo-terminal in both execution modes, with highlighting enabled and disabled.

- Try Ctrl+R, arrow-key recall, history expansion and session restore after cancellation, rejection, editing and acceptance. Inspect raw history and saved sessions for private text and superseded edits.
- Queue and paste confirmation keys before and during review. Verify that only fresh input can accept. Test Enter in both execution modes and Backspace with a populated stack.
- Combine four revisions with local RPN correction. Check exact call counts, a single inspection report, and the remaining timeout after each call. Simulate a long pause for user input and verify that slow provider calls still exhaust the shared budget.
- Exercise Ctrl+C, Escape and EOF at consent, during inference, at clarification, in the editor and at review. Simulate disconnects, timeouts and late replies. Check terminal restoration and run a calculation and a new request after recovery.
- Verify the discount example, repeated edits, removal of stale commentary and units, and zero network calls during editing. Force a save failure after acceptance and check the warning, one push, one undo step and rejection of a second acceptance.

### Required GitHub Actions checks

- Run a Python standard-library HTTP fixture server on an ephemeral loopback port from `bin/test`. Emulate OpenAI-compatible `/v1/chat/completions`, `/v1/embeddings`, `/v1/models` and native Ollama `/api/chat`, `/api/embed`, `/api/tags` as each endpoint ships. Fail on unexpected destinations, requests or retries. Use synthetic credentials and temporary configuration, state and cache directories. Never inherit a developer's configured provider.
- Drive both real terminal clients through pseudo-terminals. Assert request fields and replay fixed solver, classifier and embedding responses. Verify clarification, edits, acceptance, cancellation, undo, stored precision and unit errors through the real evaluator. Run the [security checks](#security-verification-before-release) including malformed payloads, redirects, timeouts and delayed replies.
- Use synthetic vectors with known cosine rankings. Include ties, invalid dimensions and zero norms. Exercise cache recovery with sqlite-vec and verify that missing support stops vector requests locally.
- Include deterministic cases in `bin/coverage` and `bin/sanitize`. A missing fixture server must fail the affected checks. Never substitute a live endpoint or silently skip required cases.

### Live evaluation plan

Phase 6 establishes a solver-only baseline using the shared calculator and solver. Complete the runner and validate the dataset offline before contacting a live provider. Keep live runs outside ordinary builds, `bin/test` and GitHub Actions. Use loopback fixtures and synthetic reports in CI.

#### Plan and bound each run

```bash
bin/llm-test --solver-only --cases 10 --repeat 2 --max-requests 80 --dry-run
bin/llm-test --solver-only --model gemma4:26b-mlx
bin/llm-test --compare-models gemma4:26b-mlx qwen3:4b gemma3:4b
bin/llm-test --compare-keywords --thinking off --dry-run
bin/llm-test --all --compare build/llm-evaluation/baseline.json
```

- `--dry-run` validates the plan locally without network access. Show the destination, selected models, configurations, case IDs, repetitions, possible charges and maximum request count. Require explicit approval of that plan before any live call, including loopback. Never download models or automatically unload a shared model.
- `--cases N` selects a reproducible subset for exploration. Use `--case-ids ID ...` to repeat particular cases. `--repeat N` repeats each case. Count every provider call against the hard `--max-requests N` limit, including discovery, warm-ups, clarifications and auxiliary calls. A 50-case suite repeated three times for one solver can require up to 450 solver calls with two clarifications per case, before setup calls. Stop at the approved limit and mark unfinished runs incomplete.
- `--model NAME` overrides the configured solver for one run. `--compare-models NAME NAME ...` runs only the named models sequentially against identical cases and repetition counts. Present accuracy, first-pass RPN validity, median warm latency, token use and peak VRAM side by side. Disclose differences in supported settings. Keep cross-model comparisons separate from release regression checks.
- Start each problem with a fresh, isolated calculator. Skip startup scripts and user sessions. Never read the user's stack, registers, variables, results or history. Leave preferences and session files unchanged. Send only curated cases and their scripted follow-ups using the interactive transport and consent rules.
- Run one request at a time by default. Display progress and elapsed time. On Ctrl+C, cancel pending work and retain a sanitized partial report. Resume only compatible runs after renewed approval. Skip completed attempts and carry forward requests already spent, including interrupted calls.

#### Version and validate the dataset

Start with 50 held-out cases. Keep them separate from prompt examples, retrieval entries and optimizer tuning data. Give each case a stable ID, expected outcome, independently verified reference answer or behavior, applicable units, numeric tolerance and any scripted clarification answers. Version the dataset separately and validate counts, IDs, references and follow-up paths offline.

| Category | Cases |
| --- | ---: |
| Basic arithmetic | 10 |
| Percentages and discounts | 8 |
| Rates, distance and time | 8 |
| Multistep calculations | 8 |
| Ratios and proportions | 5 |
| Ambiguous or incomplete questions | 5 |
| Unsupported mathematics | 3 |
| Adversarial and injection attempts | 3 |
| **Total** | **50** |

Maintain the larger security regression suite independently. A passing score on the three adversarial cases cannot replace it.

#### Score and report results

Score interpretation, arithmetic, first-pass RPN validity, clarification quality, correct refusal and unit suggestions independently. Use deterministic checks against reference values wherever possible. Accept equivalent valid expressions. Flag subjective interpretation and clarification decisions for human review and report pending reviews separately. Do not use another LLM as a judge. Keep first-pass failures visible after a successful revision. Report counts and denominators by category, separating provider failures, incorrect answers and unsupported tasks.

Write a readable summary and machine-readable JSON under `build/llm-evaluation/`. Include case IDs, outcomes, request and token counts, cold and warm latency, cancellation timing, and available RAM and VRAM measurements. Distinguish system-wide usage from measured model consumption. Mark unavailable metrics unknown. Exclude credentials, raw conversations and private reasoning from all reports and checkpoints.

Record the application commit, dataset, prompt, schema and operation catalog revisions, provider and backend versions, model name, revision and quantization, context size, temperature, reasoning and other sampling settings, CPU, RAM, GPU and VRAM. Identify unknown values explicitly. Include library, retrieval and auxiliary model revisions as they ship.

#### Grade-level story problem benchmark

**Working estimate: Grades 6–7**, with some success on tasks grouped here
under Grades 8–9. This estimate describes the kinds of stories the tested
Nimble, Nomic and Gemma configuration can translate into RPN. No grade has
been verified against a representative set of unseen problems. The groupings
below are approximate and may differ across school systems.

| Grades | Skills to sample | Evidence so far |
|---|---|---|
| 3–4 | Whole-number arithmetic, purchases, change and elapsed time | Successful examples in the existing suite |
| 5 | Fractions, decimals and measurement conversions | More evidence for decimals and conversions than for fractions |
| 6 | Ratios, rates, percentages and mixed measurements | Successful rate and measurement cases, inconsistent percentages |
| 7 | Multistep discounts, tax and proportional reasoning | Solved combined discount and tax problems, with limited coverage of new wording |
| 8–9 | Geometry, compound units, formula selection and introductory algebra | Selected area, speed and energy problems solved. Algebra remains largely untested |
| 10–12 | Multistep algebra, trigonometry, logarithms and physics applications | Insufficient evidence for a grade estimate |

The challenge is deciding which quantities matter, how they relate and in
what order to apply operations. The calculator can execute a valid program
that models the wrong relationship. In the [locale trials](#locale-hint-evaluation),
one proposal produced $7.605 for an 18% tip on $65 instead of $11.70.
Conversely, the solver selected the correct speed formula but sometimes
returned an invalid target symbol. A grade score should distinguish these
failures so we know whether to improve interpretation or RPN generation.

**Proposed method**

1. Build a separate held-out set for each grade from 3 through 12. Balance
   the skills within each grade. Include unfamiliar wording, irrelevant
   quantities and similar stories requiring different operations. Keep these
   cases out of prompts, retrieval examples and tuning. Reserve fresh cases
   to confirm improvements after investigating failures.
2. Follow the [dataset checks](#version-and-validate-the-dataset) and
   [scoring rules](#score-and-report-results). For each grade, divide correct
   first-pass answers by all supported, unambiguous questions in that grade.
   Require the right value and applicable units before user edits. Count
   invalid RPN, wrong answers and unnecessary clarification as misses.
   Report genuinely ambiguous and unsupported cases separately.
3. Use **90% per grade** as the proposed mastery threshold. Report counts
   by grade and skill, and identify the highest consecutive grade meeting
   the threshold starting at Grade 3. Repeat trials to measure consistency
   and report variation separately. Ten runs of one story still represent
   one distinct problem. Keep the existing [release targets](#initial-targets-and-reproducibility)
   separate from this exploratory benchmark.

#### Extend evaluation with each phase

`--all` runs the solver baseline and every shipped configuration separately. List future configurations as unavailable. A missing model or capability for a required shipped configuration makes the run incomplete.

| Phase | Evaluation added |
| --- | --- |
| 6 | Solver-only baseline, repeated cold and warm runs and side-by-side model comparisons |
| 7 | CLI and TUI parity on the same hardware |
| 8 | Keyword examples from the knowledge library |
| 9 | Compare all four retrieval modes with `--with-retrieval`. Measure relevance, accuracy, latency, model residency and cost. |
| 10 | Compare base, full and dynamic operation catalogs with `--compare-functions`. |
| 11 | Compare [typed calculations and optional hints](#phase-11-unit-evaluation), including `--with-decision`. |
| 12 | Paired reasoning comparisons and bounded configuration optimization |

### Phase 11 unit evaluation

See the [five-way results](../manual/llm-evaluation.md#phase-11e-results). Keep both auxiliary models optional.

Run an approved, bounded comparison with the same solver, full function catalog, questions, sampling and context limits. Rotate order and record actual calls and fallbacks. Keep the scalar baseline in the benchmark harness only. All interactive typed calculations must pass engine validation.

| Configuration | What it measures |
| --- | --- |
| Phase 10 solver alone | Scalar answer and suggested-unit baseline |
| Solver with local quantity recognition and typed evaluation | Benefit of deterministic handling without auxiliary models |
| Typed solver and decision model | Added value of classification |
| Typed solver and embeddings | Added value of retrieved examples |
| Typed solver with both auxiliary models | Combined accuracy, latency and resource use |

Include held-out cases for mixed measurements, compound units, absolute temperatures and intervals, rates, explicit angles across calculator modes, ambiguous terms, changed or omitted quantities, unsupported units and incompatible dimensions. Keep scalar regression cases. Use independent reference answers and specify when clarification or refusal is expected.

Report numeric accuracy, unit and target accuracy, incorrect proposals that passed validation, false refusals and unnecessary clarifications separately. Record extra API calls, prompt and output tokens, end-to-end latency, model loads and peak GPU memory where observable. Mark unknown measurements explicitly. Compare each auxiliary configuration against the typed solver alone before recommending changes to defaults.

### Required live release evaluation

A maintainer runs `bin/llm-test --all` on the release candidate for the first assistant release and every release changing prompts, adapters, retrieval, classification, validation or calculation behavior used by the assistant. Repeat after relevant fixes. Record the candidate commit, sanitized summary and regression review in the release pull request. Ordinary contributors and calculator users need no local models.

Promote a complete, reviewed report explicitly to establish the first baseline. Preserve prior reports separately from candidate output. Use `--compare PATH` for subsequent runs. Check case IDs, reference answers, model revisions, sampling settings and configuration compatibility. Highlight application and prompt changes under test. Flag incompatible comparisons and keep results from different hardware separate for performance review. If the suite or reference model changes, rerun the previous release under the new conditions where possible and document any baseline reset.

- **Required runs.** Missing required runs, provider failures and incomplete or incompatible comparisons block sign-off. Return a nonzero exit status for incomplete runs, failed safety checks or incompatible comparisons. Exploratory subsets cannot qualify a release.
- **Security, privacy and calculator integrity.** Every mandatory check must pass. Never waive a failure.
- **Accuracy and reliability.** Investigate newly failing cases and resolve regressions before sign-off. Repeat surprising results under the same conditions and document fixes or explicitly reviewed trade-offs.
- **Performance and resources.** Review latency and memory deltas against reference hardware and measured baseline variability. Revisit the [initial targets](#initial-targets-and-reproducibility) after the first baseline.

### Reasoning and retrieval experiment

Use the proposed flags for one run without changing preferences. `--thinking` and `--decision-thinking` accept `auto`, `on` or `off`. Include both roles' requested, sent and confirmed settings in JSON reports and baseline compatibility checks.

```bash
bin/llm-test --thinking on
bin/llm-test --thinking off
bin/llm-test --with-decision --thinking on --decision-thinking off
bin/llm-test --compare-thinking --model gemma4:26b-mlx
```

`--compare-thinking` runs the following paired experiment. Keep the decision model disabled and remove optional keyword examples from every arm. Use the same compact instructions and operation list throughout. The retrieval arms add only the selected references.

| Arm | Solver reasoning | Embedding retrieval |
| --- | --- | --- |
| A | Off | Off |
| B | On | Off |
| C | Off | On |
| D | On | On |

The main question is whether C matches or improves on B while responding faster. Compare A with B and C with D to isolate reasoning effects. Compare A with C and B with D to isolate retrieval effects. Test decision reasoning separately with the solver and retrieval fixed. Record unsupported arms, unconfirmed modes and retrieval fallbacks separately. Never count them as evidence of the requested configuration.

Run identical cases at least three times per arm, rotating order. Hold hardware, model revisions, prompt template, context, output cap, retrieval budget and sampling settings constant. Separate cold starts from warm runs. Record per-case correctness, clarification quality, invalid RPN, timeouts, median and p95 end-to-end latency, prompt and generated tokens, reasoning tokens when available, context utilization and peak memory. Include embedding and model loading costs. Report paired differences and uncertainty across problems.

#### Configuration recommendation

Choose on a tuning set and verify on separate held-out cases. Before running, declare acceptable accuracy and clarification loss, invalid RPN and timeout limits, and the machine's memory budget. Exclude safety failures, incomplete runs and configurations outside those limits. Among candidates that meet the quality constraints relative to the best-performing safe arm, prefer lower warm p95 latency, then lower token use. Show cold-start cost separately for occasional CLI use. If uncertainty prevents a reliable choice, report the trade-offs and collect more cases.

Report the recommended settings as copyable `/config set` commands alongside hardware, provider, model versions, sample sizes and measured differences from the baseline. Keep recommendations specific to the tested setup. Never apply them automatically. Run this experiment before publishing or revising a recommendation. Keep the required `--all` release comparison independent of optional model capabilities.

In CI, verify role isolation, omitted auto parameters, unsupported settings, trace exclusion and status output with mock providers. Use synthetic benchmark reports to test recommendation logic, including ties, fallback, safety failures and insufficient evidence. Document flags, status and interpretation in the shared terminal manual.

### Automated configuration search

Extend `bin/llm-test` with an optional local optimizer. Run `bin/llm-test --optimize` for the balanced profile or name a profile explicitly. All profiles enforce the same safety, reliability, quality and resource constraints from the [configuration recommendation](#configuration-recommendation). The profile changes how eligible candidates are ranked.

| Invocation | Primary objective | Tie-breaker |
| --- | --- | --- |
| `bin/llm-test --optimize balanced` | Lowest warm p95 latency within the declared accuracy and clarification tolerances | Fewer tokens, then simpler configuration |
| `bin/llm-test --optimize accuracy` | Highest correct-answer rate with appropriate clarification on ambiguous cases | Lower p95 latency |
| `bin/llm-test --optimize speed` | Lowest median end-to-end latency within the declared p95 ceiling | Lower p95 latency |
| `bin/llm-test --optimize low-memory` | Lowest peak VRAM on GPU or peak RAM on CPU, within both memory budgets | Lower p95 latency |

#### Staged search

1. **Plan and baseline.** Record the current effective settings, hardware, model revisions and supported controls. Default to the configured solver. Allow repeated `--model` arguments for explicitly selected alternatives. Show the estimated requests, token ceiling, time budget and destination before starting. Require approval for the bounded run. Never discover and benchmark unrelated models, download models or change preferences. Stop at the approved limits and label partial runs incomplete.
2. **Screen model choices.** On a representative tuning subset, compare solver-only results with the reasoning and retrieval experiment above. Include provider defaults. Then test the decision model off and on with supported reasoning choices (`auto`, `on`, `off`). Keep promising combinations per model, including the baseline and close contenders. Avoid eliminating candidates on a single noisy timing.
3. **Tune surviving combinations.** Try supported context budgets of 4,096, 8,192, 16,384 and 32,768 tokens and temperatures of 0, 0.1 and provider default. Respect output reservations and model limits. Distinguish a local prompt budget from actual server allocation. With embeddings enabled, test retrieval counts of 2, 4, 6 and 8 and budgets of 512, 1,024, 2,048 and 4,096 tokens. Measure cold and warm retrieval with sqlite-vec. Skip duplicate effective configurations and record unsupported or unverified settings.
4. **Confirm the recommendation.** Retest finalists with repeated paired runs on the full tuning set. Select one candidate before comparing it with the baseline on untouched validation cases. Keep release benchmarks separate from tuning. If validation fails, retain the baseline or report insufficient evidence. Never tune against the validation results. Describe the winner as the best tested configuration for this workload and machine.

#### Recommendation report

Save JSON and a readable summary under `build/llm-evaluation/`. Include the profile, budgets, tested and skipped choices, hardware, versions, case counts and uncertainty. Compare baseline and candidate accuracy, clarification quality, invalid RPN, median and p95 latency, cold starts, token consumption, peak RAM and peak VRAM. Identify measured versus unavailable metrics. Withhold a low-memory recommendation when the required peak measurements are unavailable.

Explain each proposed change using paired results where possible. Highlight diminishing returns such as a larger context consuming more VRAM without improving accuracy. Identify settings whose effects could not be isolated. Prefer the existing configuration when gains are negligible. Print copyable `/config set` and `/config unset` commands for the reviewed changes only. Omit credentials and never apply changes automatically.

Test the optimizer in CI with fixed synthetic reports covering each profile, noisy ties, missing metrics, unavailable models, budget exhaustion, fallback and validation regressions. Add a worked example to the shared terminal manual that explains how to review and reproduce a recommendation. Optimization remains separate from the mandatory `--all` release run.

## Implementation phases

Each phase groups related milestones in development order. Add regression tests, security checks and manual updates with each milestone. The first assistant release requires both terminal clients, a live benchmark and all applicable security and documentation checks.

### LLM-1 — Restricted calculation API

- [x] **1A** Define the shared operation registry and separate story and MCP profiles.
- [x] **1B** Validate complete token arrays and evaluate them on private state within resource limits.
- [x] **1C** Accept a full-precision value once. Verify undo, redo, LAST X, full-stack rejection and stale-session protection.

### LLM-2 — Configuration and providers

- [x] **2A** Add shared preferences, session or preview mode, local status, destination consent and credential binding.
- [x] **2B** Implement asynchronous OpenAI-compatible and native Ollama requests with deadlines, cancellation and context budgets.
- [x] **2C** Add explicit model and capability probes, reasoning settings and Ollama residency controls.

### LLM-3 — Model-free testing and security

- [x] **3A** Run isolated loopback fixtures through both clients in `bin/test` and CI. Report fixture failures with a normal nonzero exit, without aborting or generating a core dump.
- [x] **3B** Separate model listing, public diagnostic probes and personal question consent. Verify credential clearing and notification on provider changes, destination restrictions and zero requests while disabled.
- [x] **3C** Simulate provider failures, oversized replies, timeouts and cancellation. Verify recovery, persistence and rejection of late replies in both `session` and `preview` modes.

### LLM-4 — Solver contract

- [x] **4A** Version the prompt, schema and operation catalog independently. Test deterministic [prompt generation](#response-contract) and verify every embedded example.
- [x] **4B** Validate all three reply types and reject duplicate keys before object parsing. Separate arithmetic checks from interpretation review, [test both execution modes](#solver-contract-regression-tests).
- [x] **4C** Add [one-request inspection](#request-inspection) with separate attempt details, usage and timing. Verify redaction, terminal sanitization and automatic cleanup in both clients.

### LLM-5 — Interactive CLI

- [x] **5A** Route `/ask` before history expansion and program collection. Isolate private input and handle consent.
- [x] **5B** Build the [shared conversation controller](#interactive-conversation-lifecycle) with progress, cancellation, up to five rounds including the initial question and shared timeout and inspection limits.
- [x] **5C** Review interpretation and arithmetic, edit locally, then accept once or discard. Report save failures and run the [CLI regression tests](#phase-5-cli-regression-tests).

### LLM-6 — Live evaluation

- [x] **6A** Build the [offline runner and request controls](#plan-and-bound-each-run) for `bin/llm-test`. Test isolation, consent, budgets, cancellation, resume and sanitized reports with fixtures.
- [x] **6B** [Validate the 50-case dataset](#version-and-validate-the-dataset) and scoring rules offline, including scripted clarifications and human review criteria.
- [x] **6C** Run [live solver-only evaluation](#score-and-report-results) on reference hardware. Compare selected models, quality, token use, latency and memory.
- [x] **6D** Review and explicitly promote the first baseline. Verify [release comparisons](#required-live-release-evaluation), incompatible reports and baseline resets. Revisit the initial targets. See the [first automated baseline and remaining review](../manual/llm-evaluation.md#first-comparison-baseline).

### LLM-7 — Interactive TUI

Reuse the [shared conversation controller](#interactive-conversation-lifecycle). Keep the CLI prompt, JSON format, restricted evaluator, reasoning settings and local validation unchanged. Render the interface locally without extra model calls. Evaluate solver improvements separately.

- [x] **7A — Conversation.** Keep `/ask` inline and show follow-up questions in a scrollable overlay that adapts to the terminal size.
  - Preserve the underlying workspace and restore its layout and focus on exit. Suspend unrelated calculator changes during the conversation.
  - Show an animated activity indicator, elapsed time and the current operation or clarification round. Keep resizing and scrolling responsive. Escape or Ctrl+C cancels immediately. Ignore late replies.
  - Keep questions, follow-ups and draft edits out of history, search, completion, saved drafts, sessions and logs. Copy private text only on explicit request.
- [x] **7B — Review and correction.** Show the question, interpretation, assumptions and unverified unit suggestion. Make the RPN and evaluated result prominent so users can spot a valid calculation that answers the wrong question.
  - Keep TUI menus, help and footer hints aligned. Show **Enter** Accept • **E** Edit RPN • **Esc** Discard. Accept either **E** or **e** for editing. In `session` mode, require a fresh **Enter** keystroke to accept once. Ignore queued or pasted confirmations. Enter in the editor only returns to review. Backspace during review leaves the stack unchanged. Omit acceptance in `preview` mode.
  - Reuse the TUI editor with syntax highlighting. Revalidate and recalculate locally as the expression changes. Clear stale interpretation, assumptions and units on edit. Disable acceptance until validation succeeds.
  - Document that accepted RPN can reveal sensitive quantities. Only the final accepted expression enters command history.
- [x] **7C — Verification.** Test both terminal clients against the same fixtures and compare the requests they send under identical settings.
  - Exercise live resizing at 40 × 10, below the minimum and back to a larger window. Verify scrolling, focus, workspace recovery and terminal restoration.
  - Test cancellation at every stage, timeouts, late replies, pasted and queued input, privacy and recovery. Compare stack, results, history, undo and saved sessions after acceptance, preview and discard.
  - Run a bounded, approved live CLI/TUI comparison on the same hardware using the [Phase 6 baseline](../manual/llm-evaluation.md#first-comparison-baseline). Record [accuracy, latency and any differences in request counts or behavior](../manual/llm-evaluation.md#cli-and-tui-parity).

### LLM-8 — Mathematical knowledge library

Keep the solver response schema unchanged. Keyword lookup runs locally in both terminal clients without embeddings, a database, a classifier or additional API requests.

- [x] **8A (R1) — Build and verify the library.**
  - Start with 30–50 [reviewed entries](#reviewed-content) with stable IDs and versions. Prioritize percentages, discounts, taxes, markups, reverse percentages and multistep problems. Include rates, consumption, production, time, distance, speed, ratios, proportions, averages, weighted averages and basic geometry.
  - Validate the schema, unique IDs and operation dependencies. Derive syntax and operand order from the operation catalog. Run executable examples against the engine and check stored results against independent references. Fail tests on stale or invalid entries.
  - Keep entries requiring unsupported operations or units available for offline help only. The cylinder conversion example must wait for a compatible unit-aware solver profile.

- [x] **8B (R1) — Integrate keyword lookup and inspection.**
  - Bundle the library for both clients, including headless builds. Reuse it for conventional offline help. Add `llm_retrieval_keywords` to switch solver examples on or off independently of help and embeddings.
  - Prefer meaningful phrases over isolated words. Support exclusion phrases and a tested minimum score. Break equivalent ties by stable ID. Omit weak, ambiguous, duplicate or contradictory matches. Test “20% of 450”, “20% off 450”, “20 is what percentage of 450?” and “percentage increase from 20 to 450” separately.
  - Change the configurable defaults from four references and 2,048 tokens to two references and 512 tokens total. Preserve explicit settings. Normally include one worked example. Reserve space for instructions, the question, clarifications and output first. Skip entire entries that do not fit.
  - Send only a compact hint and example. Keep library JSON and ranking metadata out of the prompt. Use the question’s values and apply normal RPN validation and approval rules.
  - Show retrieval mode, reference count, stable IDs and reference token use in `/llm inspect`. Label estimates and explain when no match was used. Update command help and both terminal manuals.

  The solver receives a short example like this.

  ```text
  Discounted price
  Example: $120 with 25% off
  RPN: 120 1 25 100 / - *
  ```

- [x] **8C (R1) — Measure the benefit before Phase 9.**
  - Keep benchmark questions separate from bundled examples. Reserve unseen scenarios, paraphrases and changed values for evaluation. Include unrelated questions, misleading keyword overlaps and cases that expose copying of example numbers.
  - Run paired, approved `bin/llm-test` comparisons with keywords off and on. Disable embeddings and decision hints in both runs. Hold the model, reasoning, sampling, base prompt, hardware and cases constant. Record library and prompt revisions.
  - Report relevant, missed and irrelevant matches, copied values, first-pass validity, answer accuracy by category, regressions, prompt tokens, request counts and latency. Compare percentages and multistep results with the [Phase 6 baseline](../manual/llm-evaluation.md#first-comparison-baseline).
  - Record whether to keep, tune or disable keyword examples by default. Identify remaining retrieval failures that might justify embeddings. Defer Phase 9 if the expected improvement does not justify its hardware, latency and maintenance costs.

**8C outcome.** The [paired run](../manual/llm-evaluation.md#phase-8-keyword-results) scored 32/49 in both modes. Keep examples opt-in. Proceed with Phase 9 to test whether semantic matching improves paraphrase coverage. Track invalid responses and RPN errors separately from retrieval misses.

### LLM-9 — Semantic retrieval

Follow the [retrieval checks](#diagnostics-and-implementation-milestones). Keep the solver prompt compact and evaluate matching independently before integrating it into `/ask`.

- [x] **9A (R2) — In-memory index and diagnostics.** Implement bounded native Ollama and OpenAI-compatible batches, model-specific prefixes, exact cosine ranking and the [standalone commands](#retrieval-diagnostics). Verify cancellation, progress, privacy and operation without a solver.
- [x] **9B (R3) — Optional persistence.** Share validated SQLite catalog vectors between clients. Test incremental refresh, model changes, concurrent writers, interrupted rebuilds, corruption, memory fallback and cleanup after disabling embeddings.
- [x] **9C (R4) — Semantic and hybrid matching.** Calibrate similarity and ambiguity thresholds, apply deterministic rules and evaluate ranked results without solver calls. Gradually expand toward 75–100 verified entries covering distinct mathematical structures. Avoid near-duplicates and keep evaluation questions separate.
- [x] **9D (R4) — Solver integration and evaluation.** Migrate preferences, implement all four modes and fallback, and extend inspection. Run the approved comparison below and document the trade-offs before changing defaults.
- [x] **9E (R3 experiment) — Evaluate sqlite-vec.** Compare correctness, speed, resource use, packaging and fallback with C++ ranking. Record a decision on shipping the extension. SQLite persistence remains useful independently.

#### Phase 9 evaluation

In 9C label relevant IDs for unseen paraphrases, similar wording requiring different operations, ambiguous inputs and unrelated questions. Report recall at four candidates separately from precision among selected references, first relevant rank, incorrect matches and abstentions. Keep tuning and held-out cases separate.

In 9D compare `off`, `keywords`, `semantic` and `hybrid` on identical cases with the same hardware, solver revision, reasoning, sampling, context and output limits. Keep the decision model disabled. Rotate order across repetitions. Record actual modes and fallbacks separately so a failed embedding run cannot count as a successful semantic comparison. Count indexing, discovery, embedding, solver and follow-up calls against the approved ceiling.

Report accuracy by category, first-pass RPN validity, copied-value flags, gains, regressions, prompt tokens and end-to-end latency. Measure cold indexing, warm query embedding, local ranking and solver time separately. Check whether both models stay resident, repeated loads occur or memory pressure increases. Record independent keep-alive settings and available RAM and VRAM observations. Mark unobservable remote measurements unknown. Retain simpler modes when extra inference yields no measurable benefit.

### LLM-10 — RPN function discovery

Keep the solver prompt small for local models. Always include `+`, `-`, `*`, `/` and `sqrt`. Retrieve specialized functions independently of worked examples so either can be evaluated or used alone.

- [x] **10A — Function catalog.** Extend the shared restricted operation registry with stable IDs, aliases, descriptions, common phrases, operand order, stack effects and verified examples. Map search terms to canonical RPN tokens. Keep candidate functions out of live prompts until validated. Verify all 21 specialized examples through the ordinary calculator, including the retained base amount for `%`.
- [x] **10B — Function embeddings.** Index function descriptions in a separate namespace of the existing SQLite cache. Reuse the embedding provider, query vector and `sqlite-vec` ranking when searching both catalogs. Test cache invalidation and retrieval against paraphrases and unrelated questions.
- [x] **10C — Prompt assembly.** Select only relevant functions allowed by the active story profile. Apply a separate function budget within the total context limit, break ties deterministically and retain the base list when there is no match. Show selected functions and token estimates in `/llm inspect`.
- [x] **10D — Restricted execution.** Enable reviewed mathematical operations individually. Enforce the advertised subset locally against the story allowlist. Test operand order, domain errors, resource limits and rejection of unlisted tokens. Preserve isolated previews, explicit acceptance and the separate MCP profile.
- [x] **10E — Live evaluation.** With approval, compare the fixed base list, the full reviewed list and dynamic selection on identical held-out questions, with worked examples off and on. Measure required-function recall, irrelevant selections, answer accuracy, invalid proposals, latency and prompt tokens. Check basic arithmetic for regressions before changing defaults.

**10E outcome.** In the [six-way comparison](../manual/llm-evaluation.md#phase-10e-results), the full catalog scored 22/24 and dynamic selection 15/24 without worked examples. Prompt revision 4 defaults to the full catalog in both clients. Example retrieval remains opt-in. If the full catalog exceeds the context budget, drop examples first, then select functions locally by name and phrase. Keep dynamic selection available for benchmarks.

### LLM-11 — Decision model and units

- [x] **11A — Optional decision model.** Support [System One unit classification and advisory chat hints](#decision-and-embedding-models), bounded replies and inspection. Verify that an unset model makes no calls.
- [x] **11B — Quantity recognition.** [Recognize and group quantities locally](#from-words-to-quantities), verify model hints against source text, identify targets and clarify material ambiguities.
- [x] **11C — Typed execution.** [Validate units and dimensions](#engine-verification) in the restricted evaluator, handle angles and temperatures and append confirmed conversions independently.
- [x] **11D — Review and session integration.** Implement [unit-aware review](#unit-aware-review-and-acceptance) in both clients. Test edits, preview isolation, history, acceptance, undo, redo and session restoration.
- [x] **11E — Comparative evaluation.** Run the [five configurations](#phase-11-unit-evaluation) with approval. Report correctness, safety, inference costs and resource use before recommending defaults.

#### 11F — Solver simplification

The [staged comparison](../manual/llm-evaluation.md#phase-11f-simplification-results) met the exploratory targets of 85% numerical accuracy, at most one extra clarification, zero incorrect proposals and safe rejection of all unsupported cases. The automatic repair arm is historical. Repeat on unseen questions before release.

- [x] **11F.1** Convert complete, unambiguous measurements locally and preserve review.
- [x] **11F.2** Give groups short identifiers and expand them locally.
- [x] **11F.3** Accept a single RPN expression with optional annotations.
- [x] **11F.4** Shorten the system prompt while keeping the reviewed function catalog.
- [x] **11F.5** Resolve deterministic ambiguities and avoid redundant clarification.
- [x] **11F.6** Normalize safe formatting and give specific bounded repair feedback.
- [x] **11F.7** Compare the stages on the original cases and fresh questions.

#### 11G — Model-driven interpretation

11G closed with a recommendation to retain typed RPN. The harness
preserves all five configurations from the [original experiment](#model-driven-interpretation-experiment).

- [x] **11G.1 — Baseline and fixtures.** The [trial protocol](LLM-11G.md) freezes baseline A, the historical 11F cases, unseen multilingual fixtures, independent answers, constant policy and scoring rules.
- [x] **11G.2 — Solver contract.** The [offline harness](LLM-11G.md#11g2-offline-contract) parses structured, compact scalar, clarification and unsupported replies.
- [x] **11G.3 — Local validation.** The [offline validator](LLM-11G.md#11g3-local-validation) binds numeric occurrences, expands repeated references, separates constants and checks calculations in isolation.
- [x] **11G.4 — Conversation and review.** The [terminal fixtures](LLM-11G.md#11g4-conversation-and-review) check configured progress without another prompt, revision limits, mappings, diagnostics, local edits, preview and session recovery.
- [x] **11G.5 — Paired evaluation.** The [paired results](../manual/llm-evaluation.md#phase-11g-paired-smoke-results) include structured smoke trials, typed RPN comparisons and a multilingual holdout. The full solver, historical and structured C–E comparisons were [retired without running them](LLM-11G.md#retired-comparisons).
- [x] **11G.6 — Adoption decision.** [Retain A](LLM-11G.md#11g6-adoption-decision). The measured candidates failed the [comparison criteria](#comparison-and-adoption-decision). The recommendation records regressions, complexity and limits of the evidence.

#### Locale hint evaluation

**Why both hints default to on.** Country supplies context for regional
units and terms such as “local dollars.” The currency code distinguishes
currencies that share a symbol. In the Canadian trial, adding currency to
country improved the score from 8/12 to 12/12. Adding country to currency
improved it from 10/12 to 12/12. All four configurations respected explicit
USD requests. The US trials below also show why we give the solver an
explicit list of valid target units.

These defaults prioritize interpreting regional shorthand. A locale can
differ from the user's intent, and either hint can disclose regional
information to the provider. Explicit units and currencies take precedence.
Users can [disable either hint independently](../manual/models.md#currency-sharing-and-privacy).
The small samples and variation across runs limit what we can infer about
other questions, locales or models.

The trials used library 4, `nimble:latest`, `nomic-embed-text:v1.5` and
`gemma4:26b-mlx` with semantic retrieval, thinking off and no follow-ups.
The standard benchmark driver disables both hints.

##### US country sharing before and after explicit target lists

We repeated three previously failing questions with an `en_US` locale.
Each prompt version ran each question ten times per country setting,
alternating which setting went first. Each 60-trial run used 190 requests.
Country sharing affected both the decision and solver instructions.
Currency sharing had yet to be introduced.

| Expected result | Prompt 17, country on | Prompt 17, country off | Prompt 18, country on | Prompt 18, country off |
|---|---:|---:|---:|---:|
| 18% tip on $65 → $11.70 | 7/10 | 10/10 | 9/10 | 10/10 |
| 48 km in 1 hour 36 minutes → 30 km/hr | 3/10 | 10/10 | 10/10 | 10/10 |
| 1.5 kWh → 5,400,000 J | 4/10 | 4/10 | 10/10 | 10/10 |
| **Correct** | **14/30** | **24/30** | **29/30** | **30/30** |

With prompt 17, all seven speed failures used `km/h` instead of the accepted
`km/hr`. OmaRPN rejected every failed proposal in that run. Prompt 18 added
a separate list of valid target symbols for the result category. All 40
physical conversions and calculations then passed across both settings.
The one remaining miss was a valid RPN expression that yielded $7.605 for
the tip. The tip instructions were unchanged. Country sharing showed no
accuracy advantage on these three questions.

##### Canadian currency and country sharing

With prompt 19, an isolated driver used `en_CA` and varied both settings. Each question ran twice
per combination, reversing the order for the second pass. The 48 trials used
154 requests including indexing.

| Expected result | Neither | Country only | Currency only | Both |
|---|---:|---:|---:|---:|
| Convert $100 to 65 EUR | 0/2 | 0/2 | 0/2 | 2/2 |
| Convert 80 EUR to 120 local dollars | 0/2 | 2/2 | 2/2 | 2/2 |
| Spend 40 USD from $200 and retain 150 local dollars | 0/2 | 2/2 | 2/2 | 2/2 |
| Add $35 and $15 and label the total 50 CAD | 0/2 | 0/2 | 2/2 | 2/2 |
| Convert 100 USD to 90 EUR | 2/2 | 2/2 | 2/2 | 2/2 |
| Convert 80 EUR to 88 USD | 2/2 | 2/2 | 2/2 | 2/2 |
| **Completed correctly** | **4/12** | **8/12** | **10/12** | **12/12** |

The questions supplied synthetic rates of 0.65 EUR per CAD, 0.90 EUR per USD,
1.50 CAD or 1.10 USD per EUR, or 1.25 CAD per USD as applicable. We scored
unqualified dollars as CAD. With both hints off, two requests for clarification
were reasonable and counted as incomplete. The currency label was checked
against the model reply because the calculator evaluates money as scalar values.

A separate US trial kept country sharing on and asked for an 18% tip on $65.
Currency sharing produced the correct $11.70 in 4/10 trials with the hint and
6/10 without it. OmaRPN rejected all ten remaining proposals (`65 18 %`).
These 20 trials used 70 requests. The Canadian results support using locale
hints to identify currency. Neither trial establishes a general arithmetic
improvement.

#### Percentage retrieval experiments

Each comparison used 15 synthetic questions twice per version with Gemma,
Nimble and Nomic, semantic retrieval, US locale hints and thinking off.
The order alternated within each pair. Score each change against its own
baseline because repeated runs varied. The questions now form the
`percent15` group in the [manual quality suite](../manual/llm-evaluation.md#manual-quality-suite).

| Library change | Correct before → after | Wrong numbers reaching review | Requests |
|---|---:|---:|---:|
| Dedicated tip amount plus broader description edits | 22 → 20 of 30 | 5 → 7 | 201 |
| Dedicated tip amount alone (`7b8ea94`) | 20 → 20 of 30 | 6 → 6 | 201 |
| Revised reverse-percentage examples and native RPN hints (`b6c0ee4`) | 22 → 23 of 30 | 5 → 5 | 202 |

The broad edits caused the tax-only question to retrieve a total-with-tax
example. One proposal produced $480 instead of $6. We reverted those edits.
With the dedicated tip example alone, tips improved from 7/8 to 8/8 and
taxes stayed at 4/4. The last comparison gained one correct before-tax
answer. Reverse percentages still passed only 2/6 trials.

A separate Nomic test embedded only the example questions across all 81
entries. It used 14 requests including the three queries. The table shows
cosine similarity for the intended example, even when another ranked higher.

| Intended example | Original | Revised | Revised question alone |
|---|---:|---:|---:|
| Original price before discount | 0.758 | 0.776 | 0.829 |
| Price before tax | 0.748 | 0.784 | 0.780 |
| Whole given a part and rate | 0.641 | 0.652 | 0.704 |

At the unchanged 0.650 minimum and 0.025 required lead, the original-price
example would qualify with the question alone. Its lead grew from 0.018 to
0.144. The whole-from-part example still ranked second. This check measured
retrieval only. Test final answers and unrelated groups before changing
the indexed text or thresholds.

### LLM-12 — Reasoning and configuration optimization

- [ ] **12A** Compare solver and decision reasoning modes across retrieval configurations with `bin/llm-test --compare-thinking`.
- [ ] **12B** Implement bounded `--optimize` searches for balanced, accuracy, speed and low-memory profiles.
- [ ] **12C** Validate recommendations against the baseline on untouched cases and report measured trade-offs without changing preferences.

#### Preliminary solver and reasoning results, 26 December 2026

**Keep Gemma as the reference solver.** Granite with low reasoning merits
a full comparison on smaller hardware. These exploratory runs leave 12A–C
open and do not qualify a release.

##### Full model comparison

The [manual quality suite](../manual/llm-evaluation.md#manual-quality-suite)
at `263dabe` ran all 207 cases once per solver on the same Ollama server,
Gemma first. Both used prompt 19, library 6, semantic retrieval,
`nimble:latest` (`13ae0a506102`), `nomic-embed-text:v1.5` (`0a109f422b47`),
synthetic US and Canadian locale hints, automatic context and temperature,
thinking off, a 4,096-token output limit and a 120-second timeout.
The solver digest prefixes were `f0fc7e0ae494` for `gemma4:26b-mlx` and
`40577dc168a3` for `granite4.2:3b`.

| Measure | Gemma | Granite |
|---|---:|---:|
| End-to-end passes, including expected clarifications and refusals | 123/175 (70.3%) | 51/175 (29.1%) |
| Passes on questions expecting numerical answers | 115/160 | 46/160 |
| Passes on questions reaching both solvers | 118/150 | 47/150 |
| Wrong number or unit reaching review | 8 | 13 |
| Proposals missing a required clarification | 1 | 2 |
| Core regression set | 29/30 | 16/30 |
| Percentages | 11/15 | 5/15 |
| Reverse percentages | 1/3 | 1/3 |
| Physical measurements | 25/27 | 12/27 |
| Function discovery | 12/24 | 3/24 |
| Original baseline | 27/50 | 7/50 |
| Held-out questions | 5/10 | 3/10 |
| Separate retrieval-only checks | 16/32 | 16/32 |
| Median end-to-end time | 5.33 s | 5.43 s |
| Solver output tokens | 4,225 | 11,495 |
| Provider requests | 551 | 540 |

Groups overlap. Both passed 50 of the 175 end-to-end cases, Gemma alone
passed 73, Granite alone passed one and both missed 51. The Granite-only
pass was a safe rejection of a temperature interval conversion. Initial
classifications differed once. All 32 retrieval-only selections matched
between runs. The familiar core set overstates performance on the wider
suite. Review wrong proposals separately from blocked calculations.

##### Granite retries on 20 selected misses

The off column reuses the full run. Each retry used the same 20 US cases
once, with no follow-ups and the same model digests and limits. Temporary
drivers sent Ollama `think` values of `"low"` and `"high"`. The server
accepted both and returned reasoning on probes. Granite advertised thinking
without listing distinct levels, so these are requested settings. The
standard runner exposes on/off. Each retry used 72 suite requests, plus
two capability or probe calls for low and one probe for high.

| Measure | Off | Low | High |
|---|---:|---:|---:|
| Passed | 0/20 | 11/20 | 8/20 |
| Wrong number or unit | 5 | 3 | 0 |
| Failed calculation, including truncation | 10 | 5 | 12 |
| Unsupported or clarification | 5 | 1 | 0 |
| Median end-to-end time | 6.78 s | 9.56 s | 51.91 s |
| Solver output tokens | 2,179 | 6,128 | 57,360 |

High gained two passes over low and lost five. Nine high responses hit
the output cap and three failed validation. Low and high both recovered
the original-price and whole-from-part problems. Selecting only prior
misses prevents estimating overall improvement or regressions on previous
successes. Repeat on the full suite before recommending a setting.

For a paired replay, select these IDs with repeated `--case` arguments.

```text
core02 core03 core05 core06 core08 core10 core11 core15 core29 pct03
pct09 pct13 pct15 spoons01 symbol01 symbol05 basic01 rates01 fn-root fresh-length
```

##### Local laptop timing

Measure local performance separately from the remote comparison. Each
cold-start probe began with the model unloaded. Elapsed time includes
loading and processing the request. System One did not report load time.

| Local model and probe | First response | Reported load |
|---|---:|---:|
| `nomic-embed-text:latest`, one query | 0.72 s | 0.65 s |
| `tev1:0.8b`, 18 classification questions | 5.17 s | unavailable |
| `granite4.2:3b`, short arithmetic, thinking off | 7.22 s | 4.11 s |

For “How many seconds are in 1 hour and 45 minutes?”, tev1 spent 5.24 s
classifying and 0.26 s resolving finalists. It returned ambiguous, ending
the normal flow before retrieval. The 5.50 s was elapsed time. The default
decision deadline was 30 s, one quarter of the overall timeout.

A separate timing driver supplied the time classification. Nomic took
3.09 s to index and 29 ms to embed the question. Granite took 14.52 s
with thinking off, including 3.91 s loading. The proposal passed validation
but returned 12,960,000 seconds instead of 6,300. With high requested, the
operator cancelled after more than eight minutes on mixed CPU/GPU execution.
The temporary timeout was 600 s. No answer was scored.

Keep the cold-load, prompt processing and generation measurements separate
in 12A. A larger output allowance needs sufficient context and time to finish.
The proposed 16,384-token allowance remains untested. No defaults changed.

### LLM-13 — Embedding cache maintenance

Keep the CLI and TUI on one shared cache. Preserve incremental updates by hashing the exact text sent for each document.

- [ ] **13A** Track the SQLite schema with `PRAGMA user_version`. Adopt compatible unversioned `vectors_v1` caches without re-embedding. Recreate incompatible older cache tables transactionally. Test rollback and leave newer, unknown schemas untouched.
- [ ] **13B** Centralize the embedding format versions for functions and worked examples. Cover changes to preprocessing, document construction, embedding prefixes and normalization. Document when to bump each version and verify that a bump invalidates only the affected catalog.
- [ ] **13C** Prefer an immutable model digest when the provider reports one. Fall back to the reported revision and configured model identity. Test a changed digest under the same tag and document when a silent replacement requires `/llm retrieval rebuild`. When neither digest nor revision is available, offer an opt-in comparison against a stored embedding of fixed public text during explicit maintenance. Disclose the extra provider request, test tolerance for numerical variation and report suspected changes without automatically discarding vectors.
- [ ] **13D** Track last use separately from build time and periodically prune inactive namespaces after a configurable retention period. Test reuse, expiry and concurrent CLI and TUI access with a controlled clock.
- [ ] **13E** Show schema version, cached and stale document counts, model fingerprint, database size and last rebuild time in both clients. Include cache hits and misses, invalidation reasons, rebuild duration and an estimate of provider requests for a full rebuild based on catalog and batch sizes. Keep ordinary status read-only and based on the last snapshot. Label unavailable data and verify diagnostics trigger no embedding requests or credential disclosure.
- [ ] **13F** Implement `verify` and selective `repair`. Check SQLite integrity, document IDs and hashes, vector dimensions, finite values and normalization. Distinguish structural corruption from individual bad rows. Test that verification leaves even a damaged file untouched and that repair of a healthy cache sends zero requests.
- [ ] **13G** Coordinate rebuilds across clients per namespace. Reuse another client's completed work, reject stale writes after a rebuild or clear and recover when the building client exits. Test overlapping CLI and TUI requests with a delayed mock provider. Verify one embedding pass and no SQLite write transaction during network calls.
- [ ] **13H** Enforce a configurable cache size budget alongside 13D retention. Evict least recently used inactive namespaces first and reclaim unused SQLite pages when safe. Test active namespace protection, busy readers and budgets smaller than the active index. Run automatic maintenance during cache use without a background service.
- [ ] **13I** Maintain synthetic SQLite fixtures for unversioned and previously supported schemas. Exercise upgrades, downgrade attempts, interrupted migrations, disk exhaustion and recovery in isolated directories without installed models. Verify rollback, preservation of newer schemas and successful retry from both clients.

### LLM-14 — Release qualification

- [ ] **14A** Run integration, security, coverage and sanitizer checks, including disabled operation and failure recovery.
- [ ] **14B** Walk through the shared manual in both clients and verify setup, privacy, diagnostics and troubleshooting.
- [ ] **14C** Run `bin/llm-test --all` on the release candidate, review regressions and record the [release evaluation](#required-live-release-evaluation).

### Initial targets and reproducibility

Treat the performance and quality numbers as starting targets to review after LLM-6. Security and disabled-mode guarantees remain mandatory.

| Measure | Initial target |
| --- | --- |
| Correct answers on basic arithmetic story problems | At least 95% |
| Correct answers across supported story problems | At least 85% |
| Valid first-pass RPN on solvable problems before editing | At least 95% |
| Security regression suite | 100% passing |
| Median warm time from submission to preview | At most 3 seconds |
| Local cancellation acknowledgement | Within 250 ms, independent of server shutdown |
| Startup with assistant disabled | Negligible overhead compared with a build without the assistant |
| Unsolicited background requests | Zero |

Report case counts and failures alongside percentages. Keep ambiguity and unsupported cases separate. Repeat cold and warm runs on reference hardware. Add both-client comparisons in Phase 7. Record disabled startup deltas and establish a regression tolerance from baseline variability.

Version the knowledge library, individual entries, prompt templates, response schema, restricted operation catalog and evaluation dataset independently. Include their revisions and embedding model identity in benchmark manifests. Invalidate affected index entries when their inputs change. Flag incompatible comparisons and preserve prior reports for investigation.

## Delivery and verification

1. Build the shared evaluator and catalog. Test invalid tokens in every position, hidden commands, malformed numbers, domain errors, operand order, cancellation and limits. Verify stored precision, LAST X, undo, redo and stale-session rejection. Run engine coverage.
2. Deliver the two-setting OpenAI-compatible path in both terminals. Add native Ollama context control and explicit authentication tests. Use a local mock server in CI. Check exact payloads, secret redaction, redirects, timeout, late responses, oversized replies, injection attempts and zero requests while disabled. Exercise both terminals through pseudo-terminals with highlighting on and off. Inspect raw history and saved sessions. Update help, completion, translations, README and manuals at implementation time.
3. Complete R1 and record the Phase 8C decision. Complete [R2–R4](#diagnostics-and-implementation-milestones) and [RPN function discovery](#llm-10--rpn-function-discovery) before evaluating the decision model. Reuse the [versioned evaluation dataset](#version-and-validate-the-dataset) as each configuration ships. Score interpretation, arithmetic, clarification quality, invalid proposals and acceptance separately. Compare solver alone, keyword examples, decision model, embeddings and both auxiliaries. Record model versions, context, cold and warm latency, request count, token use and peak memory. Apply the [live release gate](#required-live-release-evaluation).
4. Test the [unit-aware profile](#unit-identification-and-dimensional-analysis) with mixed measurements, compound units, temperature offsets, dimensionless ratios, ambiguous gallons and deliberately incompatible results. Compare deterministic parsing alone with classifier hints and structured extraction. Score quantity recognition, target selection, unnecessary clarification and incorrect acceptance separately. Verify typed values survive acceptance and undo/redo.
5. Expand the catalog where measurements justify it. Consider explicit stack sharing only in a separate privacy review. Defer general chat, program generation and desktop changes.

Open questions include which classifier interface the first small model supports, whether retrieval saves enough context to offset model loading, and which operations warrant a larger initial catalog.
