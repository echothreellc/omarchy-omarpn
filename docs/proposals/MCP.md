# OmaRPN for agents

**Proposal.** `omarpn-mcp` is a standalone calculator frontend for agents, alongside
`omarpn-cli` and `omarpn-tui`. The [restricted evaluator](../../src/restricted.cpp)
and the [Phase 1 listener](../development/DEVELOPMENT.md#local-mcp-server)
support read-only discovery and nine stateless RPN calculation tools. See the
[local setup and harness guide](../manual/mcp.md).
Review the [threat model](MCP-THREAT-MODEL.md) and the [roadmap](../../ROADMAP.md#local-mcp-server).

Start it in a terminal, watch a client connect, and see which tools the agent
uses, how long they take and whether they succeed. The agent gets its own
calculator. **No desktop integration is planned.** The server never starts,
attaches to, reads or controls another calculator. It needs no graphical
session, model provider, credentials for a model or internet connection.

## Mathematical capability

**Maximize useful mathematical capability within measured resource budgets.**
Document the technical, numerical or security reason for every restriction
and the evidence that would justify revisiting it. Prefer operation-specific
limits when workload can be estimated from the inputs. Keep independent
bounds on memory, request and response sizes, concurrent work and time.

## Transport choices

A build can support any nonempty subset of stdio, Unix sockets and
Streamable HTTP. The harness supports all three.

Prefer stdio for a private agent and Unix sockets for independent clients
sharing a calculator under one account. Explicit loopback HTTP remains
available for interoperability within the [accepted T003 scope](MCP-THREAT-MODEL.md#phase-4-review).

**Every server invocation must select exactly one transport**, even if the
build supports only one. The server has no default. With no selector, print
usage to stderr and exit nonzero. Reject repeated, conflicting, unavailable
or mismatched options before opening a listener, creating a token or reading
MCP input. `--help` and `--version` exit without starting a server.

| Transport | Proposed server command | Harness or client |
| --- | --- | --- |
| Streamable HTTP over TCP | `omarpn-mcp --http` | Attach with `bin/mcp-test --url http://127.0.0.1:4848/mcp` |
| Stdio | `omarpn-mcp --stdio` | Launch a private child with `bin/mcp-test --spawn ./build/mcp/omarpn-mcp` |
| Unix domain socket | `omarpn-mcp --unix demo` | Attach with `bin/mcp-test --unix demo`, or use the adapter `omarpn-mcp connect --unix demo` |

**Only the harness may default to stdio, and only when it launches the
server directly.** In `--spawn` mode it supplies `--stdio` to the child
unless the operator selects `--transport http` or `--transport unix` on the
harness. Those overrides launch the child with `--http --port 0` or
`--unix NAME` using a fresh test name. The harness reads the bound endpoint
from the child's readiness event. If stdio is unavailable, require an
explicit supported choice. Never fall back to a
listener. Third-party launchers can put `--stdio` in their child arguments.
The server never infers a transport from its parent, environment, a pipe or
the absence of a terminal.

When attaching to a running server the harness requires exactly one of
`--url URL` and `--unix NAME`. It never guesses a port or socket. Reject
attach options combined with `--spawn`. Offline `--list` requires neither.
Only `--http` permits `--bind`, `--port` and `--token-file` on the server.
Address, port and token policy defaults apply only after HTTP selection.

Every shipped transport must pass the same discovery, arithmetic, refusal
and cancellation fixtures. An adapter is only needed when a host cannot
speak the selected transport. The [client acceptance checks](#client-acceptance-criteria)
identify which paths need a real host. Do not claim compatibility based on
a harness run alone.

## First run

For the recommended stdio and Unix setups see the [local setup guide](../manual/mcp.md).
This interoperability walkthrough uses the [headless HTTP build](../development/DEVELOPMENT.md#local-mcp-server). Use a trusted local machine
and a bearer token. Read the [local trust assumptions](#local-http-credentials)
before configuring a persistent client. Use a gateway for HTTPS. Never expose the plain
HTTP listener to another machine.

From the repository root, start the foreground server in terminal one.
These two invocations are equivalent. Run just one.

```sh
./build/mcp/omarpn-mcp --http
./build/mcp/omarpn-mcp --http --bind 127.0.0.1 --port 4848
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
Ask “Find the hypotenuse of a right triangle with sides 3 and 4.” This excerpt from a local authenticated check includes a
successful calculation, division by zero and recovery. Connection events
are omitted.

```text
discovery elapsed_ms=0 http=200 method=server/discover request=1 uptime_ms=1
accepted elapsed_ms=0 http=200 method=tools/list request=2 uptime_ms=2
started elapsed_ms=0 request=3 tool=calculate uptime_ms=2
finished elapsed_ms=0 http=200 method=tools/call request=3 status=ok tokens=8 tool=calculate uptime_ms=3
started elapsed_ms=0 request=4 tool=calculate uptime_ms=3
finished code=DIVISION_BY_ZERO elapsed_ms=0 http=200 method=tools/call request=4 status=error tokens=3 tool=calculate uptime_ms=3
started elapsed_ms=0 request=5 tool=calculate uptime_ms=3
finished elapsed_ms=0 http=200 method=tools/call request=5 status=ok tokens=3 tool=calculate uptime_ms=3
shutdown authenticated=5 cancelled=0 connections=5 dropped=0 failed=1 ok=2 rejected=0 uptime_ms=4
```

The server assigns each request a local number. Use it to match start and
completion events. Hosts may cache discovery or answer without calling a
tool. The console reports only observed activity. Ctrl+C stops accepting requests, cancels outstanding work and
removes only the ephemeral token it created.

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
    Local["Local client or stdio adapter"] <-->|Unix socket| Unix["Optional Unix mode"]
    Unix --> Dispatch
    Dispatch --> Core["omarpn_core"]
```

- **Headless executable.** The C++ listener uses Qt Network, llhttp for
  incremental HTTP parsing, libsodium for local credentials and simdjson
  for JSON-RPC validation. See [admission limits](#http-admission-and-resource-limits).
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
- **Optional Unix socket.** Use a [custom MCP transport](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports)
  with newline-delimited UTF-8 JSON-RPC and stdio cancellation semantics.
  Resolve a validated short name to `$XDG_RUNTIME_DIR/omarpn-mcp/NAME.sock`.
  Require an owner-only directory (0700), socket (0600) and matching peer
  credentials at both ends. Refuse unsafe paths, symlinks and live collisions.
  Remove only the socket this process created. Give each adapter one private
  connection. The adapter forwards messages without starting another server
  or opening TCP. Keep diagnostics off stdout.
- **Engine boundary.** Keep transport, credentials and logging outside
  `omarpn_core`. Never start a shell, spawn the CLI, drive a GUI or call
  `Terminal::Workspace::submit()`. Do not load terminal profiles, startup
  files, history, sessions or provider settings. Exclude clipboard access,
  filename completion, imports and exports.

### HTTP admission and resource limits

Use these Phase 4.5 budgets for local HTTP. Base performance decisions on
native hardware. Record peak memory, rejection latency, host contention
and fairness. Use QEMU for compatibility and correctness checks and to
identify cases for native investigation. Require native ARM64 measurements
before drawing ARM64 performance conclusions or tuning for that platform.
Apply limits before allocating or buffering unbounded
input, including for unauthenticated clients.

| Resource | Local ceiling |
| --- | ---: |
| Body, including JSON whitespace | 64 KiB |
| Headers, combined / each | 16 KiB / 4 KiB |
| Header count | 64 |
| Request target | 1 KiB |
| JSON container depth | 12 |
| Connections per instance | 32 |
| Running / queued calculations per instance | 4 / 16 |
| Receive deadline from first byte, including headers | 5 s |
| Evaluation including queue wait | 2 s |
| Serialized response including both result forms | 160 KiB |
| Idle connection / blocked response write | 15 s / 5 s |

**1B selection.** Use Qt Network with llhttp 9 for incremental HTTP/1.1
parsing. This lets us cap wire bytes and enforce absolute deadlines before
routing, independent of [Qt HTTP Server version-specific controls](https://doc.qt.io/qt-6/qhttpserverconfiguration.html).
Accept one request per connection, close after the response and cap chunked
wire data at 128 KiB in addition to the decoded body limit. Reject trailers,
folded headers, repeated field names, upgrades and Expect. Use a global
bucket of 64 connections replenished at 32 per second, including failed
authentication. This allows two waves of 32 clients. Return 429 on rate
exhaustion and close excess connections at the hard concurrency cap.

The [disposable probe](../../tests/mcp_admission.py) measured the following
with 30 incomplete bodies, an idle client and a healthy request. Timings
are sample observations. QEMU peak RSS includes emulator costs. Neither
measurement predicts production arithmetic throughput.

| Arch Linux build | Peak RSS (KiB) | Oversize refusal | Healthy request | Receive timeout | Accepted burst |
| --- | ---: | ---: | ---: | ---: | ---: |
| x86-64 | 17732 | 0.16 ms | 0.35 ms | 5.00 s | 64/96 |
| ARM64 under QEMU | 29972 | 1.94 ms | 1.77 ms | 5.01 s | 64/96 |

1. Cap connections, bytes, header counts and elapsed time during reception.
   Reject ambiguous framing, conflicting lengths, unsupported content
   encodings and duplicate singleton headers including Host and Authorization.
   Bound cumulative body bytes across chunks. Close unsafe connections.
2. Require the exact numeric loopback authority with bound port and path
   `/mcp` without a query. Check method, media types and Origin. Local
   mode permits absent Origin and rejects all supplied origins, including
   `null`, with 403. Leave CORS disabled. Ignore forwarding and identity
   headers. Gateway mode needs its own explicit origin and authority policy.
3. Authenticate before parsing JSON or extracting labels and tool names.
   Return a generic unauthorized event on failure.
4. Decode one UTF-8 JSON object. Use simdjson On-Demand on the
   bounded body. Inspect decoded keys before constructing application objects
   as demonstrated in the [parser probe](MCP-THREAT-MODEL.md#parser-feasibility). Track decoded names separately
   in each object and reject duplicates, including escape-equivalent names.
   Test nested duplicates, invalid UTF-8, excess depth, trailing documents,
   unexpected containers and oversized IDs. Cap string IDs at 128 UTF-8
   bytes and preserve signed 64-bit integer IDs exactly. Reject fractional
   and out-of-range numeric IDs without rounding. See [RFC 8259 §4](https://www.rfc-editor.org/rfc/rfc8259#section-4).
5. Validate the envelope, metadata, tool schema and complete token plan.
   Queue bounded work fairly. Pass the remaining deadline to the evaluator.
   Bound queued output and discard late results after cancellation.
   Bind replies and cancellation to a server-owned request record. Clients
   may reuse JSON-RPC IDs. Keep cancelled workers charged against capacity
   until they exit. Verify library thread safety before enabling parallelism.

The [worker tests](../../tests/mcp_parallel.py) exercise a four-worker pool
and 16 queued jobs. Use one worker when MPFR lacks thread-local state.
The owning thread starts the deadline before protocol decoding and checks it
again before delivery. A disconnected socket cancels only its own job.
Workers check cancellation between operations. The server discards late
replies and holds capacity through worker completion. Only the disposable
probe simulates slow operations.

Limit work globally, per connection and per credential. Start with one
outstanding evaluation per connection. A shared local token represents
one principal, so its quota covers all local clients. Neither loopback IP
nor a self-reported label distinguishes callers. Test a healthy client
alongside stalled reads, blocked writes and a saturated queue.

### Protocol acceptance matrix

Test these cases against the pinned [HTTP binding](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http)
and [tool contract](https://modelcontextprotocol.io/specification/2026-07-28/server/tools).
Use authenticated requests for protocol tests. Require JSON POST bodies
and the client's Accept declaration for JSON and event streams. The initial
server returns JSON only.

The [2A protocol tests](../../tests/mcp_protocol.py) cover
[discovery](https://modelcontextprotocol.io/specification/2026-07-28/server/discover)
and direct listing without a prior handshake. Include the
[required per-request fields](https://modelcontextprotocol.io/specification/2026-07-28/basic/index)
in `params._meta` on each request. The only listed tool is
`calculate`. Unknown tools cannot enter the evaluator. The pinned
HTTP revision defines no core client notification. A well-formed
`notifications/*` extension notification is acknowledged and ignored.
It never cancels work or changes state.

| Case | Expected outcome |
| --- | --- |
| Discovery / listing | Supported capabilities / enabled tools only |
| Valid calculation | Matching structured and text content |
| Accepted notification | HTTP 202, empty body |
| Unsupported revision | HTTP 400, `UnsupportedProtocolVersionError` (-32022) with requested and supported revisions |
| Inconsistent mirrored metadata | HTTP 400, `HeaderMismatch` (-32020) |
| Invalid Origin / absent or invalid credential | HTTP 403 / 401 respectively |
| Malformed JSON / invalid envelope | Parse error (-32700) / invalid request (-32600) where applicable |
| Missing required metadata / invalid parameters | HTTP 400, invalid params (-32602) |
| Unknown method / unknown tool | HTTP 404, method not found (-32601) / HTTP 400, unknown tool (-32602) |
| Known tool with invalid arguments or arithmetic failure | Tool result with `isError: true` |
| Oversized body / unsupported content type | HTTP 413 / 415 |
| Credential quota / global queue exhausted | HTTP 429 / 503 before dispatch |
| GET without server streaming support | HTTP 405 with `Allow: POST` |

## Authentication and deployment

| Client | Endpoint | How access is granted |
| --- | --- | --- |
| Local harness or agent | `http://127.0.0.1:4848/mcp` | Required local bearer token. No HTTPS certificate needed. |
| LAN agent | `https://calculator.example.org/mcp` | Gateway validates an OAuth access token for this resource. |
| Remote agent | Same HTTPS endpoint through a managed gateway | Explicit deployment approval, scoped access and network limits. |
| Unix socket client | Named local socket | Owner-only filesystem permissions and verified peer identity. No HTTP token. |
| Optional stdio host | Private child process | OS process permissions and inherited pipes. No HTTP credential. |

### Local HTTP credentials

**Trust assumption.** Plain loopback HTTP authenticates the caller only.
While OmaRPN is stopped, another local process could take its port, receive
a persistent bearer token and supply false answers. A busy-port check at
startup cannot protect an independently reconnecting client. Use this mode
only where local processes with access to the port are trusted. Rotate any
potentially disclosed token. See [bearer disclosure risks](https://www.rfc-editor.org/rfc/rfc6750#section-5).

For stronger isolation use a trusted stdio child or a Unix socket with
verified peers when available. Require HTTPS with verified server identity for
higher-assurance HTTP deployments and remote HTTP endpoints in Phase 5.

Bind only to `127.0.0.1` by default. Reject wildcard and non-loopback binds.
Fail clearly on a busy port. For tests, allow port 0 and publish the actual
port after successful startup. Support two mutually exclusive token policies.

| Policy | Source | Restart and rotation |
| --- | --- | --- |
| Ephemeral (default) | After binding, generate a fresh 256-bit token using OS randomness. Atomically create `$XDG_RUNTIME_DIR/omarpn-mcp/PORT.token` using the actual port. | Remove the owned file on shutdown. A restart issues a different token. |
| Persistent (explicit) | `--token-file PATH` reads an absolute path to an operator-provisioned 256-bit random bearer token from a private file outside the repository. | Keep the file on shutdown and reuse it after restart. Replace it atomically and restart to rotate. Refresh clients when rotated. |

Encode each token as 64 lowercase hexadecimal characters. Allow a single
trailing newline in the file. Require an owner-only
directory (0700) and a regular file (0600) owned by the operator. Reject
symlinks, missing, empty, malformed or insecure credentials. Never overwrite a
persistent file, copy it into runtime storage, fall back to ephemeral mode
on a read error or start unauthenticated. Stop the listener to revoke access
immediately if the token is compromised.

Apply the same file checks in the server and harness. Open relative to
verified directory descriptors, refuse symlinks throughout the path and
check ownership, type and permissions on the opened descriptors. Reject
unsafe ancestors and missing, relative or insecure runtime roots in
ephemeral mode. On Linux publish an unnamed O_TMPFILE with linkat and no overwrite. Fail closed on unsupported storage. Use restrictive permissions from
the outset. Read at most 66 bytes to detect excess data without trusting
reported size. Publish readiness only after the complete token is available.

Hold an exclusive per-port lifecycle lock from publication through cleanup. Keep the empty lock file so overlapping processes always lock the same inode.
Record the created file's device and inode. Leave replacements untouched
on shutdown. After a crash or SIGKILL, fail closed on an existing token.
Explain how the operator can confirm the instance is gone and remove only
the verified stale ephemeral file before restarting. Never auto-reuse stale
credentials. Test startup failure after binding, interrupted publication,
replacement, concurrent starts and abnormal exit.

Require `Authorization: Bearer <token>` on every HTTP MCP request, including
discovery. Use a constant-time library comparison. Return 401 for missing or
invalid credentials before dispatch. Keep secrets out of URLs, command
arguments, configuration committed to source control, tool inputs, errors,
logs and traces. A file path may be passed as an argument.

For the exact loopback endpoint, the harness can read the ephemeral file or
accept an explicit `--token-file PATH` for persistent mode. Bypass proxy
environment settings for local requests. Disable redirects entirely. Match the scheme, numeric
address, actual port and literal path before loading a secret. Reject URL
credentials, queries and fragments. Never forward a local secret elsewhere.
Use a secret manager to supply the same token to hosts that read environment
variables. With a persistent token, restarting the server alone requires no
change to the host environment.

This simple local credential is a deployment convention, not a full OAuth
implementation. It protects against unauthenticated clients but cannot
distinguish programs running as the same OS user. Use separate instances
and OS accounts for separate trust boundaries. A remote host's localhost
refers to the host itself. Never send the local token to a different machine.

### Deployment profiles

Use the same calculator core and stateless tool contracts in all three
profiles. The profile describes how the operator deploys the calculator.
It does not add a CLI flag or change tool permissions.

| Profile | Intended use | Lifecycle and connection |
| --- | --- | --- |
| **Local** | Omarchy desktop and local coding agents | Launch the native executable over stdio per agent, or explicitly start a private Unix listener for sharing. Loopback HTTP requires the T003 trust assumptions. |
| **Isolated** | Agents with Docker or Podman on a host that can run Linux containers | Launch one disposable, network-disabled container per agent. Communicate over stdio. Keep calculator data in memory and remove the container on exit. |
| **Service** | Multiple clients, self-hosted AI platforms and authorized remote agents | Run persistent stateless replicas behind an HTTPS gateway. Only the gateway accepts client traffic. Keep backend connectivity private and authenticated. |

Prefer Local on Omarchy. Choose Isolated for a portable runtime or per-agent
resource controls. Choose Service when clients need a shared endpoint and
the operator can manage authorization, availability and revocation.

**Isolated launch.** Follow the [verified image and Codex setup](../manual/mcp.md#isolated-stdio-with-docker-or-podman).
Both runtime entries use a preloaded digest with stdin open and no TTY.

The runtime pulls the image outside the calculator's network namespace.
The calculator needs no host mounts, provider credentials or persistent
storage. Apply CPU, memory and process limits per container. Keep protocol
messages on stdout and diagnostics on stderr.

**Proposed service topology.** [Phase 5](#phase-5--authenticated-network-deployment)
adds a separate service configuration. The gateway terminates TLS, checks
authorization and enforces caller quotas before forwarding requests.

```mermaid
flowchart LR
    Agents[Authorized MCP clients] -->|HTTPS| Gateway[Gateway]
    Gateway -->|Private authenticated connection| A[Calculator replica A]
    Gateway -->|Private authenticated connection| B[Calculator replica B]
```

Start with one replica. Independent stateless calls can run on any healthy
replica without synchronizing calculator state. All callers sharing a
replica share its resource limits and failure domain. Keep application
budgets and gateway controls in force as capacity changes. Publishing
the calculator port directly is outside this design.

### LAN and remote access

Keep remote access disabled by default. Require a separate threat-model
review before Phase 5 covering gateway identity, backend isolation, trusted
headers, OAuth audience and scopes, credential rotation, revocation, quotas,
availability, log retention, tunnel trust boundaries and emergency shutdown.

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

## Client acceptance criteria

Run these checks manually with explicit approval, synthetic numbers and a
bounded call budget. Keep real accounts, network exposure and provider
charges out of CI. Record host version or test date, transport, protocol
revision, authentication mode and redacted server events. Mark blocked
checks pending. Require a successful observed call for each named client
before claiming support for it.

### Codex (Phase 3)

Use the [Codex MCP configuration](https://developers.openai.com/codex/mcp/).
**Phase 2E inventory verified.** Codex CLI 0.180.0 requested the
[2025-06-18 initialization flow](https://modelcontextprotocol.io/specification/2025-06-18/basic/lifecycle).
The default 2026-07-28 instance rejected it with 400. With an explicit
`--protocol 2025-06-18` loopback instance and an ephemeral bearer, the
isolated Codex app-server inventory returned `calculate`. Redacted events
were `initialize 200`, notification 202 and `tools/list 200`. No account,
model turn or tool invocation was involved. Reproduce manually with
`python3 -B tests/mcp_codex.py build/mcp/omarpn-mcp /usr/bin/codex`.

The [compatibility suite](../../tests/mcp_legacy.py) runs separately from
the real host check. Require the selected protocol header after initialization.
Each instance accepts only its configured revision. Never downgrade on a
malformed request. Both modes share authentication, parser, calculator
permissions and limits. No HTTP session or private state is created.

For this client version, start `./build/mcp/omarpn-mcp --http --protocol 2025-06-18 --token-file "$HOME/.config/omarpn-mcp/local.token"`
with an operator-provisioned file. Supply the matching value in
`OMARPN_MCP_TOKEN` to the Codex process. Example `~/.codex/config.toml` entry:

```toml
[mcp_servers.omarpn]
url = "http://127.0.0.1:4848/mcp"
bearer_token_env_var = "OMARPN_MCP_TOKEN"
```

- [x] Confirm Codex discovers `calculate`. Ask “Use OmaRPN to find the
  hypotenuse of a triangle with legs 3 and 4.” Match the observed tool call
  and returned 5 to the answer in Codex.
- [x] Restart the server with the same file. Reconnect without changing the
  Codex credential and repeat. Rotate the token, verify the old value fails
  with 401, then refresh the client and confirm recovery.
- [x] Codex CLI 0.180.0 discovered the private stdio child using 2025-06-18.
  One approved triangle prompt called `calculate` once and returned 5.
- [x] Codex CLI 0.180.0 discovered the stdio-to-Unix adapter with a
  2025-06-18 listener. One approved triangle prompt called `calculate`
  once and returned 5.

**3D evidence.** Codex CLI 0.180.0 completed two approved synthetic
HTTP turns on 2025-06-18 with a persistent local bearer. Each run showed
`initialize 200`, notification 202, `tools/list 200`, one successful
`tools/call 200` and the answer 5. The second run reused the port and
credential after restart. After atomic replacement and restart the old
credential received 401. A refreshed Codex inventory listed `calculate`.
The installed x86-64 and QEMU ARM64 binaries passed 23 HTTP harness
cases and 19 shared cases each over stdio and Unix sockets on the default
revision. Publishing remains subject to the threat-model release review.

### ChatGPT (Phase 5)

Follow [OpenAI's connection and testing guide](https://developers.openai.com/plugins/deploy/connect-chatgpt).
Use an authorized workspace and either a reachable HTTPS gateway with OAuth
or an approved Secure MCP Tunnel targeting a supported HTTP or stdio server.
The tunnel is a deployment option, not a fourth server transport. Do not
give ChatGPT the developer's localhost URL or persistent local token.

- [ ] Connect, complete authorization and scan tools. Verify that only
  enabled tools appear. Check the actual protocol revision and schema.
- [ ] In a new chat, ask the same triangle question. Match the ChatGPT tool
  invocation and answer of 5 to an independent server event. Check that
  a rejected calculation is reported as an error and a later valid call succeeds.
- [ ] Revoke the test grant or disconnect the tunnel. Confirm new calls
  through that route fail and an independently authorized client still works.
  Remove temporary exposure and record which route was tested.

If either client requires an older initialization flow, add a tested
compatibility path before signing off. A local release may precede the
ChatGPT check. Both checks are required for the combined interoperability claim.

## What the agent sees

Publish [MCP tool schemas](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)
with operand order, stack effects, units, precision, examples, resource limits
and side effects. List only implemented, enabled capabilities. An agent should
be able to choose `calculate_rpn` for RPN arithmetic without knowing the app's name.
The first tool could describe itself this way.

> Evaluate a decimal calculation using an ordered list of reverse Polish
> tokens. Use for precise arithmetic and square roots. Operands precede the
> operator. For division, supply the numerator first. Returns one real value
> as a string. Each call starts with an empty stack.

### Proposed personality tools

Select the [personality](CALCULATOR_PERSONALITIES.md) by tool name on
each call over stdio, Unix sockets and HTTP. Each example returns 5.

| Tool | Arguments |
| --- | --- |
| `calculate_rpn` | `{"tokens":["3","3","*","4","4","*","+","sqrt"]}` |
| [`calculate_algebraic`](ALGEBRAIC_MODE.md#mcp-servers) | `{"expression":"sqrt(3^2+4^2)"}` |
| [`calculate_functional`](FUNCTIONAL_MODE.md#mcp-servers) | `{"expression":"Sqrt[3^2+4^2]"}` |

Rename `calculate` to `calculate_rpn` in a breaking release. Preserve the
token schema, handler, validation, results, metadata, errors and limits.
Remove the old name from discovery and dispatch in the same release.
Keep typed tools and `list_operations` available.

Document the rename in the release notes and migration guide. Clients
that cache discovery should refresh `tools/list`. Update hardcoded calls
to use `calculate_rpn` with the same arguments.

Each call starts empty and returns one real result. Expression tools
accept a bounded `expression` and the existing `significantDigits` option.
Reject unknown fields. Require explicit `angleUnit` for trigonometry.
RPN and ALG accept `deg`, `rad` or `grad`. FUN accepts only `rad`.
Return the same structured and text results as equivalent RPN calls.

Compile expressions into the existing restricted RPN evaluator under the
[proposed safeguards](MCP-THREAT-MODEL.md#personality-tools). Expose each
tool only when implemented. Test discovery and calls on every transport,
including rejection of `calculate` as an unknown tool, equivalent results across
grammars, malformed inputs, limits and interleaved independent clients.
Update the manual, schemas and harness with each addition. Earlier
inventories, pilot comparisons and transcripts below retain their original
tool names.

### RPN for agents

**Decision.** Keep RPN as the canonical calculation language. Make operand
order, stack effects and domains easy for agents to discover. The proposed
expression tools add input grammars while retaining RPN operations and
the existing token array contract for RPN clients.

The [public tool contract](../manual/mcp.md#public-tool-contract) covers
all 12 local tools and both protocol revisions.
Version breaking changes and document migration. This policy
applies only to MCP tools. Preserve negotiated protocol behavior and the
desktop, CLI, TUI and Story interfaces.

The [Phase 4 comparison](MCP-MATH.md#40b-agent-interface) selected token arrays.

| Encoding | Example arguments |
| --- | --- |
| Token array (implemented) | `{"tokens":["8","2","/"]}` |
| Compact string (experiment only) | `{"rpn":"8 2 /"}` |

Both represent 8 divided by 2. The server accepts only token arrays.
Never interpret a token as a terminal command or program.

Use read-only `list_operations` searches to find canonical tokens by task.
For example, a search for “compound interest” returns `^`
with the order `y x ^`, an example and exponent limits. Search
terms grant no execution rights. Require an explicit angle unit for
trigonometry, independent of calculator settings. For stack underflow, report
the failing token index and required and available stack depths so an
agent can correct the request without disclosing operands.

### First tool

The following contract describes the Phase 3 prototype. Only the token
array is available today.

Example `calculate_rpn` arguments and returned `structuredContent`, omitting the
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
1024 tokens, 66 characters per token, 64 digits per literal, depth 100, one
final real and a 2 s response deadline. Preserve the engine's magnitude
checks. Bound request bytes, queued work, simultaneous clients and response
size separately. Check cancellation between operations and bound individual
operation costs.

Use `Calculation::fullText()` for canonical `value`. The existing
`Calculation::display()` returns a default preview. Use
`Calculation::display(significantDigits)` with `Decimal::display` in Automatic mode, without grouping
or decimal separator substitution. Default to 10 significant digits. Apply
`significantDigits` only to `display`. Round the stored decimal once, with
ties away from zero. Trim unnecessary fractional zeros, use a point and
render zero as `0`. For nonzero results use scientific notation when the
rounded base-10 exponent is below −4 or at least the requested precision.

For `{"tokens":["1","8","/"],"significantDigits":2}` return

```json
{"ok":true,"result":{"type":"real","value":"0.125","display":"0.13"},"storageDigits":64}
```

[Decimal storage](../../src/decimal.cpp) currently uses 64
significant digits. Working precision and display precision do not guarantee
that many correct digits in an ill-conditioned calculation. Do not round-trip
through binary JSON numbers. For future typed values retain exact fractions,
dimensions, matrix shape and word type separately from display strings.

Reject malformed protocol messages at the protocol layer. For a valid call
that fails, set `isError`, return a stable calculator error code, a short safe
message and a zero-based token index when known. For example, `["8","0","/"]`
fails at index 2. Never return a partial result as success. `Calculation::errorIndex()` records the original position during validation
and execution and returns −1 for whole-request failures. For `["8","2","/","0","/"]` the failure is at index 4.
Omit the index for whole-request errors. Never echo raw tokens, exception
text or backend diagnostics.

The prototype uses this public error vocabulary for `calculate`. Keep it
independent of internal enum values and include both success and failure
shapes in schema tests.

| Code | Condition |
| --- | --- |
| `INVALID_ARGUMENT` | Missing, mistyped or unknown tool field |
| `INVALID_TOKEN` | Unsupported operation or malformed literal |
| `TOKEN_LIMIT` | Too many tokens |
| `STACK_UNDERFLOW` | Missing operand |
| `STACK_LIMIT` | Excessive intermediate depth |
| `RESULT_COUNT` | Final stack has other than one result |
| `DIVISION_BY_ZERO` | Zero denominator |
| `DOMAIN_ERROR` | Operand outside the mathematical domain |
| `MAGNITUDE_LIMIT` | Intermediate magnitude outside policy |
| `UNSUPPORTED_PRECISION` | Requested precision outside the supported range |
| `TIMEOUT` | Deadline exceeded |
| `CANCELLED` | Work cancelled, when a reply is still permitted |

```json
{"ok":false,"error":{"code":"DIVISION_BY_ZERO","tokenIndex":2,"message":"Division by zero."}}
```

Test timeout, cancellation and disconnect separately. Check the next valid
call after every refusal.

### Additional tools

The first five entries are available in Phase 4. The remaining entries
require separate reviews for state or program access.

| Tool | Contract |
| --- | --- |
| `list_operations` | Return only enabled operations, their operand and result types, examples and limits. Discovery grants no execution rights. |
| `calculate_quantity` | Convert explicit quantities and multiply speed by time. |
| `calculate_exact` | Return reduced rational components as strings. |
| `calculate_vector` | Return a norm or dot product. |
| `calculate_matrix` | Return a product, 2×2 determinant or symmetric 2×2 spectrum. |
| `open_calculator`, `close_calculator` | Allocate or release a private calculator. Return a handle and initial revision on open. |
| `get_display`, `get_stack` | Return formatted rows and modes or typed stored values, bottom to top with X last. Report entry separately. |
| `run_steps` | Apply one bounded sequence of reviewed stack operations. Optionally return an indexed, size-limited trace. |
| `press_keys` | Interpret reviewed physical key IDs through [keypad.cpp](../../src/keypad.cpp). Check the resolved action after every shift. |
| `set_base`, `set_angle` | Set BIN/OCT/DEC/HEX or DEG/RAD/GRAD explicitly. Keep `calculate_rpn` independent of these settings. |
| `get_memory`, `undo` | Inspect only this calculator's registers, or reverse its latest successful transaction. |
| `trace_program` | Optionally inspect a validated, bounded in-memory subset. No general script runner. |

The scalar tool returns one real result. The [typed tools](../../src/mcp/typed.cpp)
have separate input and result schemas. Discovery reports the storage
limit for decimal results. If an agent requests more precision than supported,
return a capability error before evaluation.

## Console and privacy

Show start, connection, discovery, call start, completion, rejection,
cancellation, disconnect and shutdown events. Include server-assigned IDs,
known tool names, counts, duration, status and stable error codes. Count
rejected and cancelled calls separately. Offer the same event fields as
JSON lines on stderr for the harness. Keep logs ephemeral by default.

Default logs omit raw requests, prompts, operands, stack values, results,
free-form errors, paths, credentials, client IDs and client labels. Even
escaped labels can disclose secrets or suggest an unverified identity. Map unknown
tools to a fixed label. Rate-limit repeated messages and summarize dropped
events. A result belongs on the requesting client's channel. An agent host
may send that result to a remote model. Explain this when configuring access.
A server log proves a client called a tool, not who prompted it or why.

Cap each event at 1 KiB and the logging queue at 256 events. Use fixed
status and error enumerations. Drop excess events with a later summary.
Blocked stderr must never block request handling, cancellation or shutdown.
Filter Qt diagnostics and test redaction during malformed requests,
exceptions and startup failures.

Use `--trace` only on a dedicated local development instance with synthetic
data. It requires terminal stderr and ephemeral credentials, conflicts with
`--json` and `--token-file`, and warns at startup. Requests cannot enable it.
Only a successful calculation emits validated RPN and its stored decimal
result. Long token sequences are abbreviated at token boundaries. Failed
calls report a fixed error code without inputs. Never include headers,
secrets, raw bodies or private handles. Keep tracing disabled in any future
gateway mode.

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

Stateless `calculate_rpn` always starts empty. Later, `open_calculator` allocates
private in-memory state and returns an opaque, unguessable handle to a
trusted host component. Keep secret handles outside model context. Resolve
model-visible references within the caller’s grant. Require isolated
instances or distinct grants for mutually distrustful clients. Bind it to
the authenticated caller and grant. On local instances sharing one token,
the handle is an additional secret. Require both on every stateful call.
Never infer ownership from a TCP connection, source IP, client label or
JSON-RPC ID. HTTP requests can use different connections. Expire calculators
on explicit close, inactivity, revocation or shutdown. Closing a stdio child
also drops all its state. In Unix mode, bind handles to the verified peer
and connection and discard them on disconnect.

1. Bound open calculators, history, response caches and total memory per
   identity and globally. Set inactivity and retry windows before Phase 7.
   Refresh inactivity only on successful authenticated operations, including
   reads. Keep handles out of diagnostics, traces and model-visible errors.
2. Give open requests caller-scoped operation IDs. Retry an open within
   its retention window by returning the same live handle. Never reopen a
   closed or expired calculator. Require a handle, expected revision and
   operation ID for later writes, including close.
3. Authenticate and check ownership and grant validity before any replay.
   Serialize writes per calculator. Check the operation ID and argument
   fingerprint **before** rejecting a stale revision. Return a matching
   cached outcome, coalesce identical in-flight requests and reject changed
   arguments. Reject stale revisions for new operations.
4. Stage the complete sequence on a private copy. Capture the starting revision
   before work begins. Preserve the full `Backend::Value`, entry, pending modes,
   LAST X, registers and both history branches. A persisted session is not a
   rollback mechanism.
5. On the owning thread recheck cancellation, expiry, ownership and revision
   immediately before commit. Serialize close with commit. Cancellation or
   closure before commit discards the attempt. A lost reply after commit
   leaves the committed outcome available for replay. Apply one undo step
   per successful change. Reads and no-ops leave history alone.
6. Publish the revision and replay record atomically. Bound retention by time,
   count and bytes. Retain caller-scoped close receipts without calculator
   contents. Define expiring operation IDs and reject expired retries.
   Reserve capacity before execution so live records cannot be evicted early.
   After an uncertain result inspect the revision before submitting new work.
   An HTTP reconnect may reuse a valid handle.

[Restricted::Target](../../src/restricted.h) supports one reviewed result
against an unchanged backend. It does not implement arbitrary stack transactions.
Add a dedicated engine API for those operations. Compare both history branches
after a failed sequence and after the next undo and redo.

## Phased delivery

Use the [verification matrix](MCP-THREAT-MODEL.md#verification-matrix)
at each milestone and record [release decisions](MCP-THREAT-MODEL.md#review-and-release-decisions)
before enabling the affected capability. Each milestone is a proposed,
separately testable commit. **Phase 3 provides a working local prototype.**
Complete Phase 4 and the Phase 4.5 resource review before Phase 5 network
deployment. Phase 4.6 targets the local v0.9.0 release independently of Phase 5.
Phase 6 can exercise local tools after Phase 3. Remote trials
require Phase 5. The optional stateful and
program tools do not block the stateless service.

The milestones below follow the HTTP-first plan. For a stdio-only or
Unix-only first build, bring the transport work in 3E or 3F forward to
Phase 1. Substitute the selected transport's access and lifecycle checks
for the HTTP checks in Phases 1–3. Leave unimplemented paths unchecked.
The Unix adapter uses stdio framing without requiring a second server
transport to be enabled.

### Phase 1 — TCP listener and operator console

- [x] **0** Reviewed the [local threat model](MCP-THREAT-MODEL.md),
  budgets, authentication assumptions and protocol contracts. Selected
  simdjson On-Demand and [tested nested duplicates](../../tests/mcp_parser.cpp).
  Transport enforcement and release risk decisions remain open.
  Use commit prefix `MCP.1.0`, then `MCP.1.1A`, `MCP.1.1B` and so on.
- [x] **1A** Add an optional headless CMake target with selectable transports.
  Reject empty transport selection when building the server. Test missing,
  repeated, mixed, unsupported and mismatched selectors including piped stdin.
  Verify failure creates no listener, token or protocol output. Preserve
  existing builds on both architectures.
- [x] **1B** Build a disposable HTTP probe and minimal automated test client.
  Verify [admission limits](#http-admission-and-resource-limits) before
  choosing the library. Measure memory, deadlines and responsiveness with
  incomplete, oversized and stalled requests on x86-64 and ARM64.
- [x] **1C** Implement loopback binding, port selection, ephemeral credentials
  and orderly shutdown. Test collisions, unsafe storage and crash recovery.
  Keep dispatch disabled until authentication is enforced.
- [x] **1D** Add persistent files. Test ownership, mode, path replacement,
  malformed files, restart continuity, rotation and rejection of old secrets
  once 1E lands. Check normal and error output for leaks.
- [x] **1E** Enforce HTTP validation and authentication in the specified order.
  Test invalid credentials, Host, Origin, methods, media types, framing,
  timeouts and rejection before dispatch with the Phase 1 client.
- [x] **1F** Add human and JSON events, counters and redaction tests. Verify
  blocked stderr, a busy and idle client together and clean shutdown.

**Exit check passed.** A local probe reaches the authenticated endpoint without a
certificate. Requests without a valid token cannot enter the dispatcher.
No LAN listener, GUI or model provider is required.

### Phase 2 — MCP and stateless arithmetic

- [x] **2A** Implement discovery, listing, version checks and JSON-RPC errors.
  Automate the [protocol matrix](#protocol-acceptance-matrix) as each path
  becomes available. Cover duplicate fields and conflicting metadata.
- [x] **2B** Add evaluator positions and precision-aware decimal formatting.
  Check repeated tokens, rounding and unchanged Story behavior. Run engine
  regressions and coverage before exposing the tool.
- [x] **2C** Expose only `calculate` through the MCP profile. Test schemas,
  error codes, triangle, subtraction, division, square root and refusals.
- [x] **2D** Verify bounded parallel execution, deadlines, cancellation and
  recovery across independent clients. Complete the protocol matrix.
- [x] **2E** With approval, check real Codex connection, discovery and listing
  early. Record the negotiated revision and scope any legacy initialization
  work. Keep pending if unavailable. Full acceptance remains in 3D.
- [x] **2F** Add local development `--trace`. Test canary redaction in normal
  logs, credential exclusion in traces and refusal of remote activation.

**Exit check passed.** An authenticated HTTP client discovers the tool, obtains 5,
receives a structured division error and successfully calculates again.

### Phase 3 — Connecting harness and local release

- [x] **3A** Build `bin/mcp-test` with offline `--list`, `--case`, `--group`
  and explicit attach or spawn modes. Verify that only a harness-launched
  child defaults to stdio. Test unsupported defaults and explicit overrides.
  Support both local HTTP token policies. Never stop an operator's server.
  In CI explicitly select HTTP for a disposable loopback listener with
  isolated runtime, config, cache and state directories.
- [x] **3B** Verify authentication, proxy bypass, redirect refusal, discovery, malformed requests,
  concurrent clients, disconnects, retries, log redaction and restart. Report
  per-case status, latency and totals with nonzero exit on failure.
- [x] **3C** Compare answers with independent numerical references. Use CLI
  parity only as an integration check. Score expected refusals separately.
  Cover cancellation of nearly equal values, small nonzero results,
  intermediate rounding, powers of ten, magnitude boundaries, negative
  zero, repeated roots, recurring decimals and positive and negative ties.
- [x] **3D** Pass the [Codex checks](#codex-phase-3) over HTTP. Publish setup instructions,
  supported revisions and headless installation checks on x86-64 and ARM64.
  Keep the existing Arch packages usable without the optional server.
- [x] **3E (recommended, optional)** Add stdio for hosts that need it. Verify schema and
  result parity, clean stdout, cancellation and child-process cleanup.
- [x] **3F (optional)** Add the Unix listener and stdio adapter. Test direct
  harness and Codex access, malformed frames, wrong peers, unsafe paths,
  duplicate names, reconnects and socket cleanup without opening a TCP port.

**Phase 3 exit check passed.** HTTP, stdio and Unix sockets passed the
shared harness cases and the [Codex checks](#codex-phase-3). The
[setup guide](../manual/mcp.md) includes the HTTP and Unix two-terminal
walkthroughs. Stdio and Unix sockets remain optional at build time. Offline CI needs no model
or external network.

### Phase 4.0 — Preparation

See the [math review and evidence](MCP-MATH.md) for the preparation decisions.

- [x] **4.0A** Inventory engine operations, existing restrictions, type
  support and reusable tests. Identify gaps without extending permissions.
- [x] **4.0B** Draft discovery, tool boundaries, typed results, angle units
  and recovery errors. Compare the [RPN encodings](#rpn-for-agents) with
  identical arithmetic, operand-order, malformed-input and limit cases.
  Require equivalent results, refusals and error positions. Compare schema
  and request size, token cost with a named tokenizer, and validation
  complexity. Record the choice and evidence. Offline fixtures cannot
  establish agent success rates. Live comparisons require separate opt-in.
- [x] **4.0C** Update the threat model for parsing, permissions, typed
  values and resource exhaustion. Reopen [T003](MCP-THREAT-MODEL.md#phase-4-review)
  before expanding the accepted HTTP scope.
- [x] **4.0D** Define operation approval criteria and per-operation limits
  on inputs, intermediate work and output. Bound expensive native calls
  before execution because a cooperative deadline cannot interrupt them.
- [x] **4.0E** Establish independent reference cases, refusal and recovery
  tests, and workload baselines on x86-64 and ARM64. Retain the 64-digit
  storage limit through 4F. Evaluate higher precision separately in 4G.
- [x] **4.0F** Review the evidence and freeze the initial 4A allowlist in
  an independent fixture. Record deferred operations and unresolved risks.

**Exit check passed.** The [math review](MCP-MATH.md) records the interface,
independent approval fixture and budgets.

### Phase 4 — Reviewed mathematics

- [x] **4A** Add searchable operation descriptions, constants and bounded scalar functions
  individually, including powers, logs and trigonometry with explicit angle units.
  Test the mortgage case and reject unsafe exponents before MPFR.
- [x] **4B** Add explicit quantities and conversions. Test both unit cases,
  incompatible units and absolute versus relative temperatures.
- [x] **4C** Add exact fractions. Bound numerator and denominator sizes and
  verify the reduced fraction independently.
- [x] **4D** Add typed vectors with length, work and output bounds.
- [x] **4E** Add typed matrices with shape checks, per-operation workload
  and output limits and independent numerical references.
- [x] **4F** Review eigenvalues separately. Bound dimensions and iteration
  costs. Test convergence failures and independently verify unordered results.
- [x] **4G** Evaluate a separate higher-precision contract with independent
  rounding and cancellation tests. Keep current limits unless accuracy and
  resource bounds can be demonstrated.

**Exit check passed.** The [math suite](../../tests/mcp_math.py) checks
each advertised example, arity boundary, refusal and recovery. Story and MCP
permissions remain independent. See the [precision decision](MCP-MATH.md#4g-precision-decision)
for the retained 64-digit limit and the [manual](../manual/mcp.md) for
supported shapes and unit rules.

### Phase 4.5 — Mathematical capability and resource expansion

Use the [benchmark targets](MCP-MATH.md#phase-45-benchmark-targets) to
investigate how much more of the scientific calculator agents can use.
See the [current limits](../manual/mcp.md) and the [measured decisions](MCP-MATH.md#45c--admission).

- [x] **4.5A** Compare the full engine catalog with MCP discovery and
  execution. Record missing operations, current restrictions, reasons
  and reconsideration criteria. Prioritize useful agent tasks.
- [x] **4.5B** Benchmark scaling, memory use and numerical stability.
  Measure individual native calls and complete requests on x86-64 and
  ARM64. Label emulated results separately.
- [x] **4.5C** Design operation-specific budgets. Estimate work before
  dispatch, charge cumulative RPN work and recheck computed operands.
  Account for concurrency, queue time and serialized output.
- [x] **4.5D** Compare cooperative cancellation with isolated worker
  processes for expensive calls. Verify hard time and memory enforcement,
  cleanup and recovery before relying on isolation.
- [x] **4.5E** Expand reviewed scientific functions and units. Include
  inverse and hyperbolic functions, factorials, permutations, combinations,
  complex arithmetic, statistics and probability distributions in the
  review. Publish canonical RPN examples, domains and refusal cases.
- [x] **4.5F** Expand vector and matrix operations within measured budgets.
  Review inverses, linear systems and decompositions individually. Evaluate
  general real eigenvalues before complex spectra. Check conditioning,
  convergence and residuals against independent references.
- [x] **4.5G** Investigate configurable precision using the
  [4G findings](MCP-MATH.md#4g-precision-decision). Specify intermediate
  rounding, accuracy guarantees and precision-dependent work and memory
  costs. Keep display precision independent of stored precision.
- [x] **4.5H** Run adversarial resource, cancellation and recovery tests.
  Update the [threat model](MCP-THREAT-MODEL.md#phase-45-resource-review)
  and record supported limits, remaining risks and deferred capabilities.
- [x] **4.5I** [Reassess admission on native hardware](MCP-MATH.md#45i--native-performance-review).
  Check mixed-scale elimination, complete replies and unrelated resource
  limits before Phase 5.

**Exit check.** Every investigated target has a measured decision or a
documented reason for deferral and a condition for reconsideration.
Every enabled operation has independent accuracy, boundary, refusal and
recovery tests. Verify that unrelated clients can still make progress
under load. Complete the resource review before network deployment.

### Phase 4.6 — Default build and packaging

Target v0.9.0 for shipping `omarpn-mcp` in the main `omarpn` package on
both Arch architectures. Installation leaves activation to the user or
an explicitly configured agent. This supersedes the Phase 3 packaging
choice. Remote deployment and ChatGPT acceptance remain in Phase 5.

- [x] **4.6A** Finalize the public contracts for seven stateless math tools
  and read-only discovery. Document supported protocol revisions, schemas,
  errors and compatibility expectations. Record the [local release review](MCP-THREAT-MODEL.md#review-and-release-decisions)
  including T003 and the trusted-loopback restriction.
- [x] **4.6B** Default `OMARPN_BUILD_MCP` to ON on Linux. Preserve the
  explicit OFF build, independent transport switches and headless builds.
  Include stdio, private Unix sockets and loopback HTTP by default. Require
  explicit transport selection at launch.
- [x] **4.6C** Update the [Arch package](../../packaging/PKGBUILD.in) and
  build environments for llhttp, libsodium and simdjson. Install
  `/usr/bin/omarpn-mcp` alongside the existing frontends. Exclude test
  probes and benchmarks. Add no service, autostart or agent registration.
- [x] **4.6D** Include MCP in regular CI. On native x86_64 and aarch64
  runners, install the actual package in a clean environment, verify
  dependencies and run discovery, calculation, refusal, recovery and
  shutdown checks on all three transports. Check that installation and
  normal calculator launches leave MCP inactive and agent settings intact.
- [x] **4.6E** Update the README, [setup guide](../manual/mcp.md),
  contributor instructions, roadmap and [release checklist](../development/releasing.md).
  Verify the packaged agent setup examples, starting with stdio. Explain
  how to start and stop shared listeners and when to trust loopback HTTP.

**Exit check.** Both native packages pass installed-binary checks. The
local release decision is recorded, the opt-out build passes and users
can connect an agent without building from source or enabling a service.

- [x] [v0.9.0 native package results](../development/releases/v0.9.0.md#native-packages)
  cover x86_64 and aarch64 installations, all three transports and explicit activation.

### Phase 4.7 — Container distribution

After native packaging, distribute a public, headless OCI image at
`ghcr.io/echothreellc/omarpn-mcp`. Use GitHub Container Registry as the
sole initial registry. Run one disposable stdio calculator per agent.
Network-facing containers require the Phase 5 deployment review.

- [x] **4.7A** Review base images, runtime dependencies, licenses and the
  [container trust boundary](MCP-THREAT-MODEL.md#phase-47-container-review).
  Pin build inputs and define how to refresh them for security fixes.
- [x] **4.7B** Build a minimal multi-stage image from the same source
  revision as the Arch packages. Enable only the stdio transport. Use
  `omarpn-mcp` as the entrypoint and `--stdio` as the default argument.
  Exclude build tools, test probes, desktop assets and credentials.
- [x] **4.7C** Run as a non-root user. Verify a read-only root filesystem,
  disabled networking, no host mounts, dropped capabilities and no privilege
  escalation. Exercise configurable CPU, memory and process limits. Check
  termination, cleanup and recovery after resource exhaustion.
- [x] **4.7D** Configure tests of the final images on native `linux/amd64` and
  `linux/arm64` runners with Docker and Podman. Verify discovery, math,
  refusals, cancellation, EOF cleanup and clean protocol output. Scan each
  image for vulnerabilities and produce a software bill of materials (SBOM).
- [x] **4.7E** Extend the release workflow to publish one signed multi-platform
  index with provenance and SBOMs after both images pass. Preserve exact
  version tags such as `0.9.0`. Advance `0.9` and `latest` only for eligible
  stable releases. Keep any future `dev` tag separate. Document anonymous
  pulls, digest pinning, verification and tested agent configurations for
  both runtimes in the [manual](../manual/mcp.md).

**Exit check.** From clean clients, pull the public image without registry
credentials on both architectures. Verify the signed digest and source
revision, then run an offline calculation through each documented agent
configuration. Confirm the container exits and is removed on disconnect.

- [x] [v0.9.0 container results](../development/releases/v0.9.0.md#container)
  include native Docker and Podman jobs, the signed index and successful
  anonymous verification on both architectures.

### Phase 4.8 — MCP interface evaluation

Before Phase 5, decide whether one typed RPN calculator improves agent
performance enough to justify changing the interface. Compare **A**, the
seven Phase 4.7 calculation tools plus `list_operations`, with **B**, a
unified `calculate` plus `list_operations`. Keep A as the default during
evaluation. Use the same engine, precision, operation set and budgets.

- [x] **4.8A** Freeze a [reusable offline corpus](../development/mcp-pilot.md), independent answers,
  tolerances, expected refusals and scoring rules before seeing model
  results. Select 20 synthetic pilot prompts covering three scalar cases,
  two each for exact fractions, quantities, complex numbers, vectors,
  matrices and statistics, three mixed-domain tasks, one refusal and one
  control requiring no calculator. Score capabilities unique to B separately.
- [x] **4.8B** Prototype B behind an explicit development option. Specify
  typed literals, ambiguity handling, operand order, result types, exactness
  and permitted conversions. Preserve RPN and read-only discovery.
- [x] **4.8C** Verify numerical parity, lifecycle and refusal behavior
  offline. Review type confusion, intermediate growth and cumulative work
  limits across domains. Keep arbitrary programs, state and filesystem
  access unavailable. Remeasure both actual schemas before live trials.
- [x] **4.8D** Extend the evaluation harness to run paired prompts in fresh
  contexts with identical instructions and randomized interface order.
  Record model, host, protocol, revisions and settings. Score verified
  answers, first-attempt success, valid arguments, tool selection, precision,
  appropriate refusals, recovery, latency, retries and unnecessary calls.
  Track discovery, input and output tokens, cache usage and cost separately.
- [x] **4.8E** With explicit approval, run one model on 20 prompts with
  both interfaces. Review after 40 trials. Stop for a fundamental failure
  or exhausted budget. Otherwise repeat once for **80 trials maximum**.
  Set model-request and spending limits before starting, including retries
  and follow-ups. A trial can require multiple requests. Keep live runs
  outside CI. No larger evaluation is required for this decision.
- [x] **4.8F** Report paired outcomes, failure examples, costs and
  uncertainty. Require safety and mathematical parity. Recommend B only
  if comparable task success comes with a clear practical benefit. Retain
  A if evidence is inconclusive. A single model cannot establish performance
  across model families. Further trials belong to optional Phase 6.

**Exit check.** Record the decision and evidence, including any skipped
trials. A recommendation alone does not change the published contract.
Any replacement needs a separate decision on the Phase 5 compatibility
criterion before changing the eight-tool baseline.

**Decision.** Retain the eight-tool interface after the
[Granite pilot](../development/mcp-pilot.md#phase-48f-decision) and
[Codex replication](../development/mcp-pilot.md#decision-after-codex-replication).
Codex verified 40/40 sessions per interface. The unified version used
more input tokens and one extra discovery call. B remains a development-only stdio
prototype. The Phase 5 compatibility requirement stands.

#### Offline schema measurements

Measured at `361d047` using tiktoken 0.14.0 and `o200k_base`. Both supported
stdio protocol revisions returned identical tool definitions. Counts cover
compact UTF-8 JSON arrays with sorted keys, excluding JSON-RPC framing.
The input projection retains names, descriptions and input schemas. The
full array also includes annotations and declared output schemas.

| Interface | Input bytes | Input tokens | Full bytes | Full tokens |
| --- | ---: | ---: | ---: | ---: |
| A, eight live tool definitions | 5,277 | 1,501 | 10,366 | 2,781 |
| B, illustrative typed union | 3,928 | 1,140 | 8,591 | 2,318 |
| Control, two tools with unmerged input alternatives | 4,935 | 1,440 | 9,598 | 2,618 |

The typed draft shares operator names and array shapes, wraps exact literals
and retains domain descriptions. It saves 361 input tokens (24.1%) versus
61 (4.1%) for consolidation alone. Both alternatives are sizing examples
without executable validation. Actual client formatting, deferred tool
loading and caching affect billed usage. An unfiltered `list_operations`
call adds 4,577 tokens for structured content or 9,744 for the full result
including text. These are alternative counts of the same response.

Reproduce with [the offline measurement script](../../tests/mcp_schema_cost.py)
and a cached vocabulary. The script defaults to `build/encodings` or uses
`TIKTOKEN_CACHE_DIR`. It requires no provider credentials.

```sh
python3 -B tests/mcp_schema_cost.py build/omarpn-mcp
```

### Phase 4.9 — Complex arrays

The [interface comparison](MCP-MATH.md#49g-interface-decision) selected
two additional tools. The original eight contracts remain unchanged.
See [qualification and budgets](MCP-MATH.md#phase-49-delivery) and
[complex array examples](../manual/mcp.md#complex-arrays). The offline
unified pilot wraps complex arrays by domain to keep an all-real operand
unambiguous. The Phase 4.8 measurements above describe the earlier builds.

### Phase 5 — Authenticated network deployment

**Required acceptance criterion — Phase 4.7 backward compatibility**

- [ ] Before 5A, capture the Phase 4.7 tool schemas, protocol fixtures,
  Codex configurations and representative saved sessions. Run automated
  regression tests against that baseline for every Phase 5 release.
- [ ] Verify desktop, CLI and TUI behavior, including existing RPN programs,
  saved session restoration and CLI machine output. Upgrades must require
  no configuration changes or manual migration.
- [ ] Exercise native stdio, private Unix sockets and trusted loopback HTTP
  with the existing launch commands, credentials and Codex entries. Verify
  discovery of every tool in the recorded baseline, schema compatibility, calculation results,
  refusals, recovery and shutdown on both supported protocol revisions.
- [ ] Run the isolated stdio profile under Docker and Podman with networking
  disabled. Repeat the local and isolated checks with the service disabled
  and with a separately configured service running. Neither profile may
  require a gateway, OAuth, remote quotas or new network access. Installation
  must leave remote access disabled and agent settings unchanged.

- [ ] **5A** Complete the [deployment review](#lan-and-remote-access) before
  enabling remote access. Configure a trusted HTTPS gateway with a dedicated
  loopback backend. Test TLS verification, direct access rejection and disabled trace.
- [ ] **5B** Implement MCP resource metadata, authorization challenges and
  scoped client grants using an existing OAuth provider. Test invalid audience,
  expiry, revocation, missing scope and caller identity isolation.
- [ ] **5C** Add per-caller quotas, global backpressure and gateway timeouts.
  Confirm one slow client cannot starve others. Verify proxy logs redact secrets.
- [ ] **5D** Connect a second machine over a private LAN. Document credential
  rotation, emergency shutdown and rollback. Review remote exposure separately
  before permitting clients outside the trusted network.
- [ ] **5E** Pass the [ChatGPT checks](#chatgpt-phase-5) via an approved
  deployment. Verify discovery, actual tool use, recovery and revocation.
- [ ] **5F** Define an opt-in service container configuration. Complete the
  [service deployment review](MCP-THREAT-MODEL.md#phase-5-service-deployment-review)
  before enabling connectivity. Keep the Phase 4.7 image stdio-only.
  Expose only the HTTPS gateway. Verify private, authenticated gateway
  access to the calculator and reject direct host and peer connections.
- [ ] **5G** Provide tested Docker Compose and Podman examples for the
  gateway and calculator. Pin image digests, supply secrets at runtime,
  publish no calculator ports and verify isolation from unrelated workloads.
- [ ] **5H** Add private liveness and readiness checks, graceful shutdown,
  bounded restart policies and configurable CPU, memory and process limits.
  Test draining in-flight requests, startup failures and recovery after
  resource exhaustion. Keep credentials and calculation data out of probes.
- [ ] **5I** Load-test concurrent clients on one and multiple stateless
  replicas. Measure throughput, tail latency, memory and recovery during
  overload and replica loss. Verify that quotas, revocation and caller
  isolation hold across replicas and unrelated clients make progress.
- [ ] **5J** Document self-hosted AI platform setup and operations. Explain
  when to use each of the [three deployment profiles](#deployment-profiles).
  Verify deployment from a clean host, agent registration, an
  authorized calculation, credential rotation, revocation and rollback.

**Exit check.** All Phase 4.7 compatibility checks pass.
An authorized remote harness can run the arithmetic suite via
HTTPS. Revoking it leaves another client working. Neither can bypass the gateway.
Both documented container deployments pass the same access checks and
recover from a backend restart. The isolated stdio image remains usable
with networking disabled.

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
  Define quotas, retry windows and expiry. Test concurrent opens, duplicate
  IDs, capacity exhaustion, expiry, close races and two independent agents.
- [ ] **7B** Add transactional `run_steps`, stack inspection, trace and undo.
  Verify the PICK example, operand order, LAST X, stale writes and lost replies.
  Exercise replay before revision checks, concurrent retries, cancellation
  on both sides of commit and attempts after cache expiry.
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
