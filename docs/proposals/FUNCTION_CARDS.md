# Interchangeable function cards

**Status** — Proposed for the desktop. No release assigned.

A function card supplies the six keys in the programmer row and their
lavender and cyan legends. Switching cards lets someone move from bitwise
work to statistics in the middle of a calculation without changing the
window size or losing a stack level. The idea takes inspiration from HP 48
expansion cards and customizable menus. Here a card is a keypad layout.

## What changes on screen

The A–F row stays available for registers, [VAR](VARIABLES.md#phase-2--direct-memory-access)
and existing menus. The row immediately below it changes in place.

```text
            Programmer                          Statistics
 A     B     C     D     E     F       A     B     C     D     E     F
BASE  AND    OR   XOR   SHL   SHR  →   Σ+    Σ−   MEAN  SDEV  VAR   ΣDAT
SIN   COS   TAN    √x    yˣ   1/x     SIN   COS   TAN    √x    yˣ   1/x
```

For example, type 42, drag the programmer row left, then tap Σ+. The drag
leaves 42 in the entry line. Only the tap adds the observation. Drag right
to return to Programmer. The stack's own swipe gestures still undo and redo.

## Moving between cards

| Action | Mouse or touch | Proposed keyboard shortcut |
| --- | --- | --- |
| Next card | Drag or swipe left across the row | Ctrl+PageDown |
| Previous card | Drag or swipe right across the row | Ctrl+PageUp |
| Choose by name | Right-click or long-press any key in the row | Ctrl+Shift+P |

- Cycle in a fixed order. The last card wraps to the first and vice versa.
  One completed gesture moves one card. A short tap still operates the key.
  Once a drag or long press takes over, releasing must never operate a key.
- Slide the row horizontally and briefly show the card name and position,
  such as **Statistics · 2 of 6**. Use an overlay so the stack and keypad
  stay put. Respect reduced motion and announce the selection to screen readers.
- Anchor a compact selector to the row. Check the active card and focus it
  on open. Use arrows and Enter, or tap a name. Escape or clicking outside
  dismisses the selector without changing cards. Restore calculator focus.
- Leave wheel and trackpad scrolling alone to avoid accidental changes.
- Check the proposed shortcuts against existing bindings, HP conventions,
  Omarchy and macOS before assigning them. Evaluate Command equivalents and
  access on keyboards without dedicated page keys. Keep shortcuts local to
  the calculator, so dialogs and text fields retain their navigation.

## Candidate layouts

Programmer is the default. These examples show unshifted faces in possible
cycling order. Each position can also have a lavender and a cyan action,
for up to 18 operations per card. Leave unused legends blank.

| Card | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | --- | --- | --- | --- | --- | --- |
| Programmer | BASE | AND | OR | XOR | SHL | SHR |
| Statistics | Σ+ | Σ− | MEAN | SDEV | VAR | ΣDAT |
| Financial | N | I% | PV | PMT | FV | AMORT |
| Scientific | SINH | COSH | TANH | LOG | LN | EXP |
| Stack | PICK | ROLL | OVER | DUP | DROP | ROT |
| Units | LENGTH | MASS | TEMP | SPEED | TIME | MORE |

Review each layout against available operations before shipping it. In
particular, distinguish statistical variance from the existing VAR softkeys,
check financial functions separately, and decide how unit categories open
the converter. Include only working cards in the cycle.

## State and compatibility

- Keep the [existing keypad](../manual/desktop.md#keypad) dimensions,
  two shift colors and 2nd behavior. Update all six faces, shifted legends,
  accessible names and actions together. Keep the current shift selection.
- Keep Ctrl+1 through Ctrl+6 bound to the programmer operations regardless
  of the visible card. Pointer and keyboard actions use the same calculator
  operations. Switching cards never executes an operation or changes the
  entry, stack, registers, variables, modes, history or undo timeline.
- Save the selected card by stable identifier in the desktop profile. Start
  older profiles and profiles with an unknown card on Programmer. Respect
  temporary windows and preview isolation. CLI and TUI sessions are unaffected.

## Suggested milestones

1. **Prove the row swap.** Start with Programmer and a second card using
   existing operations. Verify both shift layers and programmer shortcuts.
2. **Add navigation.** Implement gestures, the selector, keyboard access,
   wraparound, transition feedback and persistence. Test canceled gestures
   and switching during entry, with VAR active and with a shift selected.
3. **Qualify each card.** Check operations, labels and localization at
   292 × 440, 416 × 620 and a taller size in light and dark themes. Verify
   unchanged stack capacity, restart behavior and keyboard-only access.
   Update in-app help and the desktop manual as cards become available.

A later proposal could let users assign built-in operations, named variables
or stored programs to their own cards. Define recall and execution behavior
explicitly before supporting program assignments.
