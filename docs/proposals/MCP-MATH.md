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
