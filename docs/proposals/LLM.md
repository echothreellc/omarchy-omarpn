# Story problems in the CLI and TUI

**Design proposal · Not implemented.** Follow the [roadmap](../../ROADMAP.md#optional-story-problem-assistant). Commands, defaults and limits below are candidates for testing.

A user asks a question in ordinary language. A model proposes a short calculation, OmaRPN evaluates it privately, and the user decides whether to push the result. The user can check the interpretation even when the arithmetic is correct. Both terminal clients share this behavior. The desktop, batch modes and calculator library need no model or network service.

## A first calculation

```text
> /ask A car covers 180 miles in 2 hours and 30 minutes. What is its average speed?

Model interpretation    Divide distance by total elapsed hours.
Model assumptions       The 30 minutes are part of the trip.
RPN                     180 2 30 60 / + /
OmaRPN result           72
Suggested unit          miles per hour

[a] Accept   [e] Edit RPN   [Esc] Discard
```

The first version calculates real scalars. The unit is a model suggestion. Accept pushes the number 72. A future unit-aware version should derive units from typed engine values. Test the arithmetic independently with `./build/omarpn-cli --no-config '180 2 30 60 / + /'`.

If the question says “I drove 180 miles. How fast was I going?”, ask for elapsed time. Show a clarification prompt with a cancel option. Send only the original question and the bounded clarification exchange on resubmission. After two rounds, invite the user to restate the problem. If a problem needs unsupported mathematics, explain the limitation and leave the stack alone.

## Setup

Use the [shared terminal preferences](../manual/sessions.md#configuration-commands). Only the base URL and installed model name are required for a local OpenAI-compatible server. For example, with Ollama serving that model locally:

```text
/config set llm-url http://localhost:11434/v1
/config set llm-model granite4.2:3b
```

For direct OpenAI access, supply an available Chat Completions model and set the secret in the environment before launching the terminal client. Replace the placeholder below.

```text
/config set llm-provider openai
/config set llm-url https://api.openai.com/v1
/config set llm-model MODEL_NAME
/config set llm-api-key-env OPENAI_API_KEY
```

The key is optional for unauthenticated servers and required for OpenAI. Read the named variable at request time and use [Bearer authentication](https://platform.openai.com/docs/api-reference/authentication). Never accept a literal key in a command. Reject invalid variable names, missing or empty configured secrets and header control characters before connecting. Show only the variable name and whether it is set. Never log headers, credentials, raw error bodies or request text.

For direct control over Ollama's context allocation, use the native adapter:

```text
/config set llm-provider ollama
/config set llm-url http://localhost:11434
/config set llm-model granite4.2:3b
/config set llm-context-size 16384
```

### Proposed preferences

| Key | Default | Meaning |
| --- | --- | --- |
| `llm-url` | unset | Base URL, including any provider prefix. Unset to disable. |
| `llm-model` | unset | Solver model name. Unset to disable. |
| `llm-provider` | `openai` | OpenAI-compatible Chat Completions or native `ollama`. |
| `llm-api-key-env` | unset | Environment variable holding the endpoint credential. |
| `llm-context-size` | `auto` | Total context budget in tokens. A positive integer sets an explicit budget. |
| `llm-max-tokens` | `4096` | Maximum generated tokens per solver response. |
| `llm-timeout` | `120` | Seconds for the entire submission, including optional calls and retry. |
| `llm-temperature` | `auto` | Provider default. Allow 0 for models supporting low-temperature sampling. |
| `llm-thinking` | `auto` | Later, allow on/off for adapters with explicit support. |
| `llm-retries` | `0` | Allow at most one repair request when explicitly set to 1. |
| `llm-decision-model` | unset | Optional classifier on the configured server. |
| `llm-embedding-model` | unset | Optional retrieval model on the configured server. |

Start with one endpoint. Auxiliary models inherit its provider and credentials. Clear credential and auxiliary bindings on endpoint or provider changes. Require explicit reconfiguration before reuse. Bind consent to the destination and model names, including changes from config reload. Never fall back to a cloud provider. A future multi-server design would need separate credentials and consent for each destination.

No network activity on startup, preference changes, completion or help. Respect `--no-config` and the existing `--fresh` preference behavior. Keep `/llm status` local. Show destination, models, budgets and credential status. Optional `/llm models` and `/llm test` would explicitly contact the server, with a fixed public arithmetic example for the test. Never pull models automatically.

### Providers and context

- Append `/chat/completions` to the OpenAI-compatible base. Send model, messages, a supported output limit and nonstreaming JSON. Prefer a strict response schema where supported. Validate the response locally even with schema enforcement. Use the [Chat Completions API](https://platform.openai.com/docs/api-reference/chat/create) with `max_completion_tokens` for OpenAI. Document compatibility differences for other servers.
- Append `/api/chat` to the native Ollama base. Use [format, stream and options](https://docs.ollama.com/api/chat) with streaming off, a response schema, `num_predict` and an explicit `num_ctx` when configured. Omit optional sampling and thinking controls in auto mode.
- [Ollama's OpenAI-compatible endpoint](https://docs.ollama.com/api/openai-compatibility#setting-the-local-context-size) leaves context allocation to the server. An explicit budget there only limits what OmaRPN sends. Check the actual allocation with [ollama ps](https://docs.ollama.com/context-length).
- In auto mode leave allocation to the server. Use known model limits when available and a compact prompt otherwise. Label estimates as estimates. Reserve output and message overhead before adding examples. For 8,192 tokens with 4,096 reserved for generation, fewer than 4,096 remain for instructions, question, examples and clarification. Drop optional examples first. Never silently truncate the question or rules. Reject impossible budgets and explain context overflow or truncated output. Keep independent byte limits even when token counts are unknown.

## Optional small models

For the native Ollama setup above, the following model names illustrate the optional roles. Verify the classifier interface before enabling it. Start with a single solver and a short curated reference. Compare each addition against that baseline. Each enabled model can see the question and may incur cost or displace another model from GPU memory.

```text
/config set llm-decision-model tev1:0.8b
/config set llm-embedding-model nomic-embed-text:latest
```

**Decision model.** If the small model supports classification through chat, ask for one of `calculate`, `clarify`, `unsupported` or `uncertain` and an optional topic from a fixed list. Cap its reply at 64 tokens. A missing trip duration might produce `clarify` and `rates`. Let the solver check that suggestion against the question. Initially use labels only to prioritize examples. Measure false refusals and unnecessary clarifications before allowing a shortcut. A dedicated classifier with a different input or label format needs an adapter and a documented label mapping. Never let a label authorize a command, select a URL or grant access to data.

**Embedding model.** Look up a few relevant worked examples from a bundled, reviewed catalog. For “How fast did I travel?”, retrieve distance divided by time even when the question never says “rate”. Use [OpenAI-compatible embeddings](https://docs.ollama.com/api/openai-compatibility) or [native Ollama embeddings](https://docs.ollama.com/capabilities/embeddings). Embed the catalog lazily, cache it in memory by endpoint, model and catalog version, and compare the question vector using cosine similarity. Check dimensions, finite components and nonzero norms. Include at most three matching examples within budget. Never index files, sessions, history or previous questions. Keep the allowed operation list independent of retrieval.

On an auxiliary error, unknown label or poor match, continue with the compact reference if time remains. Report the fallback. Compare keyword lookup before adding vector search. A small catalog may fit in the prompt without either model.

## Unit identification and dimensional analysis

After the scalar milestone, let the decision model help identify quantities, mixed units, the requested output and ambiguities. Reuse `llm-decision-model`. Unit checks run whenever the evaluator accepts typed quantities, even with both auxiliary models disabled.

Suppose the user asks “A car travels 180 miles in 2 hours and 30 minutes. What is its average speed in kilometers per hour?” A model capable of structured extraction could suggest the following interpretation.

```json
{
  "topic": "rates",
  "quantities": [
    {"source": "180 miles", "value": "180", "unit": "mi"},
    {"source": "2 hours", "value": "2", "unit": "hr"},
    {"source": "30 minutes", "value": "30", "unit": "min"}
  ],
  "output_unit": "km/hr",
  "ambiguities": []
}
```

### From words to quantities

1. Recognize explicit literals and unambiguous words with a reviewed mapping to [OmaRPN units](../manual/numbers.md#units). Preserve case and compound units. Keep “6 feet 3 inches” as two quantities belonging to one measurement.
2. Use the small model for contextual hints where supported. Verify each source phrase against the question, check its number and parse the proposed symbol with the engine. Derive dimensions and conversion needs from validated units. For a label-only classifier, keep the 64-token limit and let the solver handle extraction. Test a separate bounded response of up to 512 tokens and 16 quantities before enabling structured extraction for `tev1:0.8b`.
3. Ask for clarification when interpretations change the answer, such as US or Imperial gallons (`gal` or `galUK`), or whether “32 degrees” means an angle or a temperature. Never silently substitute a supported unit for an unsupported one.
4. Send the original wording and checked hints to the solver. Optional embeddings can retrieve reviewed examples of mixed durations and speed conversions. Show the interpreted quantities and target in the preview so the user can correct a mistaken reading.

### Engine verification

Extend the restricted profile to allow validated quantity literals and `convert`. Preserve typed operands through each step. Follow the engine's rules for offset temperatures, compatible addition and cancellation of like dimensions. For an explicit or user-confirmed target, keep it independent of the solver's answer and have the evaluator append the target and conversion. Show the complete calculation in the preview.

```text
180_mi 2_hr 30_min + / 1_km/hr convert
115.872768_km/hr
```

Replacing `/` with `*` yields length times time. Conversion to speed fails with `convert: Incompatible units`. Reject the preview and leave the live stack untouched. If repair is enabled, allow the same single retry with the expected and actual dimensions. Repeat validation after any edit. Never attach a unit label to a bare result to make it pass.

For typed results, replace the scalar response's suggested unit with the engine's stored unit. Accept the complete value. Where the question gives no definite target, show any inferred dimension as an assumption. Dimensional consistency alone cannot detect a wrong distance, a missing time interval or a mistaken interpretation.

## Response contract

The solver receives a fixed task description, a versioned list of permitted operations with operand order and examples, and the user's question as data. Request one JSON object. For the first example:

```json
{
  "status": "solved",
  "interpretation": "Divide distance by total elapsed hours.",
  "assumptions": ["The 30 minutes are part of the trip."],
  "tokens": ["180", "2", "30", "60", "/", "+", "/"],
  "unit": "miles per hour"
}
```

Alternatively return exactly `{"status":"clarification","question":"How long did the trip take?"}` or `{"status":"unsupported","reason":"This requires symbolic integration."}`. Require the fields for one variant only. Reject duplicate keys, unknown fields, mixed variants, tool calls, embedded scripts and incomplete responses. Never extract executable text from prose. A solved reply contains no authoritative numeric answer.

Limit the question to 8 KiB, the entire HTTP response to 128 KiB after decompression, each displayed field to 512 characters and assumptions to eight. Bound nesting and response buffering while reading. Sanitize control characters, terminal escapes and bidirectional overrides in all provider text. Render it as plain text with application-owned labels and controls.

## Shared restricted calculation API

Share a small in-memory evaluator with the [MCP calculate tool](MCP.md#shared-transactions-and-recovery). Either feature can ship independently. Keep networking, credentials, session access and user interaction outside `omarpn_core`.

1. Define a reviewed catalog with canonical token, operand and result types, stack effect, examples and allowed profiles. Derive the model reference and MCP calculation descriptions from it. New engine commands remain unavailable until explicitly reviewed.
2. Start the story profile with an empty backend, decimal input and real literals, `+`, `-`, `*`, `/` and `sqrt`. Accept only complete signed decimal strings with an optional fractional part. Limit literals to 64 digits. Use engine precision throughout. Add powers, trigonometry with explicit angle units, fractions, units and statistics after separate domain and cost tests.
3. Validate the complete array first. Require one token per string, at most 128 tokens, stack depth at most 32, no underflow and exactly one final scalar. Check operand order with subtraction and division. Dispatch directly to reviewed engine operations. Reject aliases, names, quotes, programs, loops, shifts, registers, mode changes and terminal commands.
4. Evaluate on private state with bounded intermediate magnitudes and a proposed 250 ms calculation deadline. Check cancellation between operations and bound individual operation costs before dispatch. A deadline alone cannot interrupt a running arithmetic call. Reject errors and nonfinite results. Return a typed `Backend::Value` and display information.
5. On explicit acceptance push the complete value once through a shared backend operation. Preserve prior stack values, modes, registers and LAST X. Record one undo step. Never parse the rounded preview. Discard stale results if the session, entry or revision changed.

MCP may separately permit shared stack reads, keypresses and transactions. The story profile never inherits those permissions. Never pass generated text to `Terminal::Workspace::submit()`, script loading, external editors, filename completion, the shell or an MCP client. A proposal such as `["42","2","*","/save","/tmp/example"]` fails before the first operation.

## Terminal and privacy boundaries

- Recognize `/ask` only at an interactive top-level prompt with idle entry. Treat the question as opaque text before history expansion, program collection, completion or highlighting. Exclude questions, clarification, generated text and edits from history, saved results metadata, transcripts and session files. Normal persistence applies to accepted values. Terminal scrollback and server logs are outside OmaRPN's control.
- Send only the question, explicit follow-ups and bundled instructions or examples. No automatic stack, clipboard, paths, environment contents or session context. Authentication uses a separate header. Show the destination and enabled models before first use and confirm remote transmission. Require HTTPS beyond loopback, validate certificates, reject URL credentials, query strings and fragments, and disable redirects. A local server can forward requests. Users must trust the endpoint.
- The evaluator has no file operations. The terminal still reads preferences and saves accepted results. This API boundary provides no OS sandbox for the terminal or the model server. A strict filesystem confinement requirement would need a separately sandboxed process.
- Share an asynchronous request controller across libedit and ncurses. Keep the UI responsive, allow Ctrl+C to cancel and ignore late replies. Use a request ID and session revision. Keep Qt Network in the terminal adapter. Reject requests from startup scripts, files, pipes, one-shot arguments, JSON and keypad modes. Preserve existing machine output.
- Require a deliberate accept action. Empty Enter never accepts a preview. Edit opens an in-memory token editor with the same restrictions and re-evaluates locally. Clear model commentary and unit suggestions after editing. Cancel, EOF, timeout and failure leave state and undo untouched.
- When repair is enabled, send only the original task, rejected tokens and a short application-defined arithmetic error to the same solver. Never retry permission violations, authentication errors, cancellations or malformed responses. Show the revised proposal for review.

## Delivery and verification

1. Build the shared evaluator and catalog. Test invalid tokens in every position, hidden commands, malformed numbers, domain errors, operand order, cancellation and limits. Verify stored precision, LAST X, undo, redo and stale-session rejection. Run engine coverage.
2. Deliver the two-setting OpenAI-compatible path in both terminals. Add native Ollama context control and explicit authentication tests. Use a local mock server in CI. Check exact payloads, secret redaction, redirects, timeout, late responses, oversized replies, injection attempts and zero requests while disabled. Exercise both terminals through pseudo-terminals with highlighting on and off. Inspect raw history and saved sessions. Update help, completion, translations, README and manuals at implementation time.
3. Evaluate roughly 50 fixed story problems with independently checked answers, expected units, ambiguous questions and unsupported tasks. Score interpretation, arithmetic, clarification quality, invalid proposals and acceptance separately. Compare solver alone, keyword examples, decision model, embeddings and both auxiliaries. Record model versions, context, cold and warm latency, request count, token use and peak memory. Keep live model tests opt-in.
4. Test the [unit-aware profile](#unit-identification-and-dimensional-analysis) with mixed measurements, compound units, temperature offsets, dimensionless ratios, ambiguous gallons and deliberately incompatible results. Compare deterministic parsing alone with classifier hints and structured extraction. Score quantity recognition, target selection, unnecessary clarification and incorrect acceptance separately. Verify typed values survive acceptance and undo/redo.
5. Expand the catalog where measurements justify it. Consider explicit stack sharing only in a separate privacy review. Defer general chat, program generation and desktop changes.

Open questions include which classifier interface the first small model supports, whether retrieval saves enough context to offset model loading, and which operations warrant a larger initial catalog.
