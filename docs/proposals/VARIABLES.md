# Variables

Expose the existing named object store on the desktop. Keep the six register
shortcuts and the compact keypad. See [named variables](../manual/objects.md#named-variables)
and the [history browser](../manual/desktop.md#calculation-history).

## Phase 1

1. Align A–F with named storage in every client. A successful store consumes
   X and preserves LAST X. Recall pushes a copy. In older scripts insert
   `dup` before `stoA` through `stoF` wherever the calculation still needs X.
   Existing stored values need no conversion. Programs are never rewritten.
2. Support deletion in the desktop calculation history with stable result IDs.
3. Open Variables with Alt+M or the desktop menu. Filter alphabetically sorted
   names, keep their case and use Tab to reach the list and actions.
4. Order actions **Inspect**, **Store**, **Recall**. Confirm replacements.
   Delete a selected name immediately from the focused list. Delete in a
   text field edits text. Keep the existing validation of reserved names.
5. Reuse the inspector and desktop profile. Preserve typed objects through
   recall, undo, redo and restart. Keep terminal sessions separate.
6. Verify the desktop sizes, keyboard and pointer controls, translations,
   CLI scripts, TUI memory operations, older profiles and coverage.

## HP reference and scope

The [HP 48G/GX Pocket Guide, page 8](https://literature.hpcalc.org/community/hp48g-pg-en.pdf#page=8)
describes storing an object under a name and retrieving the object with RCL.
OmaRPN's A–F shortcuts supply the destination implicitly. Named targets keep
the existing syntax and case rules. Recall uses RCL semantics even for a
stored program. The browser never runs it. Directory navigation, arithmetic
stores and desktop program editing are outside this phase.
