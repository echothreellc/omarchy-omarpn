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
uses the Phase 3 schema at fa762aa and ten fixed arithmetic, operand order,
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

Check native costs on x86-64 and emulated ARM64. Measurements include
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
