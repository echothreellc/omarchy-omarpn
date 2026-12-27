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
