# Model settings in the CLI and TUI

The assistant is optional and disabled by default. Both terminal clients
share the same settings. Use `/llm status` to inspect them locally. Startup,
Tab completion, help and settings changes never contact a provider.
Try the solver in the [interactive CLI](cli.md#ask-a-question) or [TUI](tui.md#ask-a-question).
The TUI’s **LLM Status** header shows the configured connection in red for
HTTP and green for HTTPS. The label describes the URL without testing the
connection. On narrow screens it appears below the title.

## What to expect from local models

Start with a short question that gives the quantities, units and desired result.
For example, try `/ask I drove 180 miles in 2 hours and 30 minutes. What was my average speed in mph?`

**Check the proposed calculation and units before accepting.** A model can
misread a ratio, skip a step or make an assumption when information is missing.
For this trip, check that the calculation uses 2.5 hours for 2 hours and
30 minutes. Dividing 180 miles by 2.5 hours gives 72 mph.

Accuracy varies with the model, settings and complexity of the question.
In our [v0.9.0 tests](../development/llm-14.md#llm-14c-live-evaluation)
with a locally hosted Gemma 4 model, the solver got the right numerical
answer for 8–9 of 10 basic problems (80–90%) and 34–41 of 49 supported
problems overall (about 70–84%) across four modes. These scores exclude units.
See [live evaluation](../development/llm-evaluation.md) to benchmark your own setup.

## Solver prerequisites and installation

Run `/llm status` in the interactive CLI or TUI to see what’s missing.
This check stays local. Only the story problem solver needs this setup.

**On the computer running OmaRPN**, you need SQLite and the
[sqlite-vec extension](https://aur.archlinux.org/packages/sqlite-vec),
even if your models run elsewhere. On Omarchy, run this in a shell
for any missing packages.

```sh
yay -S --needed sqlite sqlite-vec
```

Restart the CLI or TUI and run `/llm status` again. Look for a ✓ beside
both local requirements. If either check fails, see
[retrieval diagnostics](#retrieval-diagnostics).

**On the model server**, you need a solver model, a decision model
to classify questions and an embedding model to find relevant examples.
If you already have an Ollama or OpenAI-compatible server with these
models, go straight to [configuration](#configure-ask).

To run Ollama locally, follow the [Linux installation guide](https://docs.ollama.com/linux).
If the server isn’t already running, start it with `ollama serve`.
In another shell, use [`ollama pull`](https://docs.ollama.com/cli) for
each model you choose. For example, download the embedding model and
list installed models with these commands.

```sh
ollama pull nomic-embed-text:v1.5
ollama list
```

Use the names from `ollama list` for all three roles in the settings below.
The example names are specific to one server. Choose models that run on
your hardware.

## Configure /ask

Run `/llm status` to check local readiness without contacting a provider.
Both terminals also check SQLite and sqlite-vec when you enter `/ask`,
before setup, consent or a request to any model.

The checklist uses a green ✓ for available requirements and configured
values, a yellow ○ for missing settings and a red ✗ for problems to fix.
The symbols still identify each state when color is disabled. Example
commands appear in bold in styled terminals. A check next to a model name
means it is configured. The provider connection remains untested.

| Local readiness | What to do |
| --- | --- |
| Blocked | Follow the [local recovery instructions](#retrieval-diagnostics). Your question was not sent. |
| Setup needed | Enter `/ask` to complete the model settings. |
| Ready | Local requirements and model settings are in place. Status does not test the server or credentials. |

On a fresh installation, **○ Provider** can appear above
`llm_provider = openai` in **Model settings and diagnostics**. The latter
is the default protocol. The checklist asks you to choose a provider because
you haven't saved one or set a server URL yet.

Interactive `/ask` requires a server URL, solver, decision model, embedding
model and either `semantic` (the default) or `hybrid` retrieval. Install
[sqlite-vec](#retrieval-diagnostics) for vector search. For a local Ollama
server with these three models installed, enter one command per line.

```text
/config set llm_provider ollama
/config set llm_url http://localhost:11434
/config set llm_model gemma4:26b
/config set llm_decision_model nimble:latest
/config set llm_embedding_model nomic-embed-text:v1.5
```

Each missing setting shows an example command in place of its value.
Enter the command with your own values in `/ask`, or use `/config reload`.
Saved rows show the current value and appear dimmed where supported.
If sqlite-vec is missing, run the command beside it in an Omarchy shell.
Enter only the settings you need. Set the provider and URL first because changing either clears
the auxiliary models and credential binding. Each successful command is
saved immediately. Esc returns to the calculator with those settings intact.
Completing setup also returns to the calculator. Run `/ask` again to submit
your question. Setup makes no requests and saves no question or command history.

For an OpenAI-compatible endpoint, enter `/config set llm_provider openai`.
Set `llm_url` to the base URL including any `/v1` prefix, then choose models
supported by that endpoint.
For hosted services use HTTPS.
For a server on your network, set `llm_url` to its full address, for
example `http://192.168.1.20:11434`. Use HTTPS for sensitive questions or
credentials. **Remote HTTP exposes requests and any API key in clear text.**
OmaRPN never follows redirects. Keep keys, queries and fragments out of the URL.

Set `llm_api_key_env` to the **name** of a dedicated environment variable,
such as `OPENAI_API_KEY`. Never paste a secret into the calculator. Changing
`llm_provider` or `llm_url` clears the saved credential variable name and
auxiliary models. Both clients report when they clear `llm_api_key_env`,
including when `/config reload` detects a changed destination. The variable
itself is unchanged. Check the new destination before setting the name again.

## Provider approvals

Before contacting a remote HTTP or HTTPS server, both terminals ask once
per configuration and session for each kind of access. Review the server,
models, credential variable and possible charges. At `[y/N/always]?`, press Enter
to decline, type `y` or `yes` for this session, or type `always` to save
that approval in the shared terminal configuration.

| Approval | What it covers | How to revoke a saved approval |
| --- | --- | --- |
| Questions | `/ask`, revisions and `/llm retrieval test TEXT`, including any indexing needed for the question | `/config unset llm_trust_questions` |
| Public diagnostics | `/llm models`, `/llm test`, `/llm capabilities test` and `/llm retrieval build`, `repair`, `rebuild` and `probe` | `/config unset llm_trust_diagnostics` |
| Untrusted certificate | The specific certificate for this provider configuration | `/config unset llm_trust_certificate` |

The approvals are independent. **Retrieval test sends your text** to the
embedding provider. Diagnostic approval alone cannot send your questions.
The first diagnostic prompt shows the planned request count. For index
maintenance it shows the cost in requests of a full build. Cached entries
can reduce that count. A healthy repair needs no network request or prompt.

Loopback addresses such as `127.0.0.1` and `[::1]` and the exact hostname
`localhost` skip question and diagnostic prompts. Both HTTP and HTTPS pin
`localhost` to `127.0.0.1`. HTTPS checks the name `localhost` on the
certificate. Other names still prompt even when they resolve to loopback.
A local server can log or forward requests.

**Certificate checks apply to every HTTPS server, including loopback.**
If the issuer is untrusted, compare the SHA-256 fingerprint with one
obtained independently from the server owner. Decline if you cannot verify
it. An impostor could receive your API key and questions. A different
untrusted certificate requires a fresh decision. Expired certificates and
hostname mismatches still fail. Approval leaves the system trust store unchanged.

`/llm status` shows `llm_consent` and `llm_diagnostic_consent` as `auto`
for loopback, `no` before approval or `yes` after approval. For certificates,
`llm_certificate_consent = saved` means a saved exception exists. OmaRPN
checks it against the actual certificate during the handshake.

Session approvals clear on configuration changes, reload, session switch or
exit. Saved approvals use configuration fingerprints. A change to the model
settings makes a previous fingerprint inapplicable. Use the commands above
to remove saved approvals and run `/config reload` in other open clients.

To disable provider requests, run `/config unset llm_url`. Check
`/llm status` in the same client. If the other client is already open,
use `/config reload` there to pick up the change. The next `/ask` opens
setup. Restoring the URL also requires setting the auxiliary models and
any credential binding again.

To keep embedding diagnostics available while disabling the solver, use
`/config unset llm_model` instead. For one session without saved settings
or startup scripts, launch with `--no-config`. The `--fresh` option still
loads settings.

## Check a first answer

Try the [average speed example](cli.md#review-and-edit) in the CLI or
[the TUI review panel](tui.md#ask-a-question). If the model gives a speed
without knowing the travel time, discard it with Esc. Supply the missing
time in a new question. For 180 miles in two and a half hours, check that
the answer is 72 mph. In session mode, Enter accepts the reviewed result
and `undo` restores the previous stack. The accepted RPN remains in history.

If a model is unavailable, check its exact name and tag with `/llm models`
(one provider request). Correct the matching setting and use
`/llm capabilities test` to [test the configured roles](#inspect-and-test-models).
For a missing vector extension, see [retrieval diagnostics](#retrieval-diagnostics).
For timeouts, authentication errors or a full context, see
[provider limits](#provider-limits).

## Country sharing and privacy

**`llm_share_country` defaults to `on` in the CLI and TUI.** When the system
locale supplies a country, `/ask` includes its name in the decision and solver
instructions. The solver also receives the two-letter country code when
available. For example, `en_AU` supplies `Australia, AU` to the solver. The provider can
see and log this information. The locale may differ from your physical location.
OmaRPN does no location lookup and omits the hint for the C locale.

To keep the country private, run this before submitting a question.

```text
/config set llm_share_country off
```

Use `/config set llm_share_country on` to restore sharing. Check the setting
with `/llm status`. Turning it off removes the automatic hint. Anything you
type in the question still goes to the configured models.

The solver uses the country’s conventions for regional units unless you specify otherwise.
The setting adds no units to the calculator and sends no country hint to
the embedding model, model discovery, or `/llm test`.

## Currency sharing and privacy

**`llm_share_currency` defaults to `on` in the CLI and TUI.** When System One
classifies a question as currency, the solver receives the system locale’s
three-letter currency code if available. For example, with `en_CA` the
instruction reads “Use CAD unless another currency is specified.”
Explicit currencies take precedence. The calculator uses scalar amounts and
does no exchange-rate lookup. Decision and embedding requests omit this hint.

Both hints default to on because they can help distinguish local dollars
from other currencies that use `$`. In our [locale trials](../proposals/LLM.md#locale-hint-evaluation),
the two hints together gave the most consistent results for Canadian dollar
questions. They did not reliably improve tip calculations.

Country and currency sharing are independent. **A currency code can suggest
your country even when country sharing is off.** To withhold both automatic
hints, run both commands before asking a question.

```text
/config set llm_share_currency off
/config set llm_share_country off
```

Use `/config set llm_share_currency on` to restore the currency hint.
Check both settings with `/llm status`.

## Unit classification with System One

With native Ollama, use `/config set llm_decision_model nimble:latest`.
Tev1, Nimble, Clef and Clef Flash use [System One](https://docs.ollama.com/capabilities/decision).
Leave decision thinking at auto or off. Classification runs before retrieval
and solving, with the original question as the input.

1. One request asks a yes/no question (`plain_arithmetic`, type `noul`)
   and scores 19 options. These include the 13 physical
   [unit categories](numbers.md#units), **currency**, **percentages and ratios**,
   **no units used**, **temperature interval**, **unspecified gallon** and **ambiguous**. Each score is independent.
   The instructions classify plain arithmetic such as `5 * 20` as **no units used**.
   Physical categories require measurement context, as in `5 m * 20 m`.
2. If the probability of plain arithmetic is at least 0.90, choose **no units used**
   immediately. Otherwise, an **unspecified gallon** score above 0.75
   prompts you to specify US or imperial gallons before retrieval. This
   takes priority over a volume match. Edit the question to specify the
   standard and classification runs again. The country setting cannot
   resolve this choice. For other questions, keep category scores strictly above 0.75. The
   yes/no probability never competes as a category. If one category qualifies, use it directly.
   If several qualify, send one `choice` question with just those options.
   The final probability must be at least 0.70 and lead the runner-up by at least 0.15.
3. **Currency**, **percentages and ratios** and **no units used** all use
   scalar RPN. The requested result matters. A price after a discount is
   monetary, while the discount rate is a percentage. Currency amounts are
   plain numbers. OmaRPN does not look up exchange rates.
   A **temperature interval** decision stops the request before retrieval
   or solving. OmaRPN reports that temperature differences are unsupported.
   For a physical category, the solver gets unit names
   paired with exact symbols for that category and common inputs. For example,
   speed includes distance and time. A separate list of target symbols
   contains only units from the result category. The prompt directs the solver to use the
   exact symbols in that list for measurements and targets, preserving case
   and punctuation. For example, a question using `km/h` should produce
   `km/hr` in RPN. Each measurement is one token, such as `50_km/hr`.
   For average speed, add the parts of the duration before dividing distance
   by time, as in `120_mi 1_hr 30_min + /`. Missing or unclear units call for clarification.
   The prompt asks it to identify the unit
   or unitless role of each number and preserve original measurements in RPN.
   For a direct conversion, the solver should return the original measurement
   in RPN and specify the target separately. For example, converting five US
   tablespoons to teaspoons uses `5_tbsp 1_tsp convert` and returns `15_tsp`.
   Dividing by `1_tsp` first would cancel the units.
   OmaRPN computes conversions. For example, `1_hr 45_min + 1_s convert`
   produces `6300_s`. A physical category requires at least one measured input.
   A scalar answer with a unit label is rejected.
4. No qualifying option, an ambiguous winner or an unclear final choice stops
   that attempt before retrieval. Edit the question to make the units clear. A failed or malformed System One
   response also stops the request before retrieval or solving.

Use `/llm inspect on` before asking and `/llm inspect` afterward to see the plain arithmetic probability, category scores,
any final probabilities and the solver prompt. Both classification calls share
one deadline. Classification adds one or two requests and the provider can bill
for each question in the batch. Each submitted revision starts classification again.

Unsetting `llm_decision_model` disables `/ask`. Other model names retain
the advisory JSON chat classifier with a 64-token output limit.

## Retrieval diagnostics

Semantic and hybrid retrieval require SQLite and the Arch
[`sqlite-vec` package](https://aur.archlinux.org/packages/sqlite-vec)
providing `/usr/lib/vec0.so`. On Omarchy, run `yay -S --needed sqlite-vec`
in a shell if the library is missing. Restart the CLI or TUI, check
`/llm status` and enter `/ask` again. A blocked question is never retried
automatically. Keyword fallback handles embedding failures only. It cannot
replace sqlite-vec.

If the library is present, follow the reported cause. Use a build with
SQLite enabled if support is missing. For ownership or permission errors,
verify the package files and the permissions on `/usr/lib` and `vec0.so`.
For load or vector test failures, check the installed versions of SQLite
and sqlite-vec and repair the affected package. The check runs in memory
and does not require rebuilding the index.

Offline help and the local MCP calculator work without `sqlite-vec`.
The retired `llm_retrieval_backend` setting is ignored. Existing caches still work.

Set `llm_url`, `llm_provider` and `llm_embedding_model` in either terminal.
Setting the model makes no requests. When you use vector retrieval, your
provider may charge for indexing bundled references and embedding queries.
Builds and repairs run automatically with batch progress. Press Ctrl+C or Esc
to cancel. Requests already sent may still incur charges.

No solver model is required for diagnostics. With native Ollama and an installed
Nomic model, try these commands.

```text
/config set llm_embedding_model nomic-embed-text:v1.5
/llm retrieval status
/llm retrieval build
/llm retrieval test What is the sale price after a discount?
/llm retrieval verify
/llm retrieval repair
/llm retrieval rebuild
/llm retrieval clear
```

Status is local. Verify opens the file read-only and checks SQLite integrity,
document identities, hashes, dimensions and normalized finite values.
Repair uses the incremental build path. It embeds missing or damaged
documents and drops obsolete rows. A healthy cache needs no provider
calls. If dimensions disagree without a majority, the affected catalog
needs a full build. Structural corruption may require rebuilding all
namespaces. Build sends missing bundled documents in batches
of up to eight. Build, repair and rebuild can send bundled references
under [diagnostic approval](#provider-approvals) and may incur charges. Rebuild replaces the entire index after validation. Test builds
on demand and sends the inline query to the embedding provider. The query
stays out of calculator history. Esc cancels. Inspect the ranked IDs, scores
and example before trying the solver separately. No diagnostic invokes the solver.

### RPN function discovery

By default, `/ask` sends all 26 reviewed operations to the solver.
Retrieval selects worked examples separately and can skip a weak match.

The five basic operations are `+`, `-`, `*`, `/` and `sqrt`. The other 21 are `^`, `square`, `root`, `ln`, `log`, `logx`, `exp`,
`ten`, `abs`, `neg`, `inv`, `%`, `fact`, `pi`, `euler`, `sin`, `cos`, `tan`,
`asin`, `acos` and `atan`. Local RPN edits may use all of them. For example,
`8 2 logx` returns 3. The percent operator keeps the original amount, so
`200 15 % -` returns 170. The final stack must contain one real value.

When the classifier selects money or percentages and ratios, or retrieval
finds a percentage example, `/ask` includes a formula guide if the prompt
budget and available operations allow it. Check which amount the question
asks for. For example, after a 15% discount on 80, you pay 68. To recover
the original price from 68, use `68 1 15 100 / - /`. To find a discount
rate, divide the amount saved by the original price. A drop from 75 to
63 gives a 16% discount with `75 63 - 75 / 100 *`.

An explicit angle overrides the active DEG, RAD or GRAD mode for that operation.
The solver receives the original question. With a physical System One category,
the solver supplies native quantities and a separate optional output symbol.
For example, `{"rpn":"77_degF","target":"degC"}` becomes
`77_degF 1_degC convert` in review and, on acceptance in session mode, history.
OmaRPN appends the conversion after the arithmetic. An omitted or empty
target keeps the calculated unit. Absolute temperatures support conversion only.
A rise **to** 77 °F gives a reading of 25 °C. A rise **by** 9 °F is a
difference. Applying the offset for a reading would give a wrong result.
The solver is also instructed to decline temperature differences. Check
the interpretation in review because models can misclassify a question.
OmaRPN checks unit compatibility and stores the calculated unit on acceptance.
Check the original quantities, formula and target during review. The engine
cannot tell whether the model interpreted the question correctly.

Without a physical classification, solver replies use scalar RPN. Descriptive
labels are unverified and omitted from the stored value. Local edits always
allow explicit quantities and a final conversion.

Factorial accepts integers from 0 through 150. Power and
exponential arguments and root degrees have an absolute limit of 4096.
Root degrees must have magnitude at least 0.0001. Intermediate magnitudes
are also bounded.

### Examples sent to the solver

Keyword, semantic and hybrid searches use the same worked examples. For a
physical classification, OmaRPN sends a matching example with native units
and a separate target when available. For example, an average speed question
could receive `{"rpn":"165_km 2_hr 30_min + /","target":"km/hr"}`.
For semantic and hybrid retrieval, only examples in the selected physical
category compete for the best match. A weak match, close tie or missing
category leaves the solver with the unit glossary and syntax rules alone.
There are no fixed conversion examples. Use `/llm inspect` to see
the category and eligible count for a vector search during `/ask`.
The separate `/llm retrieval test` command searches without classification.

For `nomic-embed-text` in semantic mode, a physical category requires a
similarity of at least 0.620 and a lead of at least 0.015 over the next
eligible example. Scalar and unclassified searches retain 0.650 and 0.025.
Hybrid search and the System One decision thresholds are unchanged.

When `%` is available, the solver gets a short guide for currency and
percentage/ratio classifications, even when no example matches. A retrieved
percentage example also triggers the guide. The guide distinguishes three
requests using the same starting amount and rate.

| Requested result | RPN | Result |
| --- | --- | --- |
| Tax, tip or savings alone | `320 15 * 100 /` | 48 |
| Total including tax or tip | `320 15 % +` | 368 |
| Price after a discount | `320 15 % -` | 272 |

A retrieved discount example may also show `120 25 % -`. The
operator leaves the original price below the discount amount, so subtraction
returns the sale price. A discount followed by tax uses `200 10 % - 5 % +`.
Offline help and requests with a reduced catalog that omits `%` retain the
basic arithmetic examples. Use `/llm inspect` after enabling inspection to
check which version the solver received.

### Shared index cache

The CLI and TUI share a disk cache with separate entries for functions and worked examples.
The diagnostic `/llm retrieval test TEXT` searches both catalogs with one
query embedding. Interactive vector retrieval only needs example embeddings.
Missing entries are indexed automatically. Each clarification triggers
another query embedding in vector modes.

If the prompt exceeds the context budget, OmaRPN drops worked examples
first, then keeps the five basic operations and up to six functions matched
locally by name or phrase, trimming further as needed. Only operations
actually sent to the model are accepted. Use `/llm inspect` to see the list.
The disk cache lives under
`$XDG_CACHE_HOME/omarpn/catalog.sqlite` or `~/.cache/omarpn/catalog.sqlite`.
Queries, matches, credentials and calculator state stay out of this file.
Changed documents are embedded again. After `/llm models`, the cache key
includes the reported digest, revision or compatible creation timestamp.
Without discovery it uses the configured endpoint and model identity.
When no revision is known, `/llm retrieval probe` uses diagnostic approval
to send one embedding request for “OmaRPN. A square has four equal sides.”
with the model's document prefix. If the probe triggers the approval prompt,
it shows the exact sample. The first call saves a reference. A later
dimension change or Euclidean distance above 0.01 between normalized
vectors suggests a model change. The probe never discards catalog rows.
Clear the namespace to reset the sample. Use `/llm retrieval rebuild` when a
server changes a model behind the same tag without reporting a revision.

OmaRPN replaces invalid vectors and resets a corrupt database on the next
use. SQLite waits
briefly for locks. If the file remains busy or inaccessible, check permissions
and free space, then retry. Diagnostics report the error and `/ask` follows
`llm_retrieval_fallback`.

Concurrent CLI and TUI builds coordinate through private per-catalog
lock files. A waiting client rechecks the cache after the builder finishes.
The operating system releases the lock if a builder exits. Clearing the
cache invalidates pending writes. Provider calls hold no SQLite transaction.

Both clients record last use separately from build time. Cache use
expires inactive model indexes after 90 days by default. Set
`llm_cache_days` to 1–3650 days or 0 to disable age-based expiry.
The database budget `llm_cache_mib` defaults to 32 MiB (1–64 MiB).
Cleanup evicts the least recently used inactive catalogs first and
reclaims free pages when possible. Active indexes take priority over
the budget. A busy database can defer cleanup until a later use.
Run `/llm retrieval prune` to apply both limits locally and see how many
namespaces were removed and how many database bytes were reclaimed.
No background process runs.

Use `/llm retrieval clear` for the configured namespace. With the embedding
model unset, confirm to clear all catalog vectors. Status reports the last
active snapshot without opening the database. Each catalog shows the last
lookup's hits, misses, stale rows and reason, plus build time when known.
`database_bytes` covers the shared file. `fingerprint` hashes the example
namespace, including provider, endpoint, model, revision and format.
`rebuild_requests` estimates full batches for both catalogs, excluding queries.
Unknown fields have no observation in this session.

## Keyword examples

Both clients search 81 bundled English examples locally. Try `/help percent.discount`
or `/help sale price` offline. Tab completes reference IDs. Help queries
follow normal command history rules. Keep private questions in `/ask`.

Use `/help percent.tipamount` for the tip alone (`48 15 * 100 /` gives 7.2).
Use `/help percent.tip` for the total bill (`56 15 % +` gives 64.4). The
`%` operator keeps the base on the stack so `+` can add the tip to it.

To try keyword evidence alongside semantic search, set
`/config set llm_retrieval_mode hybrid`. Then ask
`/ask What is 20% off $450?`. The solver can see an example using
different values. Check that the proposed RPN uses your numbers. You should
get 360. Only whole examples that
fit the budget and use supported operations are eligible. Weak matches
and tied best matches are skipped.

| Setting | Default | Effect |
| --- | --- | --- |
| `llm_retrieval_mode` | `semantic` | Use `semantic` or `hybrid` for /ask. Use `keywords` only for diagnostics. It leaves /ask inactive. Offline help works in all modes. |
| `llm_retrieval_fallback` | `off` | If embedding fails, continue without hints (`off`), try `keywords`, or stop (`error`). |
| `llm_retrieval_count` | `2` | Maximum references per request. Most matches use one. |
| `llm_retrieval_budget` | `512` | Total estimated tokens for examples, conservatively counted as UTF-8 bytes. |

To try semantic search with keyword rules, first configure the embedding
model and build its index as above. Then enter the following in either client.

```text
/config set llm_retrieval_mode hybrid
/config set llm_retrieval_fallback keywords
/llm inspect on
/ask A desk is marked down by a fifth from $670. What will I pay?
/llm inspect
```

Check for $536 before accepting. Both vector modes send the question to
the embedding model before solving. On a cold start they also
index missing documents automatically. HTTP sends text unencrypted. Semantic search uses
similarity alone. Hybrid adds phrase evidence and excludes conflicting
matches. Both can skip a weak or ambiguous result. A declined request,
cancellation, credential failure or explicit backend error stops the operation.
Use `/config unset llm_retrieval_mode` to restore the semantic default.
Setup shows this command if you previously selected `keywords`.
An old `llm_retrieval_mode = off` entry is reported as invalid and ignored.

Old `llm_retrieval_keywords` values migrate to `keywords` or `semantic` at
the next save. An explicit mode takes priority. The solver drops examples first when
the configured context is tight. The approval and validation rules are unchanged.

## Session or preview

Both clients share `llm_execution`. It controls [CLI review](cli.md#review-and-edit).
The [TUI review](tui.md#ask-a-question) uses the same settings. Both clients use Enter to accept, E or e to edit and Esc or Ctrl+G to discard. Either cancellation key also works in setup, question editors and pending model requests.
This setting does not change diagnostic commands.

- **Session** is the default. After you explicitly accept a calculation,
  OmaRPN pushes the full-precision value as one undo step. It records the
  final reviewed RPN and value in `/results` and puts the RPN in command
  history for local replay. For example, accepting `180 2 30 60 / + /`
  adds 72 to the stack. Replaying the expression makes no model request.
- **Preview** evaluates privately and leaves the stack, undo, results,
  history and saved session unchanged.

```text
/config set llm_execution preview
/config set llm_execution session
```

The numbers in accepted RPN can reveal information about the question.
Undo restores the stack but does not erase history or results. The usual
history limits and duplicate suppression apply. `--fresh` keeps accepted
calculations in memory only. Questions, model explanations, rejected
proposals and earlier edits stay out of both records.

## Provider limits

Both adapters use nonstreaming requests. The default timeout is 120 seconds
across the entire conversation, excluding time spent waiting for user input.
Set `llm_timeout` in seconds and `llm_max_tokens` for the output reserve
(default 4096). With `llm_context_size = auto` the server sets the context.
An explicit size enables a conservative local estimate using UTF-8 bytes
plus message overhead and reserved output. Native Ollama also receives
the requested context size. If the estimate exceeds the budget, increase
the context or reduce the output reserve. No input is silently shortened.

Responses are limited to 128 KiB. The client requests uncompressed replies
and rejects other encodings. Requests never follow redirects. For a
connection error, check the provider, base path and certificate. For an
authentication error, verify the environment variable in the launching
shell. The calculator never prints the header or server error body.

## Inspect and test models

| Command | What happens |
| --- | --- |
| `/llm status` | Show local settings, consent, last sent reasoning controls and available token counts. |
| `/llm usage` | Show [current session usage](#session-usage) by model. This command makes no requests. |
| `/llm capabilities` | Show local evidence for each configured model and role. |
| `/llm models` | Show the provider, API endpoint and configured models above the available models. One request, no downloads. Works without a solver. |
| `/llm test` | Ask the solver for a JSON answer to `2 + 2` and check it locally. |
| `/llm capabilities test` | List models, read native Ollama metadata and probe each configured role with the public arithmetic fixture. |

You can run `/llm models` before choosing a solver. Without a server URL,
the command shows setup instructions locally. With a URL, it uses the
configured credential, if present, to fetch the model list.

Check the destination with `/llm status` before pressing Enter. Both tests
use [diagnostic approval](#provider-approvals) and may incur charges. `/llm test`
makes one solver request and labels the response **Test Result:**.
With all three roles configured, `/llm capabilities test` makes up to seven
requests for Ollama or four for an OpenAI-compatible provider. Each step
shows its position in the batch. The TUI also shows a spinner and elapsed
time for the current request. Esc or Ctrl+C cancels pending work.
After a timeout, cancellation or server failure, you can continue calculating
or repeat the diagnostic. OmaRPN discards late replies. No diagnostic
executes generated text or changes your stack, undo history, results or
command history in either execution mode.

Read `/llm capabilities` by role. The solver and decision sections show
JSON checks. The embedding section shows whether the model returned a vector.

| Report entry | What it tells you |
| --- | --- |
| ✓ Verified | The model passed the check for this role. |
| ✓ Example passed, enforcement unknown | The response matched the example schema. The server may still accept responses that violate it. |
| Advertised | The provider listed the feature or limit in its metadata. |
| ○ Unknown | OmaRPN has no evidence yet. |
| ✗ Unsupported | The provider reports that the feature is unavailable. |

Changing settings or reloading clears the evidence. A refreshed model list
invalidates evidence when the revision changes or cannot be identified.

Set `llm_thinking` and `llm_decision_thinking` independently. The default
`auto` omits the parameter. Native Ollama receives a boolean or a supported
effort level. OpenAI-compatible requests use `medium` for `on` and `none`
for `off`. Servers differ in support. If rejected, try `auto`. The effective
mode stays unknown unless confirmed. Reasoning traces are discarded.

Native Ollama accepts `llm_keep_alive`, `llm_decision_keep_alive` and
`llm_embedding_keep_alive`. Use `auto` for the server default, a duration
such as `30s` or `5m`, or `0` to request unloading after use. This affects
a shared server. OmaRPN sends no unload request on exit. These controls
are inactive on OpenAI-compatible endpoints.

## Session usage

Run `/llm usage` in the CLI or TUI to see requests and reported input and
output tokens by model name, followed by a total. No setup or inspection
is needed. For example, a session might show

```text
LLM Usage — Current Session

Model                  Requests  Input tokens  Output tokens
Model listing                 1             —              —
gemma4:26b                    2          1480             75
nimble:latest                 2           640              0
nomic-embed-text:v1.5         3           812              ?

Total                         8          2932            75+

? unavailable   + partial count
```

A zero is a reported value. A question mark means no count was reported.
A trailing `+` marks a subtotal from the responses that supplied counts.
A dash means no token counts apply. The provider may bill for work missing
from this report.

Each dispatched HTTP request counts once, including failed and cancelled
calls, diagnostics, clarifications and embedding batches for indexing.
Model discovery has a separate row. Metadata requests count against the
named model. Local validation failures and declined prompts add no requests.
Calls with the same model name are combined across roles and setting changes.

Counters stay in memory for this client process. Switching sessions changes
the report. Returning to a session restores its counts, and renaming keeps
them. A new or copied session starts empty. No counters, questions or
responses are saved by this command. Exiting clears the counts.
Use `/llm inspect` for details of an individual interaction.

## Inspect one request

Run these commands in order. The test uses diagnostic approval to send the fixed example.

```text
/llm inspect on
/llm test
/llm inspect
/llm inspect off
```

Inspection is off by default. Arming it covers one question and its follow-ups
or one network diagnostic,
including all calls in a capabilities test. Local status and capabilities
reports leave it armed. The view shows the prompt, model settings, validation
outcome, token counts and timings. A question mark means the measurement
is unavailable. Round-trip time includes network delay. Generation and load
times come from the provider when reported. Each solver attempt shows requested and effective retrieval modes, reference count,
IDs, estimated reference tokens and any reason for skipping examples.

Inspection can expose question text on screen and in terminal scrollback.
It excludes authorization headers, private reasoning, raw server errors and
calculator state. OmaRPN keeps the report in memory only. Turning inspection
off, starting another request, cancelling, issuing a session command,
changing settings or exiting clears it. Clearing the report cannot remove
text already printed by your terminal.

## How the shared solver checks a proposal

Both clients send the question separately from the instructions. Both native
Ollama and OpenAI-compatible endpoints receive a JSON object request.
OmaRPN checks the same three shapes locally for both providers. A reply can
propose RPN, ask a clarifying question or explain why the problem is unsupported.
Conversion questions use the same provider path as other questions.
To convert locally, enter a calculator expression without `/ask`.

Only the restricted calculator evaluates the tokens. Check the formula and units
against your question. A valid calculation can still answer
the wrong question.

## Clarifying a question or correcting RPN

When units are unclear, the solver needs more information or the question is
unsupported, the private editor opens with your latest question. For example,
the screen might show

```text
Question: I drove 180 miles. How fast was I going?

LLM: How long did the trip take?

Unit classification: speed

Round 1 of 4, edit your question to clarify it.

? I drove 180 miles. How fast was I going?
```

Add “The trip took 2 hours and 30 minutes.” to the draft. Enter submits the
whole revised question. Esc cancels. The editor shows only the information
available, including related example titles when present. An unclear unit
classification can stop the attempt before the solver receives anything.

The editor counts only revisions, from `Round 1 of 4` through `Round 4 of 4`.
If the last revision still needs clarification, the calculator displays
“Revision limit reached. Please restate the problem.”
Each revision replaces the previous question and restarts classification,
retrieval and solving. The shared timeout pauses
while you edit. Each provider request may incur charges.

If the solver supplies an invalid expression, a separate editor shows the
question, proposed RPN, available context and the reason it failed. Correct
the prefilled RPN and press Enter to review it, or press Esc to discard it.
RPN corrections stay local. Only explicit acceptance in session mode adds a
result. OmaRPN never asks the model to repair an expression automatically.
