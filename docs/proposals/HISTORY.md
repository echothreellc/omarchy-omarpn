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
- Read older contiguous histories. Save explicit numbers and the next number
  when deletion leaves gaps. Reset numbering when the tape becomes empty.
  Removing a row leaves the calculator stack and undo timeline untouched.
