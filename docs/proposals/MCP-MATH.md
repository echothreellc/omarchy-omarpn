# MCP mathematics review

Companion to [Phase 4](MCP.md#phase-4--reviewed-mathematics).
The inventory describes the unreleased Phase 3 baseline at `fa762aa`.

## 4.0A Engine inventory

| Capability | Existing implementation | Boundary to add |
| --- | --- | --- |
| Scalars | [Restricted](../../src/restricted.cpp) resolves the plan before evaluating in a fresh backend. MCP allows five tokens. Story can advertise additional functions. | Select MCP operations independently. Require explicit angle context and check computed exponents. |
| Quantities | [Decimal::quantity](../../src/decimal.cpp) uses rational scales, offsets and dimensional checks. Story permits a final conversion. | Validate units before calling the engine. Distinguish differences from absolute temperatures and permit intermediate conversion. |
| Fractions | Decimal::parseFraction and fractionOperation use GMP and cap reduced components at 256 digits. | Exclude approximate labels and symbolic pi. Require positive denominators and serialize exact components. |
| Vectors | Decimal::dotProduct and vectorNorm work on strings. Dot product asserts equal lengths. | Validate every cell and both lengths before dispatch. |
| Matrices | Backend supports mutable arrays. Decimal exposes determinant2, dotProduct and factor. | Validate rectangular shapes outside the backend. Charge work before forming products. |
| Spectrum | RealSchur splits real pairs directly. Larger blocks may need 512 sweeps per deflation. | Review a bounded real subset independently. No implicit complex results. |
| Precision | Decimal stores 64 significant digits. Working precision starts at 512 bits. Display formatting is separate. | Quantify intermediate rounding before any higher-precision offer. |

Reuse [engine fixtures](../../tests/omarpn_tests.cpp), the independent
[protocol tests](../../tests/mcp_calculate.py) and [offline harness](../../tests/mcp_harness.py).
Keep terminal input, sessions, implicit modes, program execution and model
providers outside the tool path.

## 4.0B Agent interface

Keep one RPN token array per call. The [encoding experiment](../../tests/mcp_encoding.py)
initially used the Phase 3 schema at fa762aa and ten fixed arithmetic, operand order,
malformed token and limit cases. Run `uv run --with tiktoken python -B tests/mcp_encoding.py build/mcp/omarpn-mcp`
with the vocabulary cached. Both decoders supplied equivalent plans to
the restricted evaluator, including the same refusal codes and indexes.

| Encoding | Schema bytes / o200k_base tokens | Requests bytes / tokens |
| --- | --- | --- |
| Array | 341 / 106 | 941 / 433 |
| Single ASCII space | 252 / 62 | 537 / 425 |

Compact strings saved bytes but only eight request tokens in this sample.
The smaller candidate schema leaves token syntax to the decoder. Arrays
preserve positions without splitting, reject nonstrings early and naturally
embed typed operands. This offline comparison measures no agent success rate.

Keep `calculate` for real strings with optional `significantDigits` and
explicit `angleUnit` (deg, rad or grad) for trig. Require one result.
Add read-only `list_operations` with bounded literal search. Use focused
quantity, exact, vector and matrix tools with an ordered `tokens` array
and one typed result. Decimal components stay strings. Use zero-based
error positions and underflow counts. Never guess units or interpolate
untrusted input into errors. Keep listings and execution identical across
all enabled transports and both protocol revisions.

## 4.0D Approval and budgets

Every addition needs canonical operands and order, a success fixture, a
limit case, a refusal and subsequent recovery. Compare independent values
and check permissions separately from generated discovery. Reject unsafe
plans before dispatch and bound computed operands again at use. Keep
16 KiB requests, 32 KiB replies, 250 ms including queue time and cooperative
cancellation. Limits below are ceilings. Narrow them if measurements fail.

| Family | Budget and failure policy |
| --- | --- |
| Real | 128 tokens, stack 32, 64 digits each, stored exponent magnitude at most 256. Power exponent magnitude at most 4096 including computed operands. |
| Discovery | Query up to 64 characters, literal substring search on fixed metadata. No caller-defined patterns. |
| Quantities | 32 tokens, explicit finite unit catalog. Reject incompatible dimensions, compound offset scales and mixed temperature kinds. |
| Exact | 32 tokens. Input components at most 64 digits. Cap reduced intermediates at 256 digits per component, so a binary addition forms at most 513 numerator digits before reduction. |
| Vectors | Two operands at most, 32 entries each. Dot and norm reduce to one scalar. |
| Matrices | Two operands at most, dimensions 1–4, 16 output cells and 64 product terms. |
| Spectrum | Real symmetric 2 by 2 only. No iterative sweep or unbounded convergence loop. Reject unsupported shapes and unresolved spectra. |

Check native costs on x86-64 and compatibility on emulated ARM64. Measurements include
transport overhead and cannot prove worst-case native latency. Revisit
before raising any bound. Preserve calculator isolation on every failure.

## 4.0E Reference and latency baseline

Run `python3 -B tests/mcp_math.py build/mcp/omarpn-mcp stdio`. The fixture
uses Python Decimal with 100-digit arithmetic, exact Fraction values and
independent physical conversion factors. A rejected 129-token request is
followed by twenty 128-token calls summing 64 ones and taking the root.
Observed stdio median / maximum round trip in ms on the Phase 3 binary
was 0.34 / 0.79 on x86-64 and 3.93 / 46.94 on ARM64 under QEMU. These
measurements include process scheduling and the cold worker.

## 4.0F Readiness decision

Proceed with [the independent scalar fixture](../../tests/mcp_approved.py).
Reuse the existing canonical calculator spellings. Approve real power,
natural and base-ten logs, pi, Euler's number and direct sine, cosine and
tangent in addition to the five baseline operations. Keep aliases, factorial,
inverse trig, generalized roots, percent and implicit mode selection outside
the initial set. Require tests of each approved operation before shipping.
Native cost and numerical checks remain per-milestone gates. The scoped
HTTP decision covers these stateless tools. No live prompts are required.

## 4F Spectrum review

Use `Decimal::factor("egvl", …)` only after exact decimal symmetry and
2×2 shape checks. RealSchur uses 2048-bit working values. With two rows
the active block cannot span three indices, so the iterative sweep count
is zero. A diagonal pair needs no split. A nonzero off-diagonal pair has
a positive discriminant and at most one direct split. Defer larger and
nonsymmetric inputs. Reject partial results, failure sentinels and loss
of multiplicity at storage precision. The [factor adapter tests](../../tests/mcp_spectrum.cpp)
inject engine failure results. The [transport suite](../../tests/mcp_math.py)
checks unordered analytical roots, repeated roots, rounding collisions,
unsupported shapes and recovery.

## 4G Precision decision

**Retain 64 significant storage digits.** The evaluated alternative would
take up to 100 significant digits for both intermediates and the result,
with nearest rounding after every token. A request for 100 places after
the point in √2 would actually require 101 significant digits. Neither
width is available through `significantDigits`, which controls display.

The [independent tests](../../tests/mcp_math.py) compare Python Decimal
with integer square root and an exact midpoint comparison at 64, 100 and
101 digits. They check signed display ties separately. Padding the current
stored result fails the higher-precision reference.

For each width p, evaluate `1 1 10 p ^ / + 1 -`. Rounding after addition
loses the increment and returns zero, whereas exact rationals give
10⁻ᵖ. Reordering as `1 1 - 1 10 p ^ / +` preserves the small result.
Increasing a fixed intermediate width moves the cancellation threshold.
The separate experiment establishes references, not an end-to-end
higher-precision evaluator. Before exposing one, define whether the
guarantee covers each step or the expression, an error policy for
ill-conditioned inputs, and bounds on adaptive precision, time and
memory. Retest the entire operation set at the new width.

### Bounded workload observations

Sample stdio round trips in milliseconds from `tests/mcp_math.py` using
the existing storage contract. Each row represents one synthetic request
after warm-up. The architecture comparison uses an emulated ARM64 build.

| Plan | x86-64 | ARM64 QEMU |
| --- | ---: | ---: |
| 63 powers of one at exponent 4096 | 0.37 | 6.14 |
| 127 successive radian sines | 1.28 | 12.32 |
| Exact intermediate of 256 digits, then subtraction | 0.19 | 3.65 |
| 15 unit conversions | 0.26 | 4.14 |
| Dot product of 32 pairs | 0.16 | 3.53 |
| 4×4 product with 64-digit inputs | 0.24 | 3.85 |
| Symmetric pair with mixed magnitudes | 0.16 | 2.14 |

The samples include framing and scheduling. They do not establish a
worst-case bound or native ARM64 performance. The engine checks computed
exponents before powering and the typed adapters limit input sizes before
native dispatch. The deadline remains cooperative. MPFR thread-local caches
are released on the worker after every tool call, including failed calls.

## Phase 4.5 benchmark targets

These are investigation points for [Phase 4.5](MCP.md#phase-45--mathematical-capability-and-resource-expansion).
They do not change the server or promise support. Start at the measured
Phase 4 baseline, increase one dimension at a time and find which resource
or accuracy constraint binds first. A target can be exceeded if justified.

| Operation or resource | Current MCP support | Investigation target |
| --- | --- | --- |
| Vector arithmetic | Norm and dot only, 32 entries | 1,024 entries |
| Dot product | 32 entries per vector | 4,096 per vector |
| Matrix addition and subtraction | Unavailable | 64 × 64 |
| Matrix multiplication | Dimensions up to 4 | 32 × 32 |
| Determinant | 2 × 2 | 32 × 32 |
| Matrix inverse | Unavailable | 32 × 32 |
| Linear system | Unavailable | 32 unknowns |
| Eigenvalues | Real symmetric 2 × 2 | 16 × 16 |
| Scalar RPN sequence | 128 tokens | 1,024 tokens |
| Scalar stack | 32 levels | 100 levels |
| Evaluation deadline including queue wait | 250 ms | 2 seconds |

For an m × k matrix times a k × n matrix, estimate m × k × n product
terms and m × n output cells. A square 32 × 32 product costs 32,768
terms. A 1 × 32 by 32 × 1 product costs only 32. Benchmark rectangular
shapes, operand widths, intermediate growth and output sizes separately.
Reassess the 256-digit reduced fraction limit with exact arithmetic cases.

Measure the wire format as well as the engine. Two 4,096-entry vectors of
single-digit strings already exceed the 16 KiB request cap in JSON.
Measure replies with both structured and text content against the 32 KiB
response cap. Use bounded offline engine fixtures to study larger workloads
before proposing changes to transport budgets.

Record the revision, hardware or emulator, input generator, precision,
concurrency, repetitions, cold and warm latency, tail latency, peak memory,
wire bytes, cancellation delay and numerical error. Include ordinary and
ill-conditioned cases. For every decision record the chosen limit, the
binding constraint, supporting measurements and the trigger for review.

### 4.5A — Catalog audit at e32686f

Compared Backend operations, control words, reports and variable actions
(program.cpp), statisticsKeys (backend.cpp), Decimal and Restricted with
tests/mcp_approved.py and typed.cpp. The target table above records shape
gaps. The frozen test inventory covers both discovery and execution.

| Priority | Agent task and gap | Admission or reconsideration criterion |
| --- | --- | --- |
| First | Scientific formulas have 13 scalar tokens. Missing square, root, exp, ten, logx, inv, abs, neg, %, fact, inverse trig, hyperbolics, tau, phi and sign | Review real domains, angle metadata, growth and cumulative costs individually |
| First | Engineering conversions cover selected units and only speed times time. Exact arithmetic lacks powers and fraction conversion | Verify dimensional and offset semantics, bound numerator and denominator growth before generalizing |
| First | Vector and matrix arithmetic, solves and spectral analysis | Measure dense work, serialized size and residuals. Require convergence reporting for LU, LQ, QR, SVD, Schur and eigenvectors |
| Next | Complex components, conjugation, polar forms, descriptive statistics, fits, probability tails and combinatorics | Define typed operands, branch conventions, sample semantics, convergence and exact integer bounds. Permutations and combinations need new primitives |
| Later | Word arithmetic, bit operations, comparisons, list and string transforms, array generation and editing, stack manipulation | Require explicit widths, bounded copying, typed results and a concrete agent workflow |
| Separate authority | Registers, history, configuration, clocks, randomness, UI, variables, equations, programs, control flow and evaluation | Keep outside stateless deterministic math. Require a new threat review before any state or interpreter access |

Aliases and search terms grant no execution rights. Story permissions are independent.

### 4.5B — Scaling evidence

Release core at 66dd7e0, Intel Core 5 320, one thread. Build the optional
omarpn-mcp-benchmark target and run src/mcp/omarpn-mcp-benchmark in the
build directory. Three calls per shape in one process, 64-digit storage.
Times in ms are first / slower repeat. The second column of timings is
Linux ARM64 under QEMU on this host. Native ARM hardware remains untested.

| Kernel | x86-64 | ARM64 emulated |
| --- | --- | --- |
| 4096 wide dot | 3.92 / 3.85 | 44.58 / 44.02 |
| 1024 norm | .46 / .47 | 5.85 / 5.75 |
| 4096 sums | 8.41 / 6.52 | 83.98 / 84.18 |
| 32 square product | 17.05 / 17.11 | 320 / 320 |
| 32 determinant | 5.44 / 5.48 | 43.6 / 43.1 |
| 32 inverse | 33.1 / 32.83 | 203 / 203 |
| 32 solve | 5.50 / 5.51 | 43.5 / 43.8 |
| 16 symmetric spectrum | 53.63 / 53.78 | 519 / 553 |

Peak process RSS 13312 / 23304 KiB. Dense small integers favor elimination.
The nearly singular fixture returned the exact expected determinant 1e-40
on both. tests/mcp_math.py stdio at Phase 4 limits passed independent
references, 20 complete 128-token calls median/max .31/.76 and 5.14/45.63 ms.
A compact pair of 4096 single-digit arrays costs 32773 bytes before operator
and envelope. Wide vectors are kernel probes only. Recheck end-to-end wire
costs and concurrent pressure after expansion. Samples give no worst-case bound.

### 4.5C — Admission

Allow 64 KiB of JSON per request and 160 KiB per serialized reply, including
escaped text and structured data. With 32 streams the pending output ceiling
is 8 MiB plus transport overhead. Reject oversized tool results in full.
HTTP headers retain their separate 16 KiB limit. Charge queue wait and
native execution against
the 2-second response budget. Keep existing pool and queue caps.
Check shapes before native dispatch and check the actual output after encoding.

Scalar plans allow 1024 tokens and 100 levels. Weight literals and basic
operators 1, sqrt 2 and remaining operations 8, total 4096. This allows
a full simple plan while bounding chains of transcendental calls to about
half a plan. These relative weights are conservative scheduling estimates.
Retain computed operand and exponent checks. Recalibrate on larger observed
legitimate workloads and hardware tail measurements. Story remains unchanged.

### 4.5D — Worker boundary

Keep cooperative execution for reviewed bounded kernels. The HTTP queue
probe observed replacement within 50 ms of disconnect, held capacity through
cleanup and skipped expired jobs. A native call can outlive a 2 s response.
There is no production hard CPU or per-call memory limit.

Run python3 tests/mcp_isolation.py separately on Linux. Four disposable
single-process trials killed and reaped busy children in 102–104 ms for a
100 ms watchdog. A 64 MiB address-space ceiling refused a 128 MiB allocation
each time. Fresh children completed in 8–18 ms with stable parent descriptor
counts. The synthetic probe has empty environment, closed inherited FDs,
null standard streams and no result IPC. It establishes enforcement mechanics
only. Before enabling long iterative work, require a least-authority executable,
bounded framed IPC, late-result and descendant handling, and real engine
memory and startup measurements. A subprocess alone still has user authority.

### 4.5E — Scientific review

See the [manual](../manual/mcp.md) and frozen mcp_approved.py inventory.
MCP-only comb and perm follow n k order and accumulate exact integers
before real conversion. No new terminal keywords. Complex arithmetic
uses rational coordinates before final rounding. Statistics have one
bounded sample, no persistent accumulator. Normal upper tails use erfc.
Defer chi-square, F and Student tails until recurrence and beta work
can be bounded by degree and checked against extreme-tail references.
Keep complex branch functions pending branch-cut tests. Added mass, length,
volume, energy and pressure conversions. Retain the narrow product rule
until compound dimensions have a closed result schema. Defer % until a
two-output stack contract is available. Sign, tau and phi remain candidates
when independently tested examples are available.

### 4.5F — Arrays and conditioning

The manual records enabled sizes. Cap products by actual terms including
rectangular shapes, with cancellation at cell boundaries. Addition checks
between rows. A 64×1 by 1×64 outer product of wide decimals fits the
work limit but exceeds the encoded reply limit and returns OUTPUT_LIMIT.

Exact rational elimination supports order 32 for up to eight digits per
cell. Bound order times maximum per-cell width to 256 as a proxy for minor growth,
including RHS. This permits full-width order four. Revisit with dense
mixed-scale timings and interruptible elimination. Independent Fraction
tests enforce absolute residual below 1e-60 for a nonterminating solution
and a nearly singular system with determinant 1e-40. Rounded results can
still lose accuracy on other ill-conditioned systems.

Upper and lower triangular real spectra through order 16 need no sweeps.
The symmetric 2×2 path checks multiplicity. General real Schur calls may
exhaust their sweep budget or encounter complex pairs. Require interruptible
iterations, scaled backward-error checks and multiplicity handling before
enabling dense spectra. Complex spectra also need a typed conjugate-pair
contract. Defer LU until pivot/permutation and singularity reporting is
explicit, QR and LQ until orthogonality and reconstruction tests pass,
SVD until singular-value residuals and convergence are checked, and
Schur factors and eigenvectors until block and repeated-root tests pass.

### 4.5G — Precision experiment

Retain 64-digit intermediate storage and separate 1–64 display rounding.
The candidate contract rounds each completed operation to p significant
decimal digits, nearest with halfway cases away from zero. It would require
an enclosure that resolves each rounding decision or an explicit precision
failure. Even correctly rounded steps cannot promise p correct digits for
a whole expression. The independent integer midpoint and rational cancellation
checks in mcp_math.py now extend through p = 512. Increasing p still loses
10⁻ᵖ on addition to one.

The offline benchmark uses max(512, ceil(3.322p)+128) working bits. Intel
Core 5 320 under concurrent build load, median ms for three batches of
1000 integer inputs 2 through 1001, including MPFR decimal conversion.

| p | bits | significand bytes per MPFR value | sqrt | sine |
| --- | --- | --- | --- | --- |
| 64 | 512 | 64 | 1.59 | 12.73 |
| 100 | 512 | 64 | 1.85 | 13.10 |
| 256 | 979 | 128 | 4.10 | 27.26 |
| 512 | 1829 | 232 | 9.58 | 76.59 |

These kernel measurements exclude stack strings, interval retries and
temporary storage. A 100-level stack at 512 digits would need at least
51200 digit characters alone. Reopen first at 100 digits when every enabled
kernel can certify rounding or refuse within a finite retry budget. Charge
each retry separately, scale operation costs by measured width and include
both response forms. Fixed guard bits alone cannot certify midpoint cases.

### 4.5H — End-to-end verification

At 6d0f32b run python3 -B tests/mcp_scaling.py build/mcp/omarpn-mcp.
Single stdio client under concurrent build load. First call then median
and maximum of five repeats in ms. Only the first scalar request includes
cold server initialization. Byte counts include newlines.

| Case | Request / reply bytes | x86-64 | QEMU ARM64 |
| --- | --- | --- | --- |
| 1024 tokens | 8419 / 402 | 13.67 / 2.36 / 2.38 | 202 / 33 / 45 |
| 4096 dot | 41209 / 337 | 7.05 / 6.86 / 6.91 | 93 / 106 / 134 |
| 64 square sum | 41463 / 41545 | 13.63 / 13.37 / 13.81 | 175 / 173 / 181 |
| 32 square product | 10615 / 12745 | 27.54 / 27.82 / 30.00 | 451 / 520 / 559 |

Process high-water RSS was 22924 / 37292 KiB. Retain the shared engine's
256-digit reduced fraction ceiling. Four 64-digit factors succeed exactly
in either component and a fifth is refused. Widen only after a separate
core review of growth across repeated operations and serialization.
The general companion-matrix probe returned the expected roots 1, 2, 3.
This single convergence result leaves general spectra deferred.

The 32×32 mixed inverse probe needed 557–636 ms locally and 1376–2060 ms
under emulation during builds. Each coefficient fit eight digits, but
clearing seven fractional places alongside eight-digit integers requires
15 positions. The original 4.5H rule charged 480 against 256 and refused
the case. The native review below supersedes that rule.

The current encoding probe uses the expanded schema and 101-level and
1025-token refusal cases. Array schema 570 bytes / 183 o200k_base tokens,
compact candidate 295 / 74. Requests 4797 / 2361 versus 2465 / 2353.
The eight-token difference still supports keeping typed RPN arrays.

Verification on x86-64 passed 24 default tests, 24 coverage tests with
100% line coverage across the six required engine files, 10000 numerical
comparisons and 22 MCP tests in both release and sanitizer builds. ARM64
under QEMU passed 22 MCP tests before the mixed-scale adjustment and
the updated math suite over all three transports afterward. Offline Codex
discovery listed all eight tools on each transport. No model calls.

### 4.5I — Native performance review

Use native hardware to set performance budgets. QEMU checks compatibility
and numerical behavior and can flag workloads for investigation. Emulator
overhead and competing builds confound timing and RSS. Require native
ARM64 measurements before making ARM64 performance claims or tuning.
Record the processor, build, load, parallelism, memory and repeated latency
for both individual kernels and complete requests.

At 8afcd10 on the Intel Core 5 320, three sequential runs of the Release
benchmark without competing builds gave nine mixed-inverse samples of
264.5–270.4 ms. Peak process RSS was 13744 KiB. The ordinary 32×32
inverse took 32.4–32.8 ms. Mixed scales warrant a growth budget, but the
native measurements support admitting this workload.

Restore the order-32 limit with order times the largest single input digit
count at most 256, including the RHS. For width w, clearing decimal scales
can require up to 2w digits per coefficient. The resulting product term
therefore has at most 512 digits before summation. This bounds one source
of growth. It does not bound all solver temporaries or guarantee latency.
The 2 s deadline still includes queue wait and cancellation remains
cooperative. Keep the scalar, array and concurrency budgets. Their bounds
on plan length, copying, product count and simultaneous work apply across
architectures. Dense spectra remain deferred for convergence and accuracy.

Run `python3 -B tests/mcp_scaling.py build/mcp/omarpn-mcp --mixed` to
repeat the wire check and verify first-row residuals. A 12908-byte request
produced a 149680-byte reply including framing. The original 128 KiB cap
refused it. At 160 KiB three complete calls took 272–295 ms. Keep request
size at 64 KiB and stream buffering at 256 KiB per channel. Test larger
responses for explicit OUTPUT_LIMIT and subsequent recovery.

## Complex arrays after Phase 8

**Decision.** Add two dedicated array tools and preserve the eight
existing contracts. See [the comparison](#49g-interface-decision) and the
[public examples](../manual/mcp.md#complex-arrays). The original interface
options and qualification criteria follow.

The [Codex replication](../development/mcp-pilot.md#decision-after-codex-replication)
found no task wins for a unified calculator and higher input usage.
The trial did not compare complex array interfaces. It supports measuring
actual task results, recovery and host costs before changing discovery.

### Interface choices

| Candidate | Benefit | Main cost |
| --- | --- | --- |
| Dedicated complex vector and matrix tools | Existing schemas, generated clients and real result types stay unchanged. An agent can request a complex calculation even with all-real input. | Two more choices and larger discovery replies. Mixed tasks may require another tool selection. |
| Existing array tools with an explicit complex operand wrapper | Agents choose by shape and reuse the current tool names. | Nested alternatives affect generated clients. A returning client must understand new result variants. |
| Infer the domain from the first cell | Short requests for some inputs. | A leading real cell hides later complex entries. All-real matrices can have complex eigenvalues. Reject this design. |

Prefer the dedicated tools if the wrapper breaks a supported client or
makes result handling ambiguous. Prefer the wrapper if it preserves old
calls and schemas for existing clients and demonstrably improves selection
or cost. Keep the current contract if neither candidate qualifies. Version
any breaking change independently of the negotiated MCP revision.

### Shared implementation

- Keep ordered RPN tokens and one structured result. Share validation,
  shape checks and cost estimates between candidate adapters. Feed the
  same decimal kernels as the calculator. Keep the interactive parser,
  calculator session, file operations and provider requests out of MCP.
- Reuse the scalar complex operand with decimal strings for both components.
  Promote real cells with zero imaginary part. Validate every cell before
  dispatch. Return uniform complex cells even when imaginary parts vanish.
  Document the real results of ABS and singular values separately.
- Make result cells usable in the next call without display rounding.
  Test exponent notation, the scalar result's type tag and any conversion
  needed to reuse a result as an operand. Keep matrix rows distinct from
  vectors. Retain the existing right-hand column convention for solves.
- Generate discovery and examples from the reviewed registry. Maintain
  an independent [approval fixture](../../tests/mcp_approved.py). Test the
  public names and schemas, token positions, refusal codes and recovery
  through both protocol revisions and every enabled transport.

### Qualification order

1. Start with addition, subtraction, ABS, DOT, CONJ, TRN and products.
   Use the [GX checks](VECTORS_AND_MATRICES.md#hp-48gx-checks). In particular,
   DOT is bilinear and TRN is the adjoint. Include mixed cells, nonsquare
   matrices, malformed components and a valid call after each refusal.
2. Review determinant, inverse, square solve and least squares separately.
   For a solve, send b then A then `/`. Reuse the result in A x and check
   against b. The current complex solver uses a 2m × 2n real block for
   an m × n matrix. Benchmark actual rational growth and memory, including
   rank deficiency. Copying the real solver's order limit would miss this cost.
3. Keep the existing real EGVL domain. Qualify general real spectra before
   complex spectra as specified in [MCP phase 4.5F](MCP.md). Review each
   decomposition independently. Require bounded iteration, cancellation
   inside expensive loops, convergence errors and independent residuals.
   Use named fields for multiple factors in one result and specify whether
   the returned right factor is V or Vᴴ.

Use the [current budgets](../../src/mcp/budgets.h) for admission and
benchmarking. Account for both coordinates, all cells, serialized text
and structured results, queue wait and concurrent workers. Measure refusal
before expensive work, cancellation during work and subsequent recovery.
Check the [resource review](MCP-THREAT-MODEL.md#phase-45-resource-review)
before enabling an operation.

Compare both candidates offline on identical success and refusal fixtures,
including real-only requests from existing clients. Include chaining a solve
into a product, transposing twice and distinguishing DOT from a Hermitian
product. Record discovery size, tool choice, operand order, precision,
verified answers, extra calls, recovery and latency. Any subsequent live
agent comparison is opt-in and outside CI.

## Phase 4.9 delivery

- [x] 4.9A Define array types, precision, compatibility and refusal behavior.
- [x] 4.9B Prototype dedicated tools and explicit operand wrappers offline.
- [x] 4.9C Implement vector addition, subtraction, ABS, DOT, CROSS and CONJ.
- [x] 4.9D Implement matrix addition, subtraction, product, TRN and CONJ.
- [x] 4.9E Qualify determinant, inverse, square division and least squares.
- [x] 4.9F Measure workloads, cancellation, response size and recovery.
- [x] 4.9G Compare contracts against the existing catalog and select one.
- [x] 4.9H Integrate discovery, approval tests, transports and documentation.

### 4.9A contract

One call accepts one postfix instruction. The dedicated tools are
`calculate_complex_vector` and `calculate_complex_matrix`. The alternative
uses the existing names and wraps each operand in `{"complex": ...}`.
Never route by inspecting the first cell. Require one-dimensional vectors
and rectangular row arrays for matrices, including single-column right
sides. Reject empty, ragged or nonnumeric data at the operand's token index.
Report shape errors at the operator. Return no partial array on failure.

A cell is a real decimal string or an object with exactly `real` and
`imaginary` decimal strings. Allow scientific notation for stored results.
Use at most 64 significant digits and bound decimal exponents and the
effective powers of ten before forming rationals. Publish 64 significant
digits per coordinate. Complex arrays use `complex_vector` or
`complex_matrix` as the result type with reusable cells under `value`.
DOT and DET return a tagged complex scalar, ABS a real scalar. Preserve
the real tools' grammar, operations and result shapes. Keep spectra,
factorizations, arbitrary programs and calculator state outside this phase.

### 4.9B offline prototypes

[The comparison adapter](../../tests/mcp_complex.py) routes wrapped
operands into the dedicated evaluator. It models the extended catalog
without installing a second public API. A real-only call retains its
original route. Mixing wrapped and unwrapped operands is invalid.

### 4.9F admission and recovery

Use 256 cells for vector outputs, 1,024 for dot and 16 × 16 for
matrices. This bounds a product at 4,096 complex terms. Components
accept up to 72 characters, 64 significant digits and explicit and
canonical scientific exponent magnitudes up to 128. Normalize with
the shared decimal parser before exact arithmetic. Refuse complex
results exceeding the reusable exponent range with `MAGNITUDE_LIMIT`.

Elimination allows at most four rows and columns. For the largest
coefficient dimension n and maximum absolute exponent e in canonical
decimal notation on either side, require n(64 + e) ≤ 320. Fixed-point
coordinates count as exponent zero. Reject excess work before forming
the real block. Check cancellation and deadline at the kernel boundaries
and between output cells. A running rational elimination finishes its
bounded kernel before cancellation takes effect.

On a local x86-64 Release build, the stdio probe measured about 23 ms
for the largest product and 55 ms for dense 4 × 4 least squares. A
pre-limit 4 × 4 case mixing exponents ±128 took about 402 ms. It now
returns `WORK_LIMIT`. At ±16 the same shape took about 75 ms. The largest
sampled compact result payload was 84,156 bytes including the text copy.
These samples do not guarantee latency on other machines. The shared
wire limits and queue-inclusive deadline still apply. The offline test
also cancels a matrix call and verifies the following determinant.

### 4.9G interface decision

**Select two additional typed tools.** The offline adapter compared
20 calls using the same evaluator, including one rejection. Dedicated
tools preserved all eight pre-existing schemas, whereas wrappers changed
two input and output schemas. All 59 examples from the pre-4.9 binary
returned the same structured results through the dedicated catalog.

| Candidate | Unchanged original schemas | Compact catalog bytes | 20 requests in bytes |
| --- | ---: | ---: | ---: |
| Dedicated tools | 8 | 14,320 | 2,517 |
| Explicit wrappers | 6 | 14,000 | 2,729 |

The offline schema counter measured 2,154 tokens for dedicated names,
descriptions and inputs against 2,082 for the wrapper design with
`o200k_base`. The small discovery saving does not justify changing generated real
clients or making the result domain depend on an input wrapper. These
are compact JSON measurements of schemas and call arguments. The
wrapper is an offline adapter, with no independent server or live model.
No inference about agent success or provider token cost follows from
byte counts. Compare real host behavior in a future opt-in trial.

Reproduce with `python3 -B tests/mcp_complex.py build/omarpn-mcp`.
Append a path to a pre-4.9 binary to repeat the original schema and
example comparisons. Measurements used the parent of the 4.9A commit.

### 4.9H integration verification

The local server exposes `calculate_complex_vector` and
`calculate_complex_matrix` alongside the original eight tools. The
[manual](../manual/mcp.md#complex-arrays) covers operand order, precision
and limits. The math suite exercises both tools over stdio, Unix sockets
and HTTP using revision `2026-07-28`. The explicit `2025-06-18` HTTP
compatibility test checks a complex dot product and conjugate transpose.
The optional pilot checks discovery against the approved tool names.
Complex decompositions and eigenpairs remain future work.
