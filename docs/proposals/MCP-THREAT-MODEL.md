# OmaRPN MCP threat model

**Local contract reviewed · Native release jobs pending**
Companion to the [server proposal](MCP.md). Covers the local stateless
release through Phase 4.6. Later features have entry conditions below. The local
listener and stateless arithmetic have regression tests. See the
[package evidence](#phase-46-local-release-review) before release.
[T003](#t003-local-http-server-identity) has a scoped acceptance extended in the [Phase 4 review](#phase-4-review).

## Personality tools

Before exposing the [proposed tools](MCP.md#proposed-personality-tools),
verify that discovery lists `calculate_rpn` and omits `calculate`. Confirm
that calls using the removed name fail before reaching the evaluator and
a subsequent valid `calculate_rpn` call succeeds.
Bound expression bytes before parsing and enforce nesting, token and work
limits during compilation. Validate every generated operation and charge
all expanded work to the request. Reject unknown tools and unsupported
syntax without fallback. Never invoke terminal commands, resolve session
bindings or retain mode between requests. Test these boundaries on every
transport before extending the release review.

## Decisions before implementation

1. **Limit the local HTTP trust claim.** A bearer proves possession to the
   listener. It gives the host no assurance about who returned a result.
   Restrict this configuration to machines where local port owners are
   trusted. See the [T003 decision](#t003-local-http-server-identity).
2. **Remove client labels from default events.** A sanitized label can still
   contain a secret or misleading identity. Correlate calls with server IDs.
3. **Bind work to the originating request.** Two clients may choose the same
   JSON-RPC ID. Scope replies, deadlines and cancellation to a server-owned
   request record. Never let a late completion find a new recipient by ID.
4. **Bound the entire calculation lifecycle.** A cancelled worker still
   occupies capacity until it exits. Include validation, formatting, queued
   output and shutdown in resource tests.
5. **Keep future state out of a shared trust domain.** A handle visible to a
   model can be copied. Agents sharing a token share a principal. Require
   separate grants or isolated instances for mutually distrustful users.

## Scope, assets and actors

The security objective is one bounded calculation for the requesting
client, with no access to other clients, user sessions or host services.
Preserve the integrity of results and the operator's ability to stop the
server even when a credential holder misbehaves.

| Asset | Sensitivity | Permitted flow |
| --- | --- | --- |
| Local bearer, gateway credential, private handles | Secret | Credential owner and intended verifier only. Keep out of logs and model context. |
| Operands, results, traces, future stack and history | Private | Requesting client only, apart from explicit synthetic development traces |
| CLI and desktop sessions, provider keys, clipboard, files | Outside service authority | No access through tools, startup or recovery |
| Catalog, schemas, numeric semantics and response routing | Integrity critical | Reviewed build to client through a trusted endpoint |
| Event counts, timing, errors and readiness | Operator metadata | Bounded local stderr, subject to retention by the launcher |
| CPU, memory, descriptors, queue slots and console | Shared availability | Finite budgets and fair scheduling |

Assume a browser, unauthenticated local process, faulty harness, malicious
credential holder or agent following hostile external instructions can
supply arbitrary input. A legitimate client can also retry, disconnect or
stall. Later deployments add remote users, intermediaries and administrators
of the gateway and identity service.

Trust the OS, installed executable, approved dependencies and operator to
enforce local policy. A compromised account or administrator can read or
replace resources within its authority. Filesystem modes cannot isolate
programs under one UID. The server cannot control what an authorized host
sends to a model or prove that a user intended a calculation. Use synthetic
inputs for trials. Keep the server off machines outside these assumptions.

## Data flows and trust boundaries

```mermaid
flowchart LR
    Model["External model or content"] <-->|B1 plan and answer| Host["Agent host"]
    Host <-->|B2 loopback HTTP| Admission["Admission and authentication"]
    Harness["Harness"] <-->|B2| Admission
    Files["Private runtime or credential files"] -->|B3| Admission
    Files -->|B3| Harness
    Admission <-->|B4 bounded messages| Dispatch["MCP and tool validation"]
    Dispatch <-->|B5 request record| Worker["Isolated calculation"]
    Worker <-->|B6 bounded operands| Math["Decimal and MPFR"]
    Admission -->|B7 events| Console["Operator stderr"]
    Dispatch -->|B7 events| Console
```

B1 includes the return path. An agent can misinterpret an accurate result.
B2 includes unauthenticated bytes before routing. Optional stdio substitutes
a trusted launch and private pipes. Unix mode substitutes verified peers
and adds a socket path at B3. B4 separates protocol metadata from arguments.
B5 owns cancellation and result delivery. B6 crosses into native libraries.
B7 includes system logs, crash collection and any harness capturing stderr.

```mermaid
flowchart LR
    Remote["Remote host"] <-->|B8 TLS and grant| Gateway["Gateway or approved tunnel"]
    Gateway <-->|B9 dedicated authenticated route| Server["Calculator"]
    Server <-->|B10 owner and revision| State["Private state and replay records"]
    Server -->|B11 reviewed instructions| Trace["Bounded program trace"]
```

B8–B11 are future boundaries. Review each deployment route independently.
A tunnel must document where identity is established and which component
enforces policy. These diagrams grant no additional tools or connectivity.

## Threat register

Use the [OWASP threat modeling questions](https://owasp.org/www-community/Threat_Modeling)
and [STRIDE](https://learn.microsoft.com/en-us/azure/security/develop/threat-modeling-tool-threats).
S means spoofing, T tampering, R repudiation, I information disclosure,
D denial of service and E elevation of privilege. Each row identifies
the boundary, affected asset, required control and remaining exposure.
IDs use the prefix `MCP-` in issue and test references.

Ratings are design judgments before proposed controls. L/M/H mean low,
medium and high. Likelihood ranges from an exceptional prerequisite through
a plausible deployment mistake to routine untrusted input. Impact ranges
from one recoverable request through degraded service to secret disclosure,
cross-client access, silent result corruption or loss of the service.
High impact with at least medium likelihood, or high likelihood with medium
impact, rates High. Other material risks rate Medium. Reassess with evidence.

### Local release

All entries are **open**. The verification matrix assigns work and defines
what evidence would close each finding.

| ID | Boundary · STRIDE | Threat and affected asset | Likelihood / impact → risk | Control and residual exposure |
| --- | --- | --- | --- | --- |
| T001 | B5 · E | A service defect exposes the operator's account | M/H → High | Run without elevation, link core only and minimize inherited authority. Native process compromise still reaches OS-granted resources. |
| T002 | B1/B4 · E | A valid agent requests an unapproved action | H/H → High | Enforce the MCP allowlist on every request. A valid but unintended calculation can still run. |
| T003 | B2 · S/T/I | Wrong listener receives a bearer or substitutes a result | M/H → High | Restrict plain HTTP to trusted local port owners. Exact URLs and proxy bypass cannot authenticate a listener. |
| T004 | B2/B5 · D | Slow input, connections or output exhaust server capacity | H/H → High | Enforce admission and write budgets before buffering. Shared credentials still allow contention. |
| T005 | B3 · I | Inherited secrets or open descriptors expose unrelated services | M/H → High | Minimize launcher environment and inherited descriptors. Parent processes retain their own secrets. |
| T006 | B7 · I | Logs, traces or dumps retain calculations and tokens | M/H → High | Fixed fields, synthetic trace only and reviewed dump policy. Operator capture persists outside the process. |
| T007 | B5/B6 · T/I | Shared worker state or reused IDs misroute results | M/H → High | Isolate backend and request lifetime, verify library thread safety. Shared process faults remain possible. |
| T008 | B6 · D | A native operation exceeds the cooperative deadline | M/H → High | Bound each operation and measure worst cases. A timer cannot interrupt an active native call. |
| T009 | B1/B7 · S/R | Labels or reflected errors mislead the operator or model | H/M → High | Fixed descriptions, codes and server IDs. Events establish observed activity only. |
| T010 | B1/B5 · D | An authorized model repeatedly invokes tools | H/M → High | Bound concurrency and admission rate, budget live trials at the host. The server cannot cap provider charges. |
| T011 | B6 · T/E | A compromised dependency changes execution | L/H → Medium | Review provenance, versions and updates on both architectures. Unknown defects remain possible. |
| T012 | B2/B4 · T/E | Compatibility handling skips newer validation | M/H → High | Explicit revision dispatch with common security checks. Legacy semantics require separate review. |
| T013 | B4/B5 · E | Catalog changes accidentally expose Story or terminal operations | M/H → High | Freeze the approved set in independent tests. Each addition requires review. |
| T014 | B3 · S/I | Unsafe file lifecycle discloses or replaces credentials | M/H → High | Descriptor checks, private storage, exclusive creation and owned cleanup. Same-UID interference remains in scope of operator trust. |
| T015 | B4 · T | Ambiguous JSON or inconsistent metadata changes dispatch | H/H → High | Strict single parse, duplicate detection and schema checks. Client implementations may disagree on invalid input. |
| T016 | B1/B6 · T | Rounded or ill-conditioned results are treated as exact | H/M → High | Separate stored and displayed values and disclose limits. An agent can still select the wrong formula. |
| T017 | B7 · R/D | Dropped or blocked events obscure failures or stall shutdown | M/M → Medium | Bound queues and count drops. Local diagnostics cannot provide a complete audit trail. |
| T018 | B2 · S/E | Browser or unrelated client reaches a privileged route | M/H → High | Validate origin, authority, path and credential independently. Non-browser callers can omit Origin. |

### Conditional features

These findings are **deferred with the feature**. Reopen before enabling it.

| ID | Boundary · STRIDE | Threat | Likelihood / impact → risk | Control and residual exposure |
| --- | --- | --- | --- | --- |
| T019 | B2/B3 · S/I | Adapter connects to a wrong peer or leaks protocol data | M/H → High | Verify both peers or private child pipes. Trust the launching account. |
| T020 | B8/B9 · S/E | Gateway and backend disagree on caller or scope | M/H → High | Dedicated backend, verified context and direct-access denial. Gateway compromise remains privileged. |
| T021 | B8 · I/E | Expired or revoked grant retains access | M/H → High | Audience, expiry and revocation enforcement. Bound and publish cache delay. |
| T022 | B10 · I/E | A handle escapes through model context | M/H → High | Prefer host-held secrets and caller-scoped references. A shared principal cannot isolate hostile clients. |
| T023 | B10 · T/R | Retry, cancellation or close commits a write twice | M/H → High | Atomic revision and replay rules. After expiry the client may need reconciliation. |
| T024 | B10 · D | History and retry records exhaust memory | H/M → High | Reserve bounded capacity before writes. New operations may be refused. |
| T025 | B11 · E/D | Program input reaches general execution or unbounded work | M/H → High | Dedicated grammar and work budgets. Keep execution disabled if isolation is uncertain. |

## Verification matrix

Use disposable instances, isolated XDG roots, synthetic secrets and
loopback fixtures. Keep real hosts and provider calls opt-in. Record
the threat ID in test names or comments. A planned test is open until
there is a reproducible result for the relevant build and transport.

| Findings | Owner milestone | Evidence required |
| --- | --- | --- |
| T001, T005 | 1A, 3D | Inspect linked targets and launch environment. Check a clean launcher with dummy environment and descriptor canaries. Exercise startup and a calculation with personal directories unavailable. |
| T002, T013 | 2B–2C, each 4.x addition | Compare discovery and actual permissions to the [independent approval fixture](../../tests/mcp_approved.py). Reject aliases, quoted actions, units outside the quantity tool, profiles and provider or file actions. Verify a subsequent clean call. |
| T003 | 1C–1E, 3A–3D | With synthetic credentials check exact destination, proxy bypass, no redirects, busy port, restart and rotation. Record the operator trust assumption separately. These tests cannot establish server identity. |
| T004, T010 | 1B, 2D, 3B, 6B | Measure peak memory, descriptors, queue depth and healthy-client latency under bounded concurrent, stalled and sequential loads. Verify overload responses, rate recovery and shutdown. Enforce the live host call budget independently. |
| T006, T009, T017 | 1F, 2F, 3B | Place distinct canaries in labels, headers, IDs, invalid tokens and results. Capture all diagnostics on success, refusal and startup failure. Verify trace restrictions, bounded blocked stderr, drop counts and documented host dump settings. |
| T007 | 2D, 3B | Reuse an ID across clients with distinct results. Disconnect one, reuse a worker, cancel and reconnect. Verify exact ownership, one terminal outcome per request and no stale delivery. Compare parallel and serial results. |
| T008 | 2D, 3C, Phase 4 | Measure largest allowed intermediates, time spent inside each operation and cancellation latency on both architectures. Verify capacity is released only on worker exit. Restrict operations or isolate workers if bounds fail. |
| T011 | 1B, 3D, upgrades | Record build sources, package versions and relevant advisories. Retest supported Qt and arithmetic library configurations after updates. |
| T012, T015 | 1.0, 2A, 2E, 3B | Demonstrate nested duplicate rejection before object construction. Run the protocol matrix for each supported revision. Reject ambiguous version selection and malformed metadata before dispatch. |
| T014 | 1C–1D, 3A | Exercise insecure paths, replacement, interruption and stale files on both reader and writer. Verify unrelated files survive shutdown and old tokens fail after rotation. |
| T016 | 2B, 3C, 4G | Check independent references, ties, cancellation, magnitude limits and insufficient precision. Verify changing display digits preserves the stored value. |
| T018 | 1E, 3B | Test absent and invalid Origin, duplicate headers, wrong authority and path, missing credential and forged identity headers. Confirm zero unauthorized dispatches. |
| T019 | 3E–3F | Check child cleanup, clean stdout, wrong peer refusal, socket replacement and adapter disconnect. |
| T020, T021 | 5A–5E | Test direct access denial, caller separation, wrong audience, scope, expiry, credential stripping and measured revocation delay on each approved route. |
| T022–T024 | 7A–7C | Inspect model-visible context for handle leakage. Verify cross-grant denial, retry races, stale revisions, both history branches, expiry, capacity and close during commit. |
| T025 | 8A–8C | Check every instruction against an independent grammar fixture. Reject external effects, enforce work and trace limits and preserve the original calculator on all failures. |

## Parser feasibility

**MCP.1.0 decision for T015.** Select simdjson On-Demand for the optional
server. The [standalone probe](../../tests/mcp_parser.cpp) passed 25 of 25
fixtures on x86-64 with simdjson 5.2.0, both normally and with AddressSanitizer,
LeakSanitizer and UndefinedBehaviorSanitizer on the probe. Existing frontends
do not depend on simdjson. Reproduce from the repository root with a C++17
compiler and the simdjson development package installed.

```sh
mkdir -p build
g++ -std=c++17 -Wall -Wextra -Werror tests/mcp_parser.cpp \
  $(pkg-config --cflags --libs simdjson) -o build/mcp-parser
build/mcp-parser
```

The probe checks the byte budget before copying into a padded buffer.
It walks every accepted value, tracks decoded key views per object and
rejects duplicate names before inserting fields into an application object.
The views expire with the parser buffer. Copy validated fields into owned
storage before asynchronous dispatch. Never reparse the original bytes
with a second parser. Only publish a request after the whole walk succeeds.

Fixtures include nested and escape-equivalent keys, independent sibling
objects, malformed text, extra documents, exact integer ID 9007199254740993,
128-byte string IDs, 12 container levels, 16 KiB bodies and recovery on
the same parser. This checks JSON structure and ID representation only.
The [2A protocol suite](../../tests/mcp_protocol.py) exercises the production
parser over authenticated HTTP. It rejects empty envelopes, malformed UTF-8,
nested duplicate keys and conflicting mirrored fields, preserves integer
IDs and verifies recovery. The production path also runs on
emulated ARM64. Keep the standalone parser probe distinct from those tests. See the [1B probe measurements](MCP.md#http-admission-and-resource-limits)
for HTTP budgets.

**Decision on scope.** Proceed with isolated development under the local
trust assumptions. The parser review left T003 open for the release maintainer. No listener
or persistent client is authorized by the parser result.

## Phase 1 evidence

The [build and test instructions](../development/DEVELOPMENT.md#local-mcp-server)
run the following local checks. These cover listener controls only. The
cross-phase risks remain open for the remaining verification matrix rows.

| Tests | Evidence |
| --- | --- |
| [Options](../../tests/mcp_options.py) and [admission](../../tests/mcp_admission.py) | T004, T010. Explicit transport, idle and partial requests, overload, recovery, bounded framing and chunked bodies |
| [Lifecycle](../../tests/mcp_lifecycle.py) | T003, T014. Busy port, private files, lock, stale token, replacement, symlinks and malformed credentials |
| [Authentication](../../tests/mcp_auth.py) | T003, T018. Host and Origin, media types, missing or invalid bearer, rejection before body collection and rotation |
| [Console](../../tests/mcp_console.py) | T006, T009, T017. Canary exclusion, operator counters, event loss accounting, blocked and closed pipes, shutdown with idle clients |

## Phase 2 evidence

- [Revision tests](../../tests/mcp_legacy.py) cover T012. The default
  endpoint rejects older initialization. Explicit 2025-06-18 mode shares
  the access and calculation controls. The [Codex inventory check](MCP.md#codex-phase-3)
  observed tool listing without a model turn. Verify a real host call in 3D.
- [Trace tests](../../tests/mcp_trace.py) cover T006 and T009 with a
  pseudo-terminal and synthetic canaries. Successful operands and answers
  appear only on the dedicated trace terminal. Rejected tokens, protocol
  identifiers, headers and credentials stay out of both logging formats.
  A terminal recorder could retain these traces. Use synthetic data only.
- [Arithmetic fixtures](../../tests/mcp_calculate.py) cover T002, T013,
  T015 and T016 with a separate Phase 2 arithmetic fixture, schema checks,
  refusal codes, operand order, stored precision and recovery.
- [Worker tests](../../tests/mcp_parallel.py) cover T004, T007 and T008.
  A disposable slow endpoint verifies overload, deadline and disconnect
  handling. Concurrent real requests reuse ID 1 with distinct expected
  outcomes. Revisit native operation costs with every catalog change.
- The server checks MPFR thread-local support before choosing pool size.
  The Phase 4 budget of 250 ms limits reply delivery. It cannot interrupt an active
  native operation. Capacity remains charged until work returns.

The listener links the calculator core without a model dependency. Limit deployment to
trusted local environments. Review server identity, launcher environment,
dump policy and optional OS containment at the existing release gates.

## Phase 3 evidence

- The [local harness](../../tests/mcp_harness.py) covers discovery, independent
  numerical references and refusals across three transports. The [Codex
  checks](MCP.md#codex-phase-3) record the approved synthetic calls.
- For T019 the [stdio tests](../../tests/mcp_stdio.py) exercise cancellation,
  malformed and oversized frames, clean output and child exit. The [Unix
  suite](../../tests/mcp_unix.py) checks directory and socket permissions,
  collisions, replacement, reconnect and adapter shutdown. The
  [peer test](../../tests/mcp_peer.cpp) compares real socket credentials to
  matching and deliberately different expected UIDs. It runs under one
  account. Both ends enforce the same check before exchanging frames.
  On x86-64 a check of the installed processes after a synthetic call
  matched all three open socket descriptors (listener, accepted connection
  and adapter) to Unix sockets. The private stdio child held no sockets.
- Trust the launcher and other processes under the same UID. An account
  compromise can replace executables or endpoints. Socket checks do not
  identify a particular executable. The [T003 decision](#t003-local-http-server-identity) covers local HTTP only.

## Implementation evidence and open decisions

- [Restricted evaluation](../../src/restricted.cpp) already validates a plan
  and uses an isolated backend. [Engine examples](../../tests/omarpn_tests.cpp)
  exercise the catalog. Iterating over that catalog alone cannot detect
  unintended additions. Keep a separate approved list for T013.
- The evaluator checks time between operations. [Decimal](../../src/decimal.cpp)
  varies working precision with exponent. Verify the linked library's
  thread-safety configuration using [MPFR build information](https://www.mpfr.org/mpfr-current/mpfr.html)
  before parallel operation. Serialize execution if that guarantee is absent.
- Phase 1 limits connection admission before authentication. Recheck the
  chosen rates with discovery and calculation workloads in Phase 2. Keep synthetic trials independent of
  live billing limits. Document the shared-token fairness limitation.
- Keep deployment in the [foreground](../manual/mcp.md). The installed
  x86-64 binary passed all three harness runs under `setpriv --no-new-privs`
  and `prlimit --core=0:0 --nofile=128:128 --as=1073741824:1073741824`
  with private runtime storage. This checks ordinary startup and evaluation
  within those limits. Review the host crash collector separately because a
  piped core handler may still receive a dump.
- Defer service installation. A future supervised service should restrict
  writable paths to its private runtime directory, allow only the selected
  address family and restrict HTTP to loopback. Keep the listener in the
  client's network namespace for local HTTP. Limit tasks per service
  accounting for workers, avoid a per-user process cap shared with desktop
  clients, and retest token rotation and runtime cleanup under the actual
  supervisor. These service restrictions have not been tested here.
- Before Phase 5 compare each proposed route with the [MCP security guidance](https://modelcontextprotocol.io/specification/2026-07-28/basic/security_best_practices).
  Before Phase 7 demonstrate a host mechanism that keeps secrets outside
  model-visible tool arguments and results, or revise the trust model and
  review it before exposing state.

## Review and release decisions

The milestone implementer records evidence. The release maintainer reviews
the residual risk. Keep a decision record with ID, affected revision and
deployment, date, reviewer, test results, remaining exposure, disposition
and reassessment trigger. Use **open**, **verified**, **accepted** or
**deferred**. Acceptance needs an explicit rationale and scope. A deferred
feature stays disabled. No unresolved High finding may ship without verified
mitigation or explicit acceptance. Mandatory protocol and access controls
still apply.

| Checkpoint | Decision |
| --- | --- |
| MCP.1.0 | Review assumptions, register and parser evidence before building the listener |
| 1B | Select a transport stack only after demonstrating bounded reception |
| Phase 2 exit | Confirm isolation, cancellation, numerical contract and protocol enforcement |
| Phase 3 exit | Review every applicable finding, especially T003, and document supported local environments |
| Phase 4 changes | Repeat permission, numerical and workload checks for each operation |
| Phase 4.5 exit | Record operation budgets, isolation evidence and residual risks before network deployment |
| Phase 4.6 exit | Review local release contracts, T003 and native package evidence for explicit activation, unchanged agent settings and transport isolation |
| Phase 4.7 exit | Verify image provenance, registry permissions, runtime isolation and native test evidence for both architectures |
| Phase 5 entry | Update the remote diagram, gateway trust and revocation model before deployment |
| Phase 5 service deployment | Review container connectivity before 5F and verify isolation, recovery and cross-replica controls before service release |
| Phase 6 entry | Verify synthetic inputs, host data sharing and independent call budgets |
| Phase 7 entry | Review isolation, handle custody, replay and retention before stateful calls |
| Phase 8 entry | Review program authority and resource bounds before any execution |

Revisit affected rows when dependencies, protocol revisions, transports,
privileges, logging destinations or tool permissions change. Keep retired
IDs stable so prior release decisions remain traceable.

### Phase 4.7 container review

The isolated profile uses the official Alpine 3.25 multi-platform index
in `packaging/oci/base`. Alpine provides Qt Core and simdjson 5 on both
architectures. Its signed packages keep the runtime inventory visible to
scanners. The base digest fixes the initial filesystem. Compare the entire
installed package list with the reviewed version locks before compiling or
shipping. Repository rotation can stop builds. Retain release artifacts.
These version checks still trust Alpine's signing keys and package scripts.

Run `bin/mcp-image-lock podman amd64` and the arm64 equivalent after
reviewing a new index digest, on security advisories and before release.
Compare both candidate sets under `build/oci`. Review changes to the package
and license lists together, refresh the pins, rebuild, scan and retest both
architectures. A patched image needs a new version. Never move an exact tag.

OmaRPN is MIT licensed. The runtime uses dynamically linked Qt Core, GMP,
MPFR and MPC with LGPL options, and simdjson with Apache/MIT options.
Alpine includes GPL utilities and additional libraries. See
`packaging/oci/runtime.licenses` for the package declarations. Before
publishing, review notices and retain matching source, patches and build
recipes for redistributed dependencies with the release. The SBOM alone
does not fulfill source distribution requirements. Keep build tools and
the development dependencies in the builder stage.

Treat the registry, build workflow and container runtime as separate trust
boundaries. Restrict publishing credentials to trusted release jobs. Verify
base digests, image contents, vulnerability dispositions and the signed
release index. Keep registry credentials out of build layers and agent runs.

Test the documented runtime restrictions with no host directories, runtime
sockets or published ports. Keep application budgets in force. Container
limits apply to the entire instance. Verify a failed instance cannot disrupt
a separate calculator. T003 covers trusted host loopback only. Reopen the
network review before enabling container HTTP, port forwarding or shared
network namespaces.

### Phase 5 service deployment review

For [5F–5J](MCP.md#phase-5--authenticated-network-deployment), document
which processes share each network namespace, who can reach the backend
and how both endpoints authenticate. Reopen T003 for this topology.
Keep TLS and external authorization at the gateway. Use a dedicated backend
credential and strip caller-supplied identity headers. Test access denial
from the host and unrelated containers, including during startup and restart.

Verify that health checks expose no inputs or credentials and readiness
fails closed when policy or backend authentication is unavailable. Exercise
restart limits, resource exhaustion and replica loss. Confirm that adding
replicas cannot multiply caller quotas or restore revoked grants. Record
the tested configurations, residual risks and rollback procedure.

### T003 local HTTP server identity

**Accepted with restricted scope · 2026-12-26 · Project maintainer approval
during Phase 3 review of `6f086fb` · Inherent risk remains High.**

- **Scope.** Explicit `--http` on `127.0.0.1` for stateless `calculate`
  only at Phase 3, with ephemeral or persistent credentials, where the operator trusts
  every local process that could claim the port. Exclude untrusted local
  users and workloads, remote clients and network exposure.
- **Rationale.** Keep local HTTP interoperability without requiring certificate
  provisioning on trusted machines. Recommend a trusted stdio child for one
  agent and a private Unix socket for multiple same-account clients.
- **Evidence and exposure.** Phase 3 passed exact destination, proxy bypass,
  redirect refusal, busy port, restart and rotation checks. A replacement
  listener can still receive the bearer and inputs, forge results and reuse
  a persistent token. The HTTP readiness warning communicates that risk.
  Rotate potentially disclosed credentials before reconnecting.
- **Reassessment.** Reopen before adding state, broader tool permissions,
  changing local trust assumptions or enabling remote access in Phase 5.
  Require HTTPS with verified server identity for higher-assurance HTTP
  and remote HTTP endpoints. This decision does not authorize release.

### Phase 4 review

**T003 reopened and accepted with restricted scope, 2026-12-26.** The
maintainer extended the Phase 3 decision during review of 1f6df1f. Explicit
HTTP on trusted loopback may expose the full stateless math catalog and
read-only discovery. The rationale and residual High risk above still apply
to all operands, bearer credentials and returned results. Require the same
fixtures on each transport. Reopen for any privilege beyond this set.
No remote listener, session state or program authority is covered.

| Finding | Added exposure | Required check |
| --- | --- | --- |
| T002, T013 | Catalog drift or search interpreted as code | Independent allowlist, literal search only, reject Story and terminal operations |
| T004, T008 | Computed powers, fraction growth and native matrix work | Cap each operand and intermediate, validate shapes before allocation, meter work, check cancellation and rerun bounds per architecture |
| T006, T009 | Structured inputs in logs or reflected errors | Fixed tool labels and errors. Keep typed values and queries out of traces. |
| T007, T015 | Mixed types, ambiguous units or implicit modes | Closed schemas, validated token plans, explicit angles, absolute and difference scales separated |
| T016 | Precision loss, nonconvergence and false exactness | Independent references, exact rational components, bounded spectra and explicit refusal when unsupported |

Review [operation budgets](MCP-MATH.md#40d-approval-and-budgets) before
adding an operator. A passing example alone cannot authorize expansion.

[Phase 4 regression tests](../../tests/mcp_math.py) compare discovery and
schema tokens against the approval fixture on all three transports and
exercise every advertised example, refusal and recovery. [Trace tests](../../tests/mcp_trace.py)
exclude discovery queries and exact operands even during scalar tracing.
The [precision review](MCP-MATH.md#4g-precision-decision) records rounding
evidence and bounded workload observations. Operations can still lose
significant digits after cancellation. Continue the T008 review before
raising limits, especially for iterative algorithms.

### Phase 4.5 resource review

Apply these checks to the [investigation targets](MCP-MATH.md#phase-45-benchmark-targets)
before increasing production limits. Treat the Phase 4 measurements as
samples. They do not establish worst-case costs at larger sizes.

| Findings | Required evidence |
| --- | --- |
| T004, T008, T010 | Combine large inputs, costly intermediate values, concurrent calls and blocked output. Measure queue fairness, peak memory, cancellation latency and recovery of a small unrelated request. Keep capacity charged until work actually stops. |
| T001, T005, T007 | If using isolated workers, limit inherited authority and descriptors. Bound IPC, kill and reap stalled workers, discard late replies and test repeated failures without leaking resources or crossing client boundaries. |
| T002, T013, T015 | Match discovery to independently reviewed permissions and schemas. Exercise malformed shapes, oversized dimensions, aliases and computed bounds before expensive native work. |
| T006, T009, T016 | Verify redaction, precision disclosure, independent error bounds and explicit failure on unsupported or unresolved results. |

Keep filesystem, shell, arbitrary program execution and personal calculator
sessions inaccessible through math tools. Preserve explicit permissions,
bounded work, cancellation and recovery across all transports. The T003
acceptance remains limited to stateless math and read-only discovery on
trusted loopback. Reopen it for any change in authority or trust assumptions.

#### Phase 4.5 findings

The [expanded measurements](MCP-MATH.md#45h--end-to-end-verification)
supersede the Phase 4 resource samples for current local admission.

- **T004, T008, T010.** With one Unix peer leaving 48 discovery replies
  unread, four clients submitting 32×32 products and one cancelling, a
  separate client reusing ID 1 received 5 in 8.67 ms. Process high-water
  RSS was 22492 KiB. Product request/reply sizes were 18806/29128 bytes.
  The cancelling connection and a fresh adapter recovered. HTTP queue
  tests still reject overflow and skip expired work. These samples show
  progress under load. Full saturation can still deny admission. There
  is no per-principal fairness guarantee.
- **T001, T005, T007.** The [isolation experiment](MCP-MATH.md#45d--worker-boundary)
  is offline. Production deadlines suppress late replies and retain the
  slot until native work stops. A stuck kernel can still delay shutdown.
  Keep long iterative kernels deferred. Reassess hard resource containment
  and abuse controls before any network deployment.
- **T002, T013, T015.** Validate against the independent tool inventory.
  Reject excess cumulative scalar work, computed magnitudes, mismatched
  arrays and excessive per-cell elimination width before expensive arithmetic.
  Request and response limits are 64 and 160 KiB. The per-stream output queue
  remains capped at 256 KiB. The [native review](MCP-MATH.md#45i--native-performance-review)
  covers mixed-scale growth and the larger reply. The result-size check
  follows serialization, so transient worker memory can exceed wire bytes.
  Shapes limit the maximum intermediate allocation.
- **T006, T009, T016.** Traces remain opt-in for validated scalar calls.
  Other types stay redacted. Verify inverse and solve residuals, singular
  refusal, triangular multiplicity and collapsed distinct roots.
  Storage remains 64 significant digits for real values. Exact rational
  components remain bounded at 256 digits. No expression-wide accuracy
  guarantee follows from storage width.

T003 continues to cover the eight stateless math and discovery tools on
trusted loopback. No new transport, state access or external authority.
Native ARM64 performance and hostile multi-user deployment remain open.

### Phase 4.6 local release review

2026-12-26 · Implementation review by Codex of 1d98c0a plus the 4.6A
contract fixtures. Scope is local, explicitly launched stateless tools.
All 22 release MCP tests passed on x86-64, including the independent
allowlist and the compatibility revision's discovery and fraction result.

| Findings | Disposition and remaining exposure |
| --- | --- |
| T001–T002, T012–T015, T018–T019 | Verified by admission, protocol, lifecycle, legacy, option, peer and Unix tests. Trust the executable and same-account processes. Recheck on transport, authority or schema changes. |
| T003 | Existing maintainer acceptance applies only to explicitly selected trusted loopback. Server substitution remains High. Prefer stdio or private Unix sockets. Reopen on any change of trust or permissions. |
| T004, T007–T010, T016–T017 | Verified for the bounded workloads in Phase 4.5 and the current math, queue and console suites. Saturation, delayed native cancellation and numerical conditioning remain limitations. Recheck on budget or kernel changes. |
| T005–T006 | Verified for the tested launch and redaction paths. The host controls inherited access and crash collection. Keep trace opt-in and exclude sensitive inputs. Review changes to launchers or logging. |
| T011 | Package checks enforce runtime dependencies, executable and manual contents, and reject activation hooks. Verify both native jobs before publishing. Recheck on dependency or packaging changes. |
| T020 onward | Deferred. Remote access, persistent calculator handles and arbitrary program execution remain unavailable. |

This review supports packaging the inert executable. The release maintainer
checks native package evidence and outstanding findings before publishing.

The x86_64 test package passed 28 stdio, 28 Unix and 32 HTTP cases
in a disposable Arch installation with matching runtime libraries.
The agent configuration checksum stayed unchanged and no server remained
running. A separate install with simdjson 5.4 in place of the build host's
5.2 failed to load `libsimdjson.so.37` despite satisfying the version
minimum. The installed check now runs `--version` to expose loader errors.
After rebuilding against simdjson 5.4, the package loaded `libsimdjson.so.39`
and passed all 88 cases in a second clean installation.

The same transport cases passed on an emulated ARM64 headless install.
The [v0.9.0 tag jobs](../development/releases/v0.9.0.md#native-packages)
subsequently verified native x86_64 and aarch64 packages. Both installations
preserved agent settings, left no background server and passed all 88
transport cases. This closes the packaging check. Native performance and
hostile multi-user deployment remain separate questions.

### Phase 4.9 complex arrays

The two new calculation tools have the same stateless authority as the
existing typed operations. The original real tools still reject complex
cells. Both adapters accept structured numeric operands and canonical
operators only. Neither dispatches calculator programs or stores values.

- **T002, T013, T015.** Compare discovery with the independent approval
  list on both protocol revisions. Check invalid cells after valid prefixes,
  unexpected fields, mixed shapes and recovery with a clean call.
- **T004, T008, T016.** Apply the [array limits](MCP-MATH.md#49f-admission-and-recovery)
  before multiplication or rational elimination. Account for both real
  and imaginary components, the doubled block shape and both copies of the
  result. Retain the shared queue, request and reply limits. Cancellation
  can be delayed during an exact projection. The measured samples cover
  local x86-64 runs and leave native ARM64 measurements open.
- **T006, T009.** The typed calls remain outside scalar operand tracing.
  Use the approved tool name and error code for diagnostics. No new
  transport or authentication behavior is part of the array extension.
