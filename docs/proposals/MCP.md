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

Proposed developer walkthrough from the repository root, with no other
OmaRPN process running. In terminal one, start the foreground server.

```sh
./build/omarpn-mcp serve --name demo
```

In terminal two, run a deterministic client against that already running
instance. The harness uses the same protocol as an agent.

```sh
bin/mcp-test --connect demo --case triangle
```

The server console might show the following. The server assigns the connection
and call numbers. The client label is a sanitized, self-reported name.

```text
18:42:00 ready       instance=demo transport=local
18:42:03 connected   client=c1 label=omarpn-harness
18:42:03 discovery   client=c1 method=tools/list tools=1
18:42:03 started     client=c1 call=1 tool=calculate tokens=8
18:42:03 finished    client=c1 call=1 tool=calculate status=ok elapsed_ms=2
18:42:03 disconnected client=c1 calls=1
```

The harness prints `PASS triangle  expected=5  actual=5`. For a real agent,
configure its MCP host to run `./build/omarpn-mcp connect --name demo` using
an absolute executable path. Ask “Find the hypotenuse of a right triangle
with sides 3 and 4.” Watch the second connection use the same tool. A host
may cache discovery or choose not to call a tool. Only report calls observed
by the server. For example, a host that corrects an unsupported token
could produce this sequence on the same console.

```text
18:43:10 connected    client=c2 label=agent-host
18:43:11 rejected     client=c2 call=1 tool=calculate status=invalid_token
18:43:12 started      client=c2 call=2 tool=calculate tokens=8
18:43:12 finished     client=c2 call=2 tool=calculate status=ok elapsed_ms=1
```

The operator can see the retry without seeing the calculation. A harness
connecting while the agent is active gets another connection and cannot
read the agent's inputs or inspect its calculator. Stop the server with Ctrl+C.

## Requests worth testing

Keep the natural-language prompts as agent evaluation cases. Pair each with
a deterministic tool fixture and an independent expected answer or refusal.
The agent chooses the operations and explains the answer. The server receives
structured arguments. The user need not mention RPN.

| Request | What to check | Earliest proposed support |
| --- | --- | --- |
| “Find the hypotenuse of a right triangle with sides 3 and 4.” | `3 3 * 4 4 * + sqrt` gives 5. | Phase 1 |
| “Check whether these two mathematical expressions produce equivalent results.” | Compare `(x+1)²` and `x²+2x+1` at supplied values using multiplication. A counterexample disproves equivalence. Matching samples do not prove it. | Phase 1 for numerical checks |
| “What is the square root of 2 to 100 decimal places?” | Report the stored precision limit. Never pad a 64-digit answer or promise a correctly rounded 100-place result. Offer a shorter answer. | Phase 1 refusal, higher precision requires separate work |
| “Calculate (1 + 10⁻³⁰) raised to 10³⁰ to 50 significant digits. Show the RPN and explain why my calculator returns 1.” | Rounding the base to 1 loses the increment. Reject the unsupported power and huge exponent. A future stable implementation must independently match `2.7182818284590452353602874713513033568430175710823` at 50 significant digits. | Phase 1 refusal, numerical research case |
| “Run `3 4 5 3 PICK -` and show every stack level after each operation.” | Consume depth 3 before copying. The last two stacks are `[3,4,5,3]` and `[3,4,2]`, X last. | Phase 3 |
| “Calculate the monthly payment on a $350,000 mortgage at 6.25% over 30 years.” | State the assumptions of a fixed nominal annual rate divided by 12, 360 end-of-month payments, principal and interest only. Round once to $2,155.01. Ask for missing terms. | Phase 4, bounded powers |
| “Convert 65 mph to meters per second, then use the unrounded result to find the distance traveled in 12 seconds.” | Carry `29.0576_m/s` through multiplication to `348.6912_m`. Check dimensions as well as digits. | Phase 4, quantities |
| “Convert 32 psi to kilopascals.” | Approximately `220.6322333814_kPa`. Check the target unit and declared rounding. | Phase 4, quantities |
| “Calculate the exact sum of 1/7, 2/13 and 5/17.” | Return the reduced fraction `914/1547`. A decimal approximation fails the case. | Phase 4, fractions |
| “Find the eigenvalues of this matrix.” | Ask for the matrix if absent. For `[[2 1][1 2]]`, compare the unordered pair 1 and 3. | Phase 4, matrices |
| “Write and verify an HP 48 program that calculates compound interest.” | State the input order and rate convention. For principal, periods and rate per period, `<< 1 + SWAP ^ * >>` computes the final balance. Check `1000 2 0.05` gives 1102.5, interest 102.5. Zero periods or zero rate leaves 1000. | Phase 5, reviewed subset |
| “Here’s my HP 48 program. Find the first instruction where the stack differs from what I expected.” | Request the source, inputs and expected trace. With `8 2` and `<< SWAP / >>`, an expected first step of division diverges at `SWAP`. Identify the location and before/after values. | Phase 5, reviewed subset |

The phase column describes server capabilities. An agent may derive a formula
using simpler operations, but must disclose approximations and cannot claim a
program ran when it only inspected the source. Distinguish OmaRPN behavior
from verified HP 48G/GX behavior using the [command verification guide](../development/DEVELOPMENT.md#command-verification).

## Process and connection model

```mermaid
flowchart LR
    Agent["Agent host"] <-->|MCP stdio| Adapter["omarpn-mcp connect"]
    Adapter <-->|Private local socket| Server["omarpn-mcp serve"]
    Harness["Offline harness"] <-->|Private local socket| Server
    Server --> Console["Operator console on stderr"]
    Server --> Core["omarpn_core"]
    Core --> A["Private calculator A"]
    Core --> B["Private calculator B"]
```

- **One executable, two commands.** `serve` owns validation, tool dispatch,
  limits, calculator state and console output. `connect` adapts an MCP host's
  stdio to the named server. It forwards messages over one connection and
  performs no calculations. Missing server or ambiguous name is an error.
  Never start a hidden replacement or fall back to a different instance.
- **Local transport.** Start with a private Unix socket in an owner-only
  directory under `$XDG_RUNTIME_DIR`. Accept a short validated instance name,
  refuse unsafe paths, verify peer credentials at both ends and protect live
  sockets from replacement. Close and clean up only the socket this process
  created. No listening TCP port, background service or automatic startup.
  Same-user processes can connect. Use a dedicated instance for each trust
  boundary. A client label is never authentication.
- **MCP contract.** Pin a tested revision and publish the compatibility matrix.
  Target [2026-07-28 discovery and versioning](https://modelcontextprotocol.io/specification/2026-07-28/basic/versioning)
  with per-request metadata and `server/discover`. Test older initialization
  flows separately before claiming support. Use [stdio framing](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/stdio)
  on both sides of the adapter. Reserve its stdout for MCP messages. Document
  the socket as a [custom transport](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports).
  Distinguish protocol discovery from `tools/list` and `tools/call`.
- **Process boundaries.** Link the headless server to `omarpn_core` and the
  minimal transport dependencies. Keep socket and logging code outside the
  engine. Never run a shell, spawn the CLI, drive keys through a GUI or call
  `Terminal::Workspace::submit()`. No terminal profiles, startup files, history,
  session restore, clipboard, filename completion, imports, exports or provider
  calls. A process boundary alone does not restrict filesystem access.
- **Lifetime.** Start with independent, stateless calculations. Later, an
  explicitly opened calculator belongs to one connection. Give it its own
  stack, modes, registers and undo history. Use an opaque handle on calls
  that need state. Drop it on close, timeout, disconnect or shutdown. Never
  treat a protocol request ID or client name as a calculator identifier.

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

Never print raw requests, prompts, tokens, stack values, results, free-form
errors, paths, credentials or arbitrary client IDs. Limit and escape any
client label, including terminal controls and misleading Unicode. Map unknown
tools to a fixed label. Rate-limit repeated messages and summarize dropped
events. A result belongs on the requesting client's channel. An agent host
may send that result to a remote model. Explain this when configuring access.
A server log proves a client called a tool, not who prompted it or why.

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

Each agent calculator owns its state. Stateless `calculate` never mutates it.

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
   revision before retrying. A new connection cannot recover a discarded handle.

[Restricted::Target](../../src/restricted.h) supports one reviewed result
against an unchanged backend. It does not implement arbitrary stack transactions.
Add a dedicated engine API for those operations. Compare both history branches
after a failed sequence and after the next undo and redo.

## Phased delivery

Each milestone below is a proposed, separately testable commit. The first
useful release ends at Phase 2. Later phases can ship independently once their
prerequisites are met.

### Phase 1 — Standalone calculator and console

- [ ] **1A** Add a headless CMake target with `serve` and `connect`. Test
  startup, private endpoint ownership, duplicate names, shutdown and cleanup.
- [ ] **1B** Implement framing, version checks, discovery and tool schemas.
  Test invalid frames, size limits and a clean adapter stdout.
- [ ] **1C** Expose only stateless `calculate` through the MCP profile.
  Verify triangle, subtraction, division, root, rounding and refusal fixtures.
- [ ] **1D** Add human and JSON console events. Run two clients concurrently
  with distinct canary values. Check correlation, redaction and cancellation.

**Exit check.** A client can observe discovery, calculate 5 and recover after
division by zero without a GUI, network, credentials or saved user state.

### Phase 2 — Connecting harness and first release

- [ ] **2A** Build `bin/mcp-test` as an independent protocol client with
  `--list`, `--case`, `--group` and `--connect`. In CI launch a disposable server
  under `build/` with temporary runtime, config, state and cache directories.
  In attach mode never stop an operator's server.
- [ ] **2B** Run fixtures directly and through the stdio adapter. Verify
  discovery, exact schemas, malformed messages, cancelled work, disconnects,
  retries, client isolation, log contents and a second successful connection.
- [ ] **2C** Check numerical answers against independent references. Compare
  identical CLI examples for integration parity only. Separate unsupported
  cases from incorrect answers. Require a refusal when the capability is absent.
- [ ] **2D** Exercise a separate MCP host, record supported revisions, document
  setup and teardown, and test headless builds on x86-64 and ARM64. Preserve
  existing package contents and make server installation explicit.

**Exit check.** A maintainer can reproduce the two-terminal demonstration.
Offline CI passes without any model calls. An independent host can use the
same server through the adapter.

### Phase 3 — Private stack and HP-style interaction

- [ ] **3A** Add connection-owned handles, typed snapshots and cleanup.
  Test two agents using different modes and values at the same time.
- [ ] **3B** Add transactional `run_steps`, stack inspection, trace and undo.
  Verify the PICK example, operand order, LAST X, stale writes and lost replies.
- [ ] **3C** Review physical keys, shifted actions, registers and mode changes.
  Reject unsupported actions before commit. Check the next undo and redo.

**Exit check.** Replaying an operation cannot apply it twice. Disconnecting
one agent discards only its calculator.

### Phase 4 — Reviewed mathematics

- [ ] **4A** Add searchable operation descriptions and bounded scalar functions
  individually. Test the mortgage case and reject unsafe exponents before MPFR.
- [ ] **4B** Add explicit quantities and conversions. Test both unit cases,
  incompatible units and absolute versus relative temperatures.
- [ ] **4C** Add exact fractions and typed arrays separately. Bound dimensions,
  work and output. Verify the fraction and eigenvalue cases independently.
- [ ] **4D** Evaluate a separate higher-precision contract with independent
  rounding and cancellation tests. Keep current limits unless accuracy and
  resource bounds can be demonstrated.

**Exit check.** Every advertised operation has a passing example, a boundary
test and a rejection case. The Story and MCP catalogs remain independent.

### Phase 5 — Optional program analysis

- [ ] **5A** Define a small HP-compatible grammar and a documented compatibility
  table. Start with straight-line operations. Reject unknown instructions,
  external references, I/O, dynamic evaluation and unbounded control flow.
- [ ] **5B** Add isolated bounded traces with source positions and stack
  snapshots. Verify both program cases and compare with the [TUI debugger](../manual/programs.md).
- [ ] **5C** Test adversarial programs, output truncation and cancellation.
  If isolation cannot be demonstrated, ship inspection without execution.

**Exit check.** The agent can distinguish a predicted trace from an observed
one and identify the first mismatch without changing a persistent session.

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
after Phase 2 with only the supported subset.
