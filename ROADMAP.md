# RPN Calc roadmap

Keep the compact keypad layout and visible stack depth as features are added.

## Next up

- [ ] Add LAST X to recall the value of x before the last successful calculation.
- [ ] Let users tap a stack level to duplicate its value and long-press to copy, move, or delete it. Keep vertical scrolling and horizontal undo and redo gestures working.
- [ ] Include a full-precision view in the long-press menu so users can inspect a stored value without changing display settings.
- [ ] Compare randomized calculations with an independent high-precision implementation. Record the seed and inputs so failures can be reproduced.

## Other high priorities

- [ ] Add a searchable calculation history with results that can be pushed back onto the stack at stored precision.
- [ ] Let users view, rename, and clear individual memory registers while keeping the A–F shortcuts.

## Accuracy and reliability

- [ ] Replace generic math errors with specific messages for division by zero, invalid logarithms, and other domain errors. Preserve the stack and unfinished entry on failure.
- [ ] Save calculator state incrementally so it can be recovered after a crash.
- [ ] Preserve undo and redo history across restarts, including whole-number swipe boundaries.

## Everyday use

- [ ] Make the DEG/RAD indicator tappable to switch angle modes.
- [ ] Remember the previous window size.
- [ ] Offer optional keyboard shortcut hints when hovering over keys.
- [ ] Support pasting multiple numbers onto the stack in order. Leave the stack unchanged if any value is invalid or the batch exceeds capacity.
- [ ] Add subtle visual feedback when values move between stack levels.

## Longer-term ideas

- [ ] Support exact rational arithmetic and fraction display.
- [ ] Add complex numbers.
- [ ] Add unit conversions.
- [ ] Support programmable keystroke sequences.
- [ ] Add financial functions.
