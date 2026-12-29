# OmaRPN manual

Start with [your first calculation](../../README.md#first-calculation) or [install OmaRPN](../../README.md#install-on-omarchy). The desktop and terminal share the same math engine and keep separate sessions.

[Installation options](install.md) · [Apple silicon](macos.md) · [Build from source](install.md#build-from-source) · [Launcher icon](install.md#match-the-launcher-icon-to-your-theme)

## Using OmaRPN

**[Desktop calculator](desktop.md)**

[Keypad](desktop.md#keypad) · [Keyboard](desktop.md#keyboard) · [Stack and memory](desktop.md#stack-and-memory) · [Variables](desktop.md#variables) · [Calculation history](desktop.md#calculation-history) · [Undo and redo](desktop.md#undo-and-redo) · [Stack Inspector](desktop.md#stack-inspector) · [Display and settings](desktop.md#display-and-settings) · [Desktop autosave](desktop.md#desktop-autosave) · [Correcting an error](desktop.md#correcting-an-error)

**[Command-line calculator](cli.md)**

[Shell completion](cli.md#shell-completion) · [Editing and completion](cli.md#editing-and-completion) · [Terminal colors](cli.md#terminal-colors) · [Reports and full precision](cli.md#reports-and-full-precision) · [Registers and stack operations](cli.md#registers-and-stack-operations) · [History and autosave](cli.md#history-and-autosave) · [Batch output and exit status](cli.md#batch-output-and-exit-status) · [Multiline editing](cli.md#multiline-editing)

**[Full-screen terminal calculator](tui.md)**

[First calculation](tui.md#first-calculation) · [Finding an action](tui.md#finding-an-action) · [Editing and completion](tui.md#editing-and-completion) · [Returning to work](tui.md#returning-to-work)

**[CLI settings and sessions](sessions.md)**

[Startup configuration](sessions.md#startup-configuration) · [Configurable prompt](sessions.md#configurable-prompt) · [Automatic startup script](sessions.md#automatic-startup-script) · [Named sessions](sessions.md#named-sessions) · [Calculation results](sessions.md#calculation-results)

**[Model settings in the CLI and TUI](models.md)**

**[Local MCP calculator](mcp.md)**

[Connect an agent](mcp.md#private-stdio-child) · [Verify with a Moon flight](mcp.md#verify-the-connection-with-a-moon-flight) · [Check interferometer precision](mcp.md#check-precision-with-a-nulling-interferometer) · [Share a Unix socket](mcp.md#private-unix-socket) · [Tool contract](mcp.md#public-tool-contract)

## Calculations

**[Fractions, units and precision](numbers.md)**

[Fractions](numbers.md#fractions) · [Units](numbers.md#units) · [Precision](numbers.md#precision)

**[Number bases and bit operations](bases.md)**

[Number bases](bases.md#number-bases) · [Programmer keys](bases.md#programmer-keys) · [Word size](bases.md#word-size)

**[Complex numbers](complex.md)**

[Complex roots, powers and logarithms](complex.md#complex-roots-powers-and-logarithms) · [Complex trigonometry and hyperbolic functions](complex.md#complex-trigonometry-and-hyperbolic-functions) · [Desktop complex numbers](complex.md#desktop-complex-numbers)

**[Real vectors and matrices](matrices.md)**

[Matrix Writer](matrices.md#matrix-writer) · [TUI Matrix Writer](matrices.md#tui-matrix-writer) · [Array entry and storage](matrices.md#array-entry-and-storage) · [Vector calculations](matrices.md#vector-calculations) · [Matrix calculations and indexing](matrices.md#matrix-calculations-and-indexing) · [Rows, columns and submatrices](matrices.md#rows-columns-and-submatrices) · [Determinants, inverses and linear systems](matrices.md#determinants-inverses-and-linear-systems) · [Rank, conditioning and row reduction](matrices.md#rank-conditioning-and-row-reduction) · [LU, LQ and QR decompositions](matrices.md#lu-lq-and-qr-decompositions) · [Singular values and SVD](matrices.md#singular-values-and-svd) · [Schur decomposition and real eigenpairs](matrices.md#schur-decomposition-and-real-eigenpairs)

**[Statistics](statistics.md)**

[Correlation and covariance](statistics.md#correlation-and-covariance) · [Linear regression and prediction](statistics.md#linear-regression-and-prediction) · [Nonlinear fitting and model selection](statistics.md#nonlinear-fitting-and-model-selection) · [Upper-tail probabilities](statistics.md#upper-tail-probabilities)

## Programming

**[Variables, lists and strings](objects.md)**

[Named variables](objects.md#named-variables) · [Lists](objects.md#lists) · [Strings](objects.md#strings)

**[Script files](scripts.md)**

[Pass arguments from the shell](scripts.md#pass-arguments-from-the-shell) · [Run a script at the calculator prompt](scripts.md#run-a-script-at-the-calculator-prompt)

**[Named RPN programs](programs.md)**

[Local variables and parameters](programs.md#local-variables-and-parameters) · [Conditionals](programs.md#conditionals) · [Multiple branches](programs.md#multiple-branches) · [Handling errors](programs.md#handling-errors) · [Loops](programs.md#loops) · [Algebraic functions](programs.md#algebraic-functions)

**[Interactive programs](interactive.md)**

[Program display](interactive.md#program-display) · [Single keys and timing](interactive.md#single-keys-and-timing)

**[Moving data between calculators](terminal-transfer.md)**

[Whole sessions](terminal-transfer.md#whole-sessions) · [Named objects](terminal-transfer.md#one-named-object) · [CSV and TSV](terminal-transfer.md#numeric-csv-and-tsv)

**[HP 48 User RPL files](transfer.md)**

[Command spellings](transfer.md#command-spellings) · [Transfer limits](transfer.md#transfer-limits)

See the [example programs](../examples/README.md) for runnable scripts and games.

## Cancelling an interaction

**Ctrl+G acts like Esc** in the desktop, TUI and interactive CLI.
Hints usually show Esc. Press either key once for the current interaction and
repeat to back out further. Neither key drops X, runs the draft or accepts a
model answer. At an empty calculator prompt the stack stays unchanged.

In the CLI and TUI, a yes/no question has its own input line. The capital
`N` in `[y/N]?` means **No** is the default. Press Enter alone to decline,
or type `y` or `yes` and press Enter to approve.

```text
Discard draft?
[y/N]?
```

| Where you are | What one press does |
| --- | --- |
| Desktop keypad | Cancel a pending shift or mode first, then unfinished entry |
| Terminal prompt | Clear a single line immediately. Confirm before discarding a multiline draft |
| TUI selection, completion or search | Release the selection, dismiss suggestions or restore the original draft |
| Desktop help search or filtered TUI menu | Clear the filter before closing the menu |
| Matrix or statistics grid | Revert the active cell edit first, then discard the grid draft |
| Inspector or panel | Back out of the current view |
| Confirmation | Decline the proposed action |
| Program input or key wait | Cancel the program and roll back its calculation |
| Model setup or review | Leave setup with saved settings intact or discard the proposal |
| Model request | Stop waiting for the response |

The terminal clients distinguish a standalone Esc from the start of a key
sequence. Ctrl+G needs no such delay. In the TUI, **Alt+E** opens the
external editor at the main prompt and **Alt+Y** copies the expression in Results.
