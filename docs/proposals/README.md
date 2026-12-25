# OmaRPN design proposals

These documents describe proposed changes and the decisions behind implemented features. The [roadmap](../../ROADMAP.md) tracks priorities and completed work.

| Proposal | Scope |
| --- | --- |
| [Cross-platform support](CROSS_PLATFORM.md) | Share the calculator engine and interface across Omarchy, macOS, Windows, and iOS. |
| [Local MCP server](MCP.md) | Let an assistant use the running calculator in a shared or isolated session. |
| [CLI session management](SESSION_MANAGEMENT.md) | Switch, inspect, copy, rename and delete sessions from the prompt. |
| [Full-screen terminal calculator](TUI.md) | Omarchy terminal layouts, keyboard navigation, stack inspection, program editing and shared CLI sessions. |
| [Value type review](VALUE_TYPES.md) | Shared value kinds, session compatibility and future numeric types. |
| [Complex numbers](COMPLEX_NUMBERS.md) | Rectangular arithmetic, polar display, scientific functions and desktop entry. |
| [Game ideas](GAMES.md) | Proposed RPN games, mathematical concepts, calculator requirements and HP 48 checks. |
| [Vectors and matrices](VECTORS_AND_MATRICES.md) | Real and complex arrays, linear algebra and the shared Matrix Writer. |
| [Advanced statistics](ADVANCED_STATISTICS.md) | Multivariable ΣDAT, regression, curve fitting, distributions and inference. |
| [Numerical differential testing](NUMERICAL_TESTING.md) | Independent high-precision checks, seeded replay and decimal midpoint rounding. |

## Suggested delivery order for arrays and statistics

1. Build shared array objects, storage and display.
2. Add vector and matrix operations, indexing and row and column access.
3. Reuse those objects for ΣDAT and descriptive statistics.
4. Add correlation, covariance, regression, prediction and model selection.
5. Implement linear systems and factorization as needed.
6. Build the Matrix Writer and connect it to the desktop calculator.
7. Extend the desktop statistics interface and add advanced analysis.
8. Extend array operations and the Matrix Writer to complex values. Keep ΣDAT real.

The phase numbers in each proposal track its own work. Multiline array input and
CSV/TSV support are shared [terminal proposals](../../ROADMAP.md#terminal-experience).
