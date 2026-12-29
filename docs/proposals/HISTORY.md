# Desktop calculation history

History is a searchable paper tape of successful calculations. The desktop
profile saves complete results independently of stack undo and command history.
See the [desktop manual](../manual/desktop.md#calculation-history).

## Implemented behavior

- Open with Ctrl+F (Command+F on macOS) or the clock. Dim the clock when
  empty. Show the newest match selected at the bottom and scroll up for older results.
- Clicking selects. Tab focuses the list. Space inspects, Enter recalls and
  copying from the inspector returns to the selection. Disable actions without a match.
- In [Variables milestone 2](VARIABLES.md), Delete or Backspace in the focused
  list removes one result immediately. Keep the filter, select a neighbor
  and preserve the other result numbers across restarts. Editing search text
  never removes a result. Clearing the whole tape still requires confirmation.
- Both browsers use **Clear** followed by confirmation for the entire
  collection, including hidden matches. Cancel preserves the search.
  History deletion stays outside undo. Variables supports undo for both
  single deletion and clearing all names.
- Read older contiguous histories. Save explicit numbers and the next number
  when deletion leaves gaps. Reset numbering when the tape becomes empty.
  Removing a row leaves the calculator stack and undo timeline untouched.

## Milestones and checks

| Milestone | Delivered behavior |
| --- | --- |
| HISTORY.1.1 | Save the calculation and typed result after successful operations. |
| HISTORY.1.2 | Restore the last 100 results and support clearing the tape. |
| HISTORY.1.3 | Search by expression, value or exact result number using Find or the clock. |
| HISTORY.1.4 | Inspect, copy and recall at stored precision. |
| HISTORY.1.5 | Verify keyboard and pointer controls at minimum, default and tall sizes. |
| HISTORY.1.6 | Separate row selection from recall and return to the browser after copying. |
| HISTORY.1.7 | Place the newest match at the bottom and select it on open. |
| VARIABLES.1.2 | Delete a single highlighted result without confirmation. |

For example, deleting #2 from #1, #2, #3 leaves #1 and #3. Deleting #3
next and restarting still gives the next calculation #4. Typing #2 in
Find cannot recall a different value. The CLI and TUI keep their own
command histories and do not edit this desktop tape.
