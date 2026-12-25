# OmaRPN roadmap

Omarchy is the primary platform. Prioritize its desktop experience when planning
features and ports. Keep the compact keypad layout and visible stack depth as features are added.

## Next up

- [x] Add LAST X (`lastx` in the CLI) to recall the value of x before the last successful calculation.
- [ ] Let users tap a stack level to duplicate its value and long-press to copy, move, or delete it. Keep vertical scrolling and horizontal undo and redo gestures working.
- [ ] Include a full-precision view in the long-press menu so users can inspect a stored value without changing display settings.
- [ ] Compare randomized calculations with an independent high-precision implementation. Record the seed and inputs so failures can be reproduced.

## Statistics

- [x] Add a persistent single-variable dataset and 12 commands in the [CLI and GUI](README.md#statistics). Support data entry, removal, clearing, count, mean, total, extremes, and sample and population measures of spread.
- [ ] Add matrix values and extend the dataset to HP-style `ΣDAT` with multiple observations and variables. Compute statistics by column.
- [ ] Add `rclsig` (RCLΣ) to push a copy of the complete statistics matrix onto the stack without clearing it.
- [ ] Add `median` as an extension based on the HP 48G example program. Cover odd and even sample sizes.

## Other high priorities

- [x] Add searchable [CLI calculation results](README.md#calculation-results) with full-precision recall.
- [ ] Add searchable calculation history and full-precision result recall to the desktop app.
- [ ] Let users view, rename, and clear individual memory registers while keeping the A–F shortcuts.

## User-defined programs and functions

Follow HP User RPL conventions in the shared calculator engine. Named RPN
programs replace the proposed CLI aliases so both frontends can use the same
definitions. Start with stack operations and add mathematical functions later.

- [x] **1. [Named RPN programs](README.md#named-rpn-programs).** Store a sequence with `<< 3 ^ >> 'cube' sto` and run it by name. For example, `3 cube 4 square +` should return 43.
  - Store programs alongside named variables. Use `rcl` to retrieve a definition, `purg` to delete it and `vars` to list it. Protect built-in commands, constants and registers from name conflicts.
  - Persist definitions per session. Support CLI Tab completion, `help cube`, script files and `startup.rpn`.
  - Allow programs to call other programs. Bound recursion, preserve stored precision and operand types, and make each invocation one undoable step. Restore the entire calculator state on failure.
- [x] **2. [Local variables and parameters](README.md#local-variables-and-parameters).** Bind stack operands to local names with `->`. For example, `<< -> a b << a square b square + sqrt >> >> 'hypot' sto` should let `3 4 hypot` return 5.
- [x] **3. [Conditionals](README.md#conditionals).** Support `if … then … else … end` with an optional `else` branch.
- [x] **4. [Loops](README.md#loops).** Add `for … next` and `while … repeat … end` with safeguards against runaway execution.
- [x] **5. [Algebraic functions](README.md#algebraic-functions).** Support equation-based definitions such as `'cube(x)=x^3' define` and evaluate algebraic expressions with `eval`.
- [ ] **6. Desktop browser and editor.** Let users inspect, edit and run saved programs and functions from the GUI.

### HP User RPL compatibility

Prioritize program execution, native syntax and the remaining loop forms before
Phase 5. Keep each invocation undoable as a single step, share execution limits
across nested calls and roll back the call on unhandled errors.

- [x] **Program execution.** Let `eval` execute a program on the stack. After defining `cube`, `3 cube rcl eval` should return 27. Preserve fraction-to-decimal conversion.
- [x] **Native syntax.** Accept `« … »` and `→` alongside `<< … >>` and `->` for programs and local bindings.
- [x] **`for … step`.** Take a custom increment from the stack and support descending loops.
- [x] **`start … next`.** Repeat over a range without creating a named counter.
- [x] **`start … step`.** Support a custom increment without a named counter.
- [x] **`do … until … end`.** Run the body at least once and stop when the test returns a nonzero value.
- [x] **`iferr … then … else … end`.** Handle errors within a program, with an optional success branch.
- [x] **`case … end`.** Run the first matching branch and support a default action when no test succeeds.
- [x] **`same`.** Compare object types and contents for identity. Keep `==` for value equality.

## Optional MCP server

See the [MCP design proposal](proposals/MCP.md) for the architecture, tool interface, and transaction model.

Let an AI assistant use the running calculator through the Model Context Protocol (MCP). In shared mode, users can follow the calculation on screen, undo it, or continue by hand.

- [ ] Add an opt-in setting, off by default. Connect a separate MCP stdio bridge to the running app through a local Unix socket restricted to the current user.
- [ ] Expose tools to read the display, stack, and memory, send key sequences, evaluate RPN expressions, select the base and angle unit, and undo a calculation.
- [ ] Use the [shared calculator engine](DEVELOPMENT.md#building-another-frontend) and return stored values as full-precision strings alongside formatted display values and errors.
- [ ] Show an activity indicator during shared calculations. Apply each sequence as one undoable action and restore the prior state if any step fails.
- [ ] Offer an isolated mode with its own stack, registers, modes, and history so an assistant can calculate without touching the user's session.
- [ ] Limit tools to calculator operations. Exclude arbitrary code execution and unrestricted clipboard access.

## Accuracy and reliability

- [ ] Save calculator state incrementally so it can be recovered after a crash.
- [x] Preserve undo and redo history across interactive CLI restarts.
- [ ] Preserve desktop undo and redo history across restarts, including whole-number swipe boundaries.

## Everyday use

- [ ] Remember the previous window size.
- [ ] Support pasting multiple numbers onto the stack in order. Leave the stack unchanged if any value is invalid or the batch exceeds capacity.
- [ ] Add subtle visual feedback when values move between stack levels.

## Cross-platform support

See the [cross-platform proposal](proposals/CROSS_PLATFORM.md) for the architecture, effort estimates, and rollout plan.

- [ ] Evaluate macOS and Windows builds with the existing engine and QML interface.
- [ ] Prototype an iOS version and assess Android as a possible follow-up.

## Longer-term ideas

- [ ] Support exact rational arithmetic and fraction display.
- [ ] Add complex numbers.
- [x] Add [unit conversions](README.md#units) and dimensional arithmetic in the GUI and CLI.
- [ ] Add financial functions.

## Completed

### [v0.6.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.6.0)

- [x] Enter ordinary numbers in decimal in every base. Press **#** to enter a word. Use lowercase suffixes such as `#FFh` to specify a different input base.
- [x] Convert between ordinary numbers and words with **← #** and **→ #**. Mixed addition, subtraction, multiplication and division use the selected word size.
- [x] Use Boolean logic on ordinary numbers and bitwise logic on words.
- [x] Find **EEX** on **← .**, **UNDO** on **← x↔y** and **ROLL** on **→ x↔y**. Read the active shift beside the angle indicator.
- [x] Push Unix time in seconds with **← 0** or milliseconds with **→ 0**.
- [x] Press **?** to search the key reference for functions, worked examples and shortcuts.
- [x] Restore v0.5.0 sessions, including memory registers and unfinished entries.

### [v0.5.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.5.0)

- [x] Move Undo from right-shift EEX to left-shift EEX.
- [x] Move the optional [bar widget](https://github.com/echothreellc/omarchy-omarpn-plugin) and its tests to a separate repository.
- [x] Add BIN to the BASE menu and dim digits 2–9 during binary entry.
- [x] Add STWS and RCWS for 1–64-bit unsigned words. BIN, OCT, and HEX default to 64 bits and use integer division. Save the word size with the session.
- [x] Add a dedicated BASE key and a [programmer row](README.md#programmer-keys) for logic, shifts, rotations, masks, bit operations, and population count.
- [x] Move OVER, DROP, and % to left-shift 7, 8, and 9. Remove the quick actions from Settings and keep undo and redo available through gestures and shortcuts.

### [v0.4.1](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.4.1)

- [x] Publish immutable Arch packages and verify downloads before installation.
- [x] Add an optional Omarchy bar widget to launch OmaRPN and check its manifest, Marketplace compatibility, and launch behavior in CI.

### [v0.4.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.4.0)

- [x] Rename RPN Calc to OmaRPN and ship the launcher, executable, and Arch package as `omarpn`.
- [x] Import the previous session and settings on first launch while preserving the original profile.
- [x] Keep A–F visible on keys 1–6 and dim the letters outside HEX mode.
- [x] Add French and Spanish translations for the app, calculator errors, and launcher.

### [v0.3.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.3.0)

- [x] Add OCT, DEC, and HEX entry and display. Dim unavailable digits and preserve fractional values in decimal.
- [x] Make both the base and DEG/RAD indicators tappable. Show choices in the existing memory row and keep the indicators aligned as stack depth changes.
- [x] Leave an empty stack blank, ignore Enter at depth zero when idle, and identify missing X and Y values in errors.
- [x] Build, test, install, and launch native x86-64 and ARM64 packages in CI before publishing them with verified checksums.

### [v0.2.0](https://github.com/echothreellc/omarchy-omarpn/releases/tag/v0.2.0)

- [x] Separate the calculator engine from QML and add a headless CLI that accepts key presses and returns JSON display snapshots.
- [x] Explain division by zero, invalid logarithms, and other math errors while preserving the stack, unfinished entry, memory, and undo history.
- [x] Refine the keypad and shift highlighting, label X and Y, and show five stack levels by default with more visible in taller windows.
- [x] Add German, simplify settings, and choose the decimal separator automatically from the locale.
