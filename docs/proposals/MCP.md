# OmaRPN as a local MCP server

**Design proposal · Not implemented.** See the [roadmap](../../ROADMAP.md#optional-mcp-server) for tracking. The tool names, settings, and messages below are proposed interfaces.

An assistant could use the running calculator through the Model Context Protocol (MCP). In shared mode, you could watch each step, inspect the answer on the stack, undo the entire calculation, or pick up where the assistant stopped. In isolated mode, you could ask a question without exposing or changing your desktop session.

The [terminal story problem proposal](LLM.md#shared-restricted-calculation-api) shares the restricted evaluator for `calculate`. MCP retains its own session permissions and transaction model. Neither feature requires the other.

## A calculation from start to finish

Suppose you ask, “Use my calculator to find the hypotenuse of a right triangle with sides 3 and 4.” You have enabled shared access. The assistant reads the display and sees an empty stack, decimal mode, and revision 12. It calls `press_keys` with these arguments.

```json
{
  "mode": "shared",
  "expectedRevision": 12,
  "requestId": "triangle-1",
  "keys": ["3", "enter", "left", "sqrt", "4", "left", "sqrt", "+", "sqrt"]
}
```

The lavender shift turns the square root key into square. The display previews 9, then 9 and 16, then 25, then 5. The assistant receives a structured result.

```json
{
  "ok": true,
  "mode": "shared",
  "revision": 13,
  "result": "5",
  "stack": ["5"],
  "display": {"rows": ["5"], "depth": 1, "editing": false, "base": "DEC", "degrees": true},
  "error": null
}
```

One Undo returns to the empty stack. Alternatively, pressing ENTER and × by hand gives 25. The same arithmetic can be tried today in a separate [headless calculator](../development/DEVELOPMENT.md#building-another-frontend).

```sh
./build/omarpn-cli --keys 3 enter left sqrt 4 left sqrt + sqrt
```

## Architecture

```mermaid
flowchart TD
    Host["Assistant's MCP client"] <-->|MCP over stdio| Bridge["omarpn-mcp bridge"]
    Bridge <-->|Private Unix socket| Service["Session controller in OmaRPN"]
    Service <-->|Shared transaction| Desktop["Desktop Backend"]
    Service <-->|Per connection| Private["Isolated Backend"]
    Desktop <-->|CalculatorView| UI["Qt Quick keypad and stack"]
    Service -->|Activity and preview| UI
```

- **Bridge.** The MCP host launches a small stdio executable. It advertises tools, validates arguments, translates requests and responses, and handles cancellation. Reserve stdout for MCP messages. Keep diagnostics on stderr and omit calculator contents.
- **Running application.** The desktop process owns the socket, access policy, sessions, and transaction queue. It validates requests independently of the bridge and dispatches changes on the owning Qt thread. If the app is closed or access is disabled, report that condition. Never silently launch another calculator or switch modes.
- **Engine.** Use [Backend](../../src/backend.h) for every session. Resolve physical keys in [keypad.cpp](../../src/keypad.cpp) and keep all arithmetic in the existing MPFR engine. The bridge should have no dependency on QML, clipboard services, or simulated keyboard input.
- **Display.** [CalculatorView](../../src/calculatorview.cpp) already refreshes the GUI on `Backend::changed()`. Extend it to present temporary previews separately from committed state. The normal desktop input path continues to work when MCP is disabled.

The existing [CLI](../../src/cli.cpp) owns a separate calculator and prints JSON snapshots with `--keys`. Launching it for every request would lose state between calls and leave the desktop display untouched.

## Access and session lifetime

Proposed settings are **Off** (default), **Isolated only**, and **Allow shared access**. Require an explicit mode on each request. The app controls which modes are available.

| Behavior | Isolated | Shared |
| --- | --- | --- |
| Initial state | Fresh calculator for each bridge connection | Current desktop stack and modes |
| Stack, registers, and history | Private to that connection | Same as the user's calculator |
| Visible activity | Connection status only | Activity indicator and calculation preview |
| Lifetime | Discard on disconnect | Follow normal desktop session saving |
| Undo | Private history | One step per successful state-changing request |

Keep the socket in a user-only directory under `$XDG_RUNTIME_DIR`. Restrict the socket to its owner and check the connecting user's identity. If several calculators are running, require explicit instance selection. Never guess which stack to change.

Local transport still allows a connected assistant to receive sensitive numbers. Explain that shared access exposes stack contents and that the MCP host may send results to a remote model. Require separate permission to read shared memory registers, including through recall keys. Show active connections and provide a way to revoke access immediately.

## Proposed tools

| Tool | Purpose |
| --- | --- |
| `get_display` | Read the revision, formatted rows, entry, base, angle unit, shift state, and errors. |
| `get_stack` | Read stored values from bottom to top, with X last. Report unfinished input separately. |
| `get_memory` | Read permitted A–F registers at stored precision. |
| `press_keys` | Send an ordered array of physical key IDs using the same mappings as the GUI. |
| `calculate` | Evaluate an RPN token array such as `["3","4","+"]`. Push each numeric token once. Resolve operators through the engine. |
| `set_base` | Select BIN, OCT, DEC, or HEX explicitly. |
| `set_angle` | Select DEG or RAD explicitly. |
| `undo` | Reverse the last assistant transaction if it is still the latest change in this session. |

Use strings for all calculator values. Return canonical decimal values at the engine's stored precision separately from localized display text. For example, X may be stored as `"255"` and displayed as `"FF"`. Return `null` for a missing result and `[]` for an empty stack. Never infer a stored value by parsing a rounded display row.

Keep MCP evaluation on the `omarpn_core` API. Pass values and in-memory
state to the engine. Keep `Terminal::Workspace::submit()`, script loading,
session management and `completeInteractive()` outside the MCP interface.
Even suggesting a filename can disclose local directory contents.
The library boundary does not enforce OS permissions.

For `calculate`, use canonical decimal literals with a point separator regardless of the display base. Use `press_keys` for base-specific entry and shifted functions. Accept only supported calculator tokens. Do not evaluate scripts or expose arbitrary commands, filesystem access, desktop settings, or the system clipboard. Check the resolved action after each shift so aliases cannot bypass restrictions.

## Shared transactions and recovery

1. **Read.** Return a session revision with every snapshot. Require the current revision and a request ID for writes. Reject stale requests and refuse to take over unfinished manual input or a pending shift. Preserve the user's work.
2. **Stage.** Run the sequence against a private working copy. Validate each resolved action, enforce bounds on request size, steps, and execution time, and stop at the first error. Collect intermediate display snapshots for the visible preview.
3. **Preview.** Let Qt render intermediate steps without blocking its event loop. Keep a visible cancel control. If the user starts typing, cancel the preview and apply their input to the original stack.
4. **Commit.** Recheck the revision and access grant. Commit once, record one undo step, advance the revision, and return the committed snapshot. A read or no-op should leave history untouched.
5. **Recover.** On failure, cancellation, or disconnect before commit, discard the working copy and preview. Preserve the stack, entry, registers, modes, and both history branches. Return a stable error code, human-readable message, failing key index, and unchanged revision. For example, `["8","enter","0","/"]` fails with `division_by_zero` at zero-based index 3.

Serialize shared writes. Cache completed request IDs and results for a bounded period to avoid repeating a calculation after a lost reply. If the outcome is unknown after reconnecting, read the current state before retrying. An assistant must never undo a subsequent manual edit or another client's work.

## Implementation and verification

1. **Engine API.** Add a read-only snapshot of stored stack values and registers, structured errors, and a transaction API. Today's `rows()` and `memory()` return formatted strings. The existing `save()` and `restore()` methods serve session persistence and do not preserve undo history for rollback.
2. **Isolated prototype.** Connect the stdio bridge to the running app. Test protocol negotiation, request validation, disconnects, and isolation between simultaneous clients. Compare results with the CLI for identical key sequences.
3. **Shared mode.** Add the settings, connection indicator, previews, cancellation, and one-step undo. Test concurrent input, stale revisions, duplicate requests, denied memory access, and revocation during a sequence.
4. **Release checks.** Exercise the real Qt window and bridge together on x86-64 and ARM64. Verify exact returned strings for rounded fractions, large integers, HEX, and decimal-comma locales. Confirm that a failed sequence leaves the next manual Undo and Redo unchanged.

Before implementation, decide how the user approves individual clients, how long approvals last, and whether shared previews should pause between steps or offer a user-controlled step mode.
