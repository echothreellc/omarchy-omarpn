# Variables

Expose the existing named object store on the desktop. Keep the six register
shortcuts and the compact keypad. See [named variables](../manual/objects.md#named-variables)
and the [history browser](../manual/desktop.md#calculation-history).

## Phase 1 milestones

1. Align A–F with named storage in every client. A successful store consumes
   X and preserves LAST X. Recall pushes a copy. In older scripts insert
   `dup` before `stoA` through `stoF` wherever the calculation still needs X.
   Existing stored values need no conversion. Programs are never rewritten.
2. Support [individual history deletion](HISTORY.md) with stable result IDs.
3. Open Variables with Alt+M or the desktop menu. Filter alphabetically sorted
   names, keep their case and use Tab to reach the list and actions.
4. Order actions **Inspect**, **Store**, **Recall**. Confirm replacements.
   Delete a selected name immediately from the focused list. Delete in a
   text field edits text. Keep the existing validation of reserved names.
5. Reuse the inspector and desktop profile. Preserve typed objects through
   recall, undo, redo and restart. Keep terminal sessions separate.
6. Verify the desktop sizes, keyboard and pointer controls, translations,
   CLI scripts, TUI memory operations, older profiles and coverage.
7. Match the History toolbar with **Clear**, **Cancel** and confirmation.
   Clear all named objects in a single undoable operation.

## HP reference and scope

The [HP 48G/GX Pocket Guide, page 8](https://literature.hpcalc.org/community/hp48g-pg-en.pdf#page=8)
describes storing an object under a name and retrieving the object with RCL.
OmaRPN's A–F shortcuts supply the destination implicitly. Named targets keep
the existing syntax and case rules. Recall uses RCL semantics even for a
stored program. The browser never runs it. Directory navigation, arithmetic
stores and desktop program editing are outside this phase.

## Desktop interaction

Use **Alt+M** (Option+M on macOS) or **☰ → Variables**. This follows the
TUI memory shortcut. Desktop actions operate on named objects. The A–F keys
remain available directly on the keypad. See the [desktop manual](../manual/desktop.md#variables).

Search ignores case. Store preserves case and preselects the highlighted
name for editing. With no match, Store starts with the search text. Store
requires X or an entry in progress. A rejected name or canceled replacement
leaves X and the original variable intact. When Y is 3 and X is 7, storing
7 leaves 3 at X. Recall puts 7 above 3 again.

Inspect and Recall require a selection. Copy in the inspector returns to
that selection. Delete or Backspace in the focused list removes a name
immediately. The **Clear** button asks for confirmation and removes all
named objects, including programs and filtered-out names. Cancel preserves
the search and selection. Neither action affects registers, stack values
or results. Desktop undo can restore a single deletion or all cleared
variables in one step, including after a restart.

## Phase 2 — Direct memory access

Use the existing shift keys and the six softkeys so that storing a name,
recalling a value and calculating with several variables all work without
opening the browser. The key locations, completion and replacement prompt
are desktop extensions. The unshifted SPC and menu keep their usual actions.

| STO · ← SPC | RCL · → SPC | VAR · ← ☰ |
| --- | --- | --- |
| ![Store 6.25 as radius](../mockups/variables-sto.png) | ![Recall suggestions for ra](../mockups/variables-rcl.png) | ![First page of variable softkeys](../mockups/variables-var.png) |

### 2.1 Inline STO and RCL

- **STO** uses lavender. Press Left then Space or Ctrl+S. Enter a name and
  press Enter to move X into it. A second Enter confirms a replacement.
  Canceling or entering an invalid name leaves the original value and X intact.
- **RCL** uses cyan. Press Right then Space or Ctrl+R. Recall pushes the
  stored object, including its type and precision. A program stays a program.
  On macOS use Command instead of Ctrl for both shortcuts.
- Keep X visible above the prompt. Show up to three prefix matches with
  value previews, fewer when the window is short. Filter without regard to
  case. Preserve spelling on store. Use Up and Down to select, Tab to
  complete, Enter to submit or Esc to cancel. A tap selects and submits.
  The × and ↵ controls support cancellation and submission by touch.

### 2.2 VAR softkeys

Press Left then F12 or tap ← then ☰. Keep the stack and keypad dimensions.
Replace the six A–F labels with names in the browser's order. Use all six
slots for up to six variables. With seven or more, show five names plus
NXT. NXT wraps to the first page and the status line shows the current page.

```text
VAR 1/2     cost    dist    radius    rate    tax    NXT
VAR 2/2     total   width   year                     NXT
```

Tap a name to recall. Hover or hold for its full name and value. Shift left
then tap a name to open STO at the replacement confirmation. VAR stays
active across arithmetic and recall. Esc or another ← ☰ restores A–F.

Keyboard letters A–F activate the visible positions. In VAR, C selects the
third softkey. Use the COS button for cosine. E still starts an exponent
during number entry, and word entry keeps priority for hexadecimal digits.
The ordinary angle, base and 2nd menus temporarily take over the softkeys.
Alt+M still opens the full browser for inspection, deletion and clearing.

### 2.3 Verification

Try storing 6.25 in `radius` and 0.05 in `rate`. Recall by typing `ra` and
selecting `radius`. In VAR, tap `radius` twice and multiply to get 39.0625.
Check page wrap, canceled replacement, undo, invalid names, exact fractions
and the transition between six and seven names at each supported window size.
