# OmaRPN design proposals

These documents describe proposed changes and the decisions behind implemented features. The [roadmap](../../ROADMAP.md) tracks priorities and completed work.

| Proposal | Scope |
| --- | --- |
| [Temperature differences](TEMPERATURE_DIFFERENCES.md) | Distinguish readings and changes on four scales, verify HP TDELTA and TINC, and preserve Δ across clients. |
| [Function cards](FUNCTION_CARDS.md) | Switch the desktop programmer row between sets of six keys and their shifted legends. |
| [History](HISTORY.md) | Desktop calculation tape, search and individual deletion. |
| [Variables](VARIABLES.md) | Named desktop memory, inline STO/RCL, VAR softkeys and A–F storage semantics. |
| [Calculator personalities](CALCULATOR_PERSONALITIES.md) | Shared engine, mode switching, evaluation conventions and history across RPN, ALG and FUN. |
| [Algebraic entry and RPN/ALG switching](ALGEBRAIC_MODE.md) | Single-tick calculations, terminal modes, MCP expressions and /ask review. |
| [Functional Mode](FUNCTIONAL_MODE.md) | Native numerical expressions with bracketed calls and RPN, ALG and FUN switching. |
| [Cross-platform support](CROSS_PLATFORM.md) | Start with native macOS terminal clients via Homebrew, then cover Windows, desktop and mobile ports. |
| [Source organization and refactoring](REFACTOR.md) | Group sources by responsibility and use an architectural audit to prioritize internal changes. |
| [Terminal containers](TERMINAL_CONTAINERS.md) | Deliver the CLI and TUI on macOS and Windows with a shared persistent Docker profile. |
| [Standalone MCP server](MCP.md) | Plan HTTP, stdio and Unix socket access with a console, harness and Codex and ChatGPT acceptance tests. |
| [MCP threat model](MCP-THREAT-MODEL.md) | Track trust boundaries, security controls, verification and release decisions. |
| [Story problems in the CLI and TUI](LLM.md) | Use a local or hosted model to propose a calculation for isolated evaluation and review. |
| [CLI session management](SESSION_MANAGEMENT.md) | Switch, inspect, copy, rename and delete sessions from the prompt. |
| [Full-screen terminal calculator](TUI.md) | Omarchy terminal layouts, keyboard navigation, stack inspection, program editing and shared CLI sessions. |
| [Shell completion](SHELL_COMPLETION.md) | Complete CLI and TUI invocations in Bash, Zsh and Fish. |
| [Value type review](VALUE_TYPES.md) | Shared value kinds, session compatibility and future numeric types. |
| [Complex numbers](COMPLEX_NUMBERS.md) | Rectangular arithmetic, polar display, scientific functions and desktop entry. |
| [Game ideas](GAMES.md) | RPN game ideas, including vector and matrix puzzles, simulations, shared controls and HP 48 checks. |
| [Vectors and matrices](VECTORS_AND_MATRICES.md) | Real and complex arrays, linear algebra and the shared Matrix Writer. |
| [Advanced statistics](ADVANCED_STATISTICS.md) | Multivariable ΣDAT, regression, curve fitting, distributions and inference. |
| [Graphical display](GRAPHICS.md) | Shared plotting modes, navigation, regression, functions and probability distributions. |
| [Numerical differential testing](NUMERICAL_TESTING.md) | Independent high-precision checks, seeded replay and decimal midpoint rounding. |

## Suggested delivery order for arrays and statistics

1. Build shared array objects, storage and display.
2. Add vector and matrix operations, indexing and row and column access.
3. Implement square solves and minimum-norm least squares.
4. Build the desktop Matrix Writer.
5. Follow [stages 7A–7D](VECTORS_AND_MATRICES.md#7-advanced-linear-algebra) for advanced linear algebra.
6. Extend arrays and the Matrix Writer to complex values in Phase 8. Keep ΣDAT real.

Statistics can proceed independently after step 2. Start with ΣDAT and
descriptive statistics, then add correlation, covariance, regression,
prediction and model selection. Reuse the Matrix Writer from step 4 for
the desktop statistics interface.

The phase numbers in each proposal track its own work. Multiline array input and
CSV/TSV support are shared [terminal proposals](../../ROADMAP.md#terminal-experience).
