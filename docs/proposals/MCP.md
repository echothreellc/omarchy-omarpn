# OmaRPN for agents

**Proposal.** `omarpn-mcp` is a standalone calculator frontend for agents, alongside
`omarpn-cli` and `omarpn-tui`. The [restricted evaluator](../../src/restricted.cpp)
exists today. The executable, tools, harness and commands below are proposed.
See the [roadmap](../../ROADMAP.md#optional-mcp-server).

Start it in a terminal, watch a client connect, and see which tools the agent
uses, how long they take and whether they succeed. The agent gets its own
calculator. **No desktop integration is planned.** The server never starts,
attaches to, reads or controls another calculator. It needs no graphical
session, model provider, credentials for a model or internet connection.

## First run

The first release uses **MCP Streamable HTTP over TCP**. Localhost uses HTTP
with a required token. For HTTPS on loopback, use a gateway. Clients on another
machine must connect through an HTTPS gateway. No Unix socket, separate bridge or desktop app is needed.

From the repository root, start the foreground server in terminal one.
These two invocations are equivalent. Run just one.

```sh
./build/omarpn-mcp
./build/omarpn-mcp --bind 127.0.0.1 --port 4848
```

In terminal two, connect the independent harness. For the default loopback
endpoint it reads the [local token](#authentication-and-deployment) automatically.
Listing test cases stays offline. The other commands exercise a running instance.

```sh
bin/mcp-test --list
bin/mcp-test --url http://127.0.0.1:4848/mcp --case triangle
bin/mcp-test --url http://127.0.0.1:4848/mcp --group arithmetic
bin/mcp-test --url http://127.0.0.1:4848/mcp --group all
```

The harness prints `PASS triangle  expected=5  actual=5`. Configure a compatible
agent host with the same URL and a bearer credential from its secret store.
Ask “Find the hypotenuse of a right triangle with sides 3 and 4.” The console
might show the following events across both runs.

```text
OmaRPN MCP   http://127.0.0.1:4848/mcp   auth=local   profile=MCP
18:42:03 discovery  call=1 label=harness    method=tools/list tools=1
18:42:03 started    call=2 label=harness    tool=calculate tokens=8
18:42:03 finished   call=2 status=ok elapsed_ms=2
18:43:11 rejected   call=3 label=agent-host tool=calculate status=invalid_token
18:43:12 started    call=4 label=agent-host tool=calculate tokens=8
18:43:12 finished   call=4 status=ok elapsed_ms=1
18:43:13 summary    calls=3 ok=2 rejected=1 cancelled=0
```

Call numbers come from the server. Labels are sanitized self-reports. Hosts
may cache discovery or answer without calling a tool. Show only observed
activity. Ctrl+C stops accepting requests, cancels outstanding work and
cleans up the local credential.

## Requests worth testing

Keep the natural-language prompts as agent evaluation cases. Pair each with
a deterministic tool fixture and an independent expected answer or refusal.
The agent chooses the operations and explains the answer. The server receives
structured arguments. The user need not mention RPN.

| Request | What to check | Earliest proposed support |
| --- | --- | --- |
| “Find the hypotenuse of a right triangle with sides 3 and 4.” | `3 3 * 4 4 * + sqrt` gives 5. | Phase 2 |
| “Check whether these two mathematical expressions produce equivalent results.” | Compare `(x+1)²` and `x²+2x+1` at supplied values using multiplication. A counterexample disproves equivalence. Matching samples do not prove it. | Phase 2 for numerical checks |
| “What is the square root of 2 to 100 decimal places?” | Report the stored precision limit. Never pad a 64-digit answer or promise a correctly rounded 100-place result. Offer a shorter answer. | Phase 2 refusal, higher precision requires separate work |
| “Calculate (1 + 10⁻³⁰) raised to 10³⁰ to 50 significant digits. Show the RPN and explain why my calculator returns 1.” | Rounding the base to 1 loses the increment. Reject the unsupported power and huge exponent. A future stable implementation must independently match `2.7182818284590452353602874713513033568430175710823` at 50 significant digits. | Phase 2 refusal, numerical research case |
| “Run `3 4 5 3 PICK -` and show every stack level after each operation.” | Consume depth 3 before copying. The last two stacks are `[3,4,5,3]` and `[3,4,2]`, X last. | Phase 7 |
| “Calculate the monthly payment on a $350,000 mortgage at 6.25% over 30 years.” | State the assumptions of a fixed nominal annual rate divided by 12, 360 end-of-month payments, principal and interest only. Round once to $2,155.01. Ask for missing terms. | Phase 4, bounded powers |
| “Convert 65 mph to meters per second, then use the unrounded result to find the distance traveled in 12 seconds.” | Carry `29.0576_m/s` through multiplication to `348.6912_m`. Check dimensions as well as digits. | Phase 4, quantities |
| “Convert 32 psi to kilopascals.” | Approximately `220.6322333814_kPa`. Check the target unit and declared rounding. | Phase 4, quantities |
| “Calculate the exact sum of 1/7, 2/13 and 5/17.” | Return the reduced fraction `914/1547`. A decimal approximation fails the case. | Phase 4, fractions |
| “Find the eigenvalues of this matrix.” | Ask for the matrix if absent. For `[[2 1][1 2]]`, compare the unordered pair 1 and 3. | Phase 4, matrices |
| “Write and verify an HP 48 program that calculates compound interest.” | State the input order and rate convention. For principal, periods and rate per period, `<< 1 + SWAP ^ * >>` computes the final balance. Check `1000 2 0.05` gives 1102.5, interest 102.5. Zero periods or zero rate leaves 1000. | Phase 8, reviewed subset |
| “Here’s my HP 48 program. Find the first instruction where the stack differs from what I expected.” | Request the source, inputs and expected trace. With `8 2` and `<< SWAP / >>`, an expected first step of division diverges at `SWAP`. Identify the location and before/after values. | Phase 8, reviewed subset |

The phase column describes server capabilities. An agent may derive a formula
using simpler operations, but must disclose approximations and cannot claim a
program ran when it only inspected the source. Distinguish OmaRPN behavior
from verified HP 48G/GX behavior using the [command verification guide](../development/DEVELOPMENT.md#command-verification).

## Process and connection model

```mermaid
flowchart LR
    Host["Local agent host"] <-->|HTTP loopback| Server["omarpn-mcp /mcp"]
    Harness["Test harness"] <-->|HTTP loopback| Server
    Remote["LAN or remote agent"] <-->|HTTPS| Gateway["Authorization gateway"]
    Gateway <-->|Protected loopback| Server
    Server --> Console["Operator console on stderr"]
    Server --> Dispatch["Tool validation and dispatch"]
    Stdio["Optional stdio mode"] --> Dispatch
    Dispatch --> Core["omarpn_core"]
```

- **Headless executable.** Use C++ and Qt Network. Evaluate
  [Qt HTTP Server](https://doc.qt.io/qt-6/qthttpserver-index.html) as a
  dependency only for the MCP build. Qt limits its intended use to trusted
  environments. Keep it behind a gateway for network deployments. Check body
  limits, timeouts and cancellation before committing to the library.
- **Transport.** Implement the [Streamable HTTP binding](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http)
  at `/mcp`. Each JSON-RPC message arrives by POST. Start with a single JSON
  response per calculation. Document supported methods, media types and
  errors. Validate Host against the configured authority and reject invalid
  Origin headers with 403. A non-browser client may omit Origin but must still
  authenticate. Do not enable wildcard cross-origin access.
- **Compatibility.** Pin [2026-07-28 discovery and versioning](https://modelcontextprotocol.io/specification/2026-07-28/basic/versioning).
  Validate required request headers against body metadata, including protocol
  version, method and applicable name. Exercise `server/discover`, `tools/list`
  and `tools/call` separately. Test initialization-based clients in a separate
  compatibility suite before advertising older revisions.
- **Execution.** Enforce finite header, body, queue, concurrency, idle and
  response limits. Bound work per caller and globally. Keep the event loop
  responsive. Cancel abandoned work when detectable and enforce deadlines
  even if a proxy hides disconnects. If adding SSE, closing its response
  stream cancels that request. Never cancel unrelated calls on the same host.
- **Optional stdio.** A host can launch `omarpn-mcp --stdio` as a private
  child with no listener. Share the dispatcher, schemas and limits. Follow
  [stdio framing and cancellation](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/stdio).
  Reserve stdout for MCP messages. The launching process controls access.
- **Engine boundary.** Keep transport, credentials and logging outside
  `omarpn_core`. Never start a shell, spawn the CLI, drive a GUI or call
  `Terminal::Workspace::submit()`. Do not load terminal profiles, startup
  files, history, sessions or provider settings. Exclude clipboard access,
  filename completion, imports and exports.

## Authentication and deployment

| Client | Endpoint | How access is granted |
| --- | --- | --- |
| Local harness or agent | `http://127.0.0.1:4848/mcp` | Required local bearer token. No HTTPS certificate needed. |
| LAN agent | `https://calculator.example.org/mcp` | Gateway validates an OAuth access token for this resource. |
| Remote agent | Same HTTPS endpoint through a managed gateway | Explicit deployment approval, scoped access and network limits. |
| Optional stdio host | Private child process | OS process permissions and inherited pipes. No HTTP credential. |

### Local development

1. Bind only to `127.0.0.1` by default. Reject non-loopback and wildcard
   addresses in local mode. Fail clearly on a busy port. For tests, allow
   port 0 and report the actual port before clients connect.
2. After binding, generate a fresh 256-bit random token with the OS random
   source. Write it atomically to `$XDG_RUNTIME_DIR/omarpn-mcp/PORT.token`
   using the actual port, directory mode 0700 and file mode 0600. Check
   ownership, refuse symlinks and fail closed if private storage is unavailable.
   Remove only this instance's file on shutdown. Restart invalidates old tokens.
3. Require `Authorization: Bearer <token>` on every MCP request, including
   discovery. Compare using a constant-time library function. Return 401 on
   missing or invalid credentials before tool dispatch. Never accept secrets
   in URLs, command arguments or tool inputs. Redact headers in every log.
4. The harness may read the matching token file only for the exact local
   endpoint. Disable credential forwarding on redirects. Hosts without a file
   reader can load it into a secret store and refresh it after a restart.
   Document a tested host configuration before release.

This simple local credential is a deployment convention, not a full OAuth
implementation. It protects against unauthenticated clients but cannot
distinguish programs running as the same OS user. Use separate instances
and OS accounts for separate trust boundaries. A remote host's localhost
refers to the host itself. Never send the local token to a different machine.

### LAN and remote access

Keep the calculator on loopback. Expose only a same-machine HTTPS gateway.
Do not publish port 4848 or send bearer credentials over plaintext LAN HTTP.
Follow [MCP authorization](https://modelcontextprotocol.io/specification/2026-07-28/basic/authorization)
at the gateway. Publish protected resource metadata and a 401 challenge.
Use an existing authorization server for sign-in, consent and short-lived
tokens. For unattended harnesses, test a separately approved service identity.

Validate issuer, audience, expiry and scopes for each request. Separate
calculation from later state access. Return 403 for insufficient scope.
Give each client a separate grant and test revocation. Define the maximum
revocation delay, including cached decisions. Never pass the external bearer
token to the calculator. Authenticate the gateway to a dedicated backend
instance with its own credential. Strip caller-supplied identity headers
and accept verified caller context only from that gateway. Disable direct
local-client access to that instance. Fail closed on missing policy or TLS.

## What the agent sees

Publish [MCP tool schemas](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)
with operand order, stack effects, units, precision, examples, resource limits
and side effects. List only implemented, enabled capabilities. An agent should
be able to choose `calculate` for arithmetic without knowing the app's name.
The first tool could describe itself this way.

> Evaluate a decimal calculation using an ordered list of reverse Polish
> tokens. Use for precise arithmetic and square roots. Operands precede the
> operator. For division, supply the numerator first. Returns one real value
> as a string. Each call starts with an empty stack.

### First tool

Example `calculate` arguments and returned `structuredContent`, omitting the
MCP envelope. Mirror the structured result in the text content for clients
that require it.

```json
{"tokens":["3","3","*","4","4","*","+","sqrt"]}
```

```json
{"ok":true,"result":{"type":"real","value":"5","display":"5"},"storageDigits":64}
```

Require `tokens` and reject unknown fields. Allow an optional integer
`significantDigits` from 1 through 64 for rounded output alongside the stored
value. Advertise that range in the schema. Requests for 100 decimal places
are outside it. Never silently clamp them.

The [MCP profile](../../src/restricted.cpp) already accepts signed decimal
strings with a point separator and the canonical tokens `+`, `-`, `*`, `/`,
`sqrt`. Push a literal once. Binary operators consume y then x, with x on
the right. Validate the entire array before arithmetic. Existing limits are
128 tokens, 66 characters per token, 64 digits per literal, depth 32, one
final real and a 250 ms evaluation deadline. Preserve the engine's magnitude
checks. Bound request bytes, queued work, simultaneous clients and response
size separately. Check cancellation between operations and bound individual
operation costs.

Use `Calculation::fullText()` for the stored value and `display()` for
presentation. [Decimal storage](../../src/decimal.cpp) currently uses 64
significant digits. Working precision and display precision do not guarantee
that many correct digits in an ill-conditioned calculation. Do not round-trip
through binary JSON numbers. For future typed values retain exact fractions,
dimensions, matrix shape and word type separately from display strings.

Reject malformed protocol messages at the protocol layer. For a valid call
that fails, set `isError`, return a stable calculator error code, a short safe
message and a zero-based token index when known. For example, `["8","0","/"]`
fails at index 2. Never return a partial result as success. Add position
tracking to the evaluator before promising it for repeated tokens. Test
invalid input, underflow, excess results, unsupported precision, timeouts
and disconnects separately.

### Later tools

| Tool | Contract |
| --- | --- |
| `list_operations` | Return only enabled operations, their operand and result types, examples and limits. Discovery grants no execution rights. |
| `open_calculator`, `close_calculator` | Allocate or release a private calculator. Return a handle and initial revision on open. |
| `get_display`, `get_stack` | Return formatted rows and modes or typed stored values, bottom to top with X last. Report entry separately. |
| `run_steps` | Apply one bounded sequence of reviewed stack operations. Optionally return an indexed, size-limited trace. |
| `press_keys` | Interpret reviewed physical key IDs through [keypad.cpp](../../src/keypad.cpp). Check the resolved action after every shift. |
| `set_base`, `set_angle` | Set BIN/OCT/DEC/HEX or DEG/RAD/GRAD explicitly. Keep `calculate` independent of these settings. |
| `get_memory`, `undo` | Inspect only this calculator's registers, or reverse its latest successful transaction. |
| `trace_program` | Optionally inspect a validated, bounded in-memory subset. No general script runner. |

Keep the one-result contract of `calculate` stable. Give multi-result and
exact typed operations their own reviewed schema. Use explicit precision
limits in discovery. If an agent requests more precision than supported,
return a capability error before evaluation.

## Console and privacy

Show start, connection, discovery, call start, completion, rejection,
cancellation, disconnect and shutdown events. Include server-assigned IDs,
known tool names, counts, duration, status and stable error codes. Count
rejected and cancelled calls separately. Offer the same event fields as
JSON lines on stderr for the harness. Keep logs ephemeral by default.

Default logs omit raw requests, prompts, operands, stack values, results,
free-form errors, paths, credentials and arbitrary client IDs. Limit and escape any
client label, including terminal controls and misleading Unicode. Map unknown
tools to a fixed label. Rate-limit repeated messages and summarize dropped
events. A result belongs on the requesting client's channel. An agent host
may send that result to a remote model. Explain this when configuring access.
A server log proves a client called a tool, not who prompted it or why.

An explicit `--trace` on a dedicated local development instance may show
validated RPN tokens and results on its terminal. Warn at startup, require
synthetic data, disable it in gateway mode and never include headers, secrets,
raw bodies or private handles. Keep trace output separate from JSON event logs.

## Relationship to the AI features

| Existing work | Reuse | Keep separate |
| --- | --- | --- |
| [Restricted calculations](../development/DEVELOPMENT.md#restricted-calculations) | `Restricted::Calculation::evaluate(Profile::MCP, …)`, catalog, value semantics, limits and tests | The Story profile's advertised functions and quantities never expand MCP permissions. |
| [Terminal assistant](../manual/models.md) | Lessons from cancellation, stale replies, explicit acceptance and retry handling | The external agent interprets requests. No nested `/ask`, solver calls, provider configuration, model listing or inherited consent. |
| [Knowledge library](../../src/knowledge.json) and retrieval | Reviewed examples with stable IDs, filtered against the enabled MCP catalog | No embeddings, vector cache, location, currency inference or unreviewed operations. Validate examples before publishing them. |
| [Evaluation harness](../development/llm-evaluation.md) and [11G trials](LLM-11G.md) | Offline case selection, frozen fixtures, repeatable comparisons and explicit live-run budgets | Keep protocol correctness, numerical correctness and model tool selection as separate scores. Never require a live provider for CI. |

Preserve the existing [solver boundary](LLM.md#shared-restricted-calculation-api).
An agent's tool arguments, model-generated RPN and program text are untrusted.
Validate types, duplicate fields, sizes and every operation before dispatch.
Reject aliases, names, quoted commands and nested payloads outside the tool's
grammar. A request cannot widen an allowlist. Never expose unrestricted
backend execution through a convenience tool.

## Private transactions and recovery

Stateless `calculate` always starts empty. Later, `open_calculator` allocates
private in-memory state and returns an opaque, unguessable handle. Bind it to
the authenticated caller and grant. On local instances sharing one token,
the handle is an additional secret. Require both on every stateful call.
Never infer ownership from a TCP connection, source IP, client label or
JSON-RPC ID. HTTP requests can use different connections. Expire calculators
on explicit close, inactivity, revocation or shutdown. Closing a stdio child
also drops all its state.

1. Require a handle, expected revision and client-generated operation ID for
   each write. Serialize writes per calculator. Reject stale or foreign handles.
2. Stage the complete sequence on a private copy. Capture the starting revision
   before work begins. Preserve the full `Backend::Value`, entry, pending modes,
   LAST X, registers and both history branches. A persisted session is not a
   rollback mechanism.
3. Recheck cancellation, ownership and revision on the owning thread before
   committing. Apply one undo step per successful change. Reads and no-ops
   leave history alone. A failure at any step discards the entire attempt.
4. Cache completed operation IDs with an argument fingerprint and response
   for a bounded period within the calculator. Replays return the same outcome.
   Reject reuse with different arguments. After an uncertain result, read the
   revision before retrying. A reconnect may reuse a valid handle. Never recreate an expired one.

[Restricted::Target](../../src/restricted.h) supports one reviewed result
against an unchanged backend. It does not implement arbitrary stack transactions.
Add a dedicated engine API for those operations. Compare both history branches
after a failed sequence and after the next undo and redo.

## Phased delivery

Each milestone is a proposed, separately testable commit. **Phase 3 is the
first usable local release.** Phases 4, 5 and 6 can start independently
after Phase 3. Remote trials require Phase 5. The optional stateful and
program tools do not block the stateless service.

### Phase 1 — TCP listener and operator console

- [ ] **1A** Add an optional headless CMake target. Verify the HTTP dependency
  on both supported architectures without changing existing frontend builds.
- [ ] **1B** Implement loopback binding, port selection, local token creation,
  permission checks, request authentication and orderly Ctrl+C shutdown.
  Test collisions, restart, stale credentials and unavailable runtime storage.
- [ ] **1C** Validate HTTP methods, Host, Origin and media types. Bound requests
  and timeouts before expensive work. Reject oversized or stalled input.
- [ ] **1D** Add human and JSON console events, counters and redaction tests.
  Test a busy client alongside an idle one and verify clean shutdown.

**Exit check.** A local probe reaches the authenticated endpoint without a
certificate. Requests without a valid token cannot enter the dispatcher.
No LAN listener, GUI or model provider is required.

### Phase 2 — MCP and stateless arithmetic

- [ ] **2A** Implement version checks, discovery, tool listing and JSON-RPC
  errors. Test conflicting metadata, duplicate fields and unsupported revisions.
- [ ] **2B** Expose only `calculate` through the MCP profile. Test the triangle,
  subtraction, division, square root, rounding, position reporting and refusals.
- [ ] **2C** Add bounded parallel evaluation, deadlines and cancellation.
  Verify a failed call cannot affect the next request or another client.
- [ ] **2D** Add local-only `--trace`. Test that normal logs omit canary inputs,
  trace output excludes credentials and clients cannot enable it remotely.

**Exit check.** An authenticated HTTP client discovers the tool, obtains 5,
receives a structured division error and successfully calculates again.

### Phase 3 — Connecting harness and local release

- [ ] **3A** Build `bin/mcp-test` with offline `--list`, `--case`, `--group`
  and `--url`. Never stop an operator's server. In CI run a disposable
  loopback listener with isolated runtime, config, cache and state directories.
- [ ] **3B** Verify authentication, redirects, discovery, malformed requests,
  concurrent clients, disconnects, retries, log redaction and restart. Report
  per-case status, latency and totals with nonzero exit on failure.
- [ ] **3C** Compare answers with independent numerical references. Use CLI
  parity only as an integration check. Score expected refusals separately.
- [ ] **3D** Test an independent MCP host over HTTP. Publish setup instructions,
  supported revisions and headless installation checks on x86-64 and ARM64.
  Keep the existing Arch packages usable without the optional server.
- [ ] **3E (optional)** Add stdio for hosts that need it. Verify schema and
  result parity, clean stdout, cancellation and child-process cleanup.

**Exit check.** Reproduce the two-terminal walkthrough and exercise the
same URL from a separate MCP host. Offline CI needs no model or external
network. The release requires 3A–3D.

### Phase 4 — Reviewed mathematics

- [ ] **4A** Add searchable operation descriptions, constants and bounded scalar functions
  individually, including powers, logs and trigonometry with explicit angle units.
  Test the mortgage case and reject unsafe exponents before MPFR.
- [ ] **4B** Add explicit quantities and conversions. Test both unit cases,
  incompatible units and absolute versus relative temperatures.
- [ ] **4C** Add exact fractions and typed arrays separately. Bound dimensions,
  work and output. Verify the fraction and eigenvalue cases independently.
- [ ] **4D** Evaluate a separate higher-precision contract with independent
  rounding and cancellation tests. Keep current limits unless accuracy and
  resource bounds can be demonstrated.

**Exit check.** Every advertised operation has a passing example, a boundary
test and a rejection case. The Story and MCP catalogs remain independent.

### Phase 5 — Authenticated network deployment

- [ ] **5A** Configure a trusted HTTPS gateway with a dedicated loopback
  backend. Test TLS verification, direct access rejection and disabled trace.
- [ ] **5B** Implement MCP resource metadata, authorization challenges and
  scoped client grants using an existing OAuth provider. Test invalid audience,
  expiry, revocation, missing scope and caller identity isolation.
- [ ] **5C** Add per-caller quotas, global backpressure and gateway timeouts.
  Confirm one slow client cannot starve others. Verify proxy logs redact secrets.
- [ ] **5D** Connect a second machine over a private LAN. Document credential
  rotation, emergency shutdown and rollback. Review remote exposure separately
  before permitting clients outside the trusted network.

**Exit check.** An authorized remote harness can run the arithmetic suite via
HTTPS. Revoking it leaves another client working. Neither can bypass the gateway.

### Phase 6 — Optional live agent evaluation

- [ ] **6A** Freeze the prompt corpus, supported tool schemas, expected results
  and allowed refusals. Record the host, model and server revisions.
- [ ] **6B** Run natural-language prompts through a real agent only with
  explicit opt-in and a call budget. Use synthetic inputs. Keep this outside
  CI and separate from the offline harness.
- [ ] **6C** Report tool selection, valid arguments, verified results, correct
  refusals, unnecessary calls and latency separately. Include control prompts
  that need no calculator. Compare versions against the same frozen cases.

**Exit check.** A failure can be attributed to discovery, the agent's plan,
protocol handling, calculation or final explanation. This phase can start
after Phase 3 with only the supported subset.

### Phase 7 — Private stack and HP-style interaction

- [ ] **7A** Add caller-owned handles, typed snapshots and cleanup.
  Test two agents using different modes and values at the same time.
- [ ] **7B** Add transactional `run_steps`, stack inspection, trace and undo.
  Verify the PICK example, operand order, LAST X, stale writes and lost replies.
- [ ] **7C** Review physical keys, shifted actions, registers and mode changes.
  Reject unsupported actions before commit. Check the next undo and redo.

**Exit check.** Replaying an operation cannot apply it twice. Test connection
reuse, reconnection, expiry and revocation without exposing another stack.

### Phase 8 — Optional program analysis

- [ ] **8A** After the reviewed scalar and trace work in Phases 4 and 7,
  define a small HP-compatible grammar and a documented compatibility
  table. Start with straight-line operations. Reject unknown instructions,
  external references, I/O, dynamic evaluation and unbounded control flow.
- [ ] **8B** Add isolated bounded traces with source positions and stack
  snapshots. Verify both program cases and compare with the [TUI debugger](../manual/programs.md).
- [ ] **8C** Test adversarial programs, output truncation and cancellation.
  If isolation cannot be demonstrated, ship inspection without execution.

**Exit check.** The agent can distinguish a predicted trace from an observed
one and identify the first mismatch without changing a persistent session.
