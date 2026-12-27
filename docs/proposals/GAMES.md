# Game ideas

These are candidates for future RPN examples. See [Playable RPN examples](../examples/README.md)
for games you can run today. Difficulty estimates cover the first playable
version.

- [Complex-number games](#complex-number-games)
- [Vector and matrix games](#vector-and-matrix-games)
- [Shared game controls and graphics](#shared-game-controls-and-graphics)
- [Other calculator games](#other-calculator-games)

## Complex-number games

These five ideas use [complex numbers](COMPLEX_NUMBERS.md).

| Game | Objective | Difficulty | Status |
| --- | --- | --- | --- |
| [Complex Golf](#complex-golf) | Reach a target in as few moves as possible | Low | Proposed |
| [Debris Navigation](#debris-navigation) | Pilot a ship through a debris field | High | Proposed |
| [Escape from Mandelbrot](#escape-from-mandelbrot) | Find points that survive an iteration limit | Medium | Proposed |
| [Fleet Triangulation](#fleet-triangulation) | Locate ships using bearings and distances | Medium | Proposed |
| [Complex Maze](#complex-maze) | Escape a maze using transformations | Medium | Proposed |

### Complex Golf

**Suggested first complex-number game.** Each hole gives you a starting point, a target,
a set of moves and a par score. Pick one operation per stroke. Finish the
course with the lowest total score.

Start with quarter-turns about the origin, reflection across the real axis
and translation by one unit to the right. Try these opening holes in the CLI.

| Start | Target | Par | One solution |
| --- | --- | --- | --- |
| `(2,3)` | `(-3,2)` | 1 | `(2,3) (0,1) *` |
| `(2,3)` | `(3,2)` | 2 | `(2,3) conj (0,1) *` |

The second hole teaches why order matters. Rotating first and then
reflecting lands at `(-3,-2)`.

**Calculator needs.** Complex arithmetic, conjugation, a short list of
holes, a move counter and single-key choices. Display the current point,
target and strokes. A small fixed course can work entirely as text.

**HP 48 check.** Use integer coordinates and verify exact landings,
stroke counts and replay on the same holes.

### Debris Navigation

Collect a beacon and reach the exit before fuel runs out. Each turn,
rotate the ship, thrust or coast. Turning changes the heading while
momentum carries the ship along its previous course.

**Math and calculator needs.** Store position, velocity and heading as
complex numbers. Multiply the heading by `(0,1)` or `(0,-1)` to turn.
Add thrust to velocity, then velocity to position. Use magnitude for
beacon range and check the entire path for collisions between turns.

**HP 48 check.** Start with a turn-based text grid. Test a fast crossing
of an asteroid and confirm that waiting for a key consumes no fuel.

### Escape from Mandelbrot

Choose a point on a small chart. Score a point if the orbit stays within
radius 2 for the round. Later rounds increase the iteration limit. Reveal
each guess and its escape time so players can explore the boundary.

**Math and calculator needs.** Start with `z = 0` and repeat `z = z² + c`
for the chosen point `c`. Stop when `abs(z) > 2` or the limit is reached.
Use a bounded loop and a chart of past guesses. Surviving a finite round
does not establish membership in the Mandelbrot set.

**HP 48 check.** Compare escape counts at simple points before trying
boundary cases. For `c = 1`, the orbit reaches 1, 2, then 5 and escapes
on step three. For `c = -1`, it alternates between -1 and 0.

### Fleet Triangulation

Locate hidden ships on a coordinate grid. Spend a turn taking a range
or bearing from a chosen point, or fire at a suspected location. Win by
finding every ship within the turn budget.

**Math and calculator needs.** Subtract the probe position from the target
and use `abs` for range or `arg` for bearing. Keep a log of clues for
triangulation. Start with one target per round so every clue refers to
the same ship. A probe on the target reports a hit before computing an
undefined bearing.

**HP 48 check.** Label the angle unit, test bearings in all four quadrants
and verify that the player's angle setting survives a round.

### Complex Maze

Reach the exit by choosing transformations that land on open cells.
A gate might allow only reflection, a quarter-turn or doubling. Show
the available moves before each turn. A blocked landing costs a move.

**Math and calculator needs.** Use complex multiplication, conjugation
and addition to transform the current coordinate. Store the map as rows
of text and check bounds before looking up a destination. Give each maze
a known solution and a restart key.

**HP 48 check.** Keep each map small enough to read with its move legend.
Replay the known solution and test blocked moves at the map edges.

## Vector and matrix games

Start with **two-axis landing** for vector motion and **shape matching**
for matrix multiplication. Both can use turn-based text displays. See the
[vector and matrix proposal](VECTORS_AND_MATRICES.md) for the arithmetic.

| Game or variant | Objective | Difficulty | Status |
| --- | --- | --- | --- |
| [Nine Fathom Watch](#nine-fathom-watch) | Intercept a moving submarine before it locks onto you | Medium | [Playable](../examples/watch.rpn) |
| Two-axis landing | Touch down on a narrow pad with fuel to spare | Medium | Proposed extension of [Lunar Descent](../examples/lunar.rpn) |
| Shape matching | Map a triangle onto its target within a move limit | Low | Proposed |
| Wind and putting | Sink a ball in as few strokes as possible | Low | Proposed variant of [Complex Golf](#complex-golf) |
| Grid switching | Turn off every cell | Low | Proposed |
| Debris clearing | Shoot obstacles and survive successive waves | Medium | Proposed variant of [Debris Navigation](#debris-navigation) |
| First-person maze | Find the exit from a wireframe corridor view | Medium | Proposed variant of [Complex Maze](#complex-maze) |
| Orbital rendezvous | Reach a stranded crew and match their velocity | High | Proposed |
| Resistor network | Tune a circuit to reach a target current | Medium | Proposed |
| Cushion shots | Pocket a ball after a required bank shot | Medium | Proposed |
| Cube rotations | Restore a single color to each face | High | Proposed |

### Nine Fathom Watch

**Playable in the CLI and TUI.** [Run a practice patrol](../examples/README.md#nine-fathom-watch)
or read the [RPN source](../examples/watch.rpn). Hunt a single contact on
a nine-by-nine chart. Passive sonar gives a direction. An active ping reveals
position, depth and course but makes your own boat easier to locate. Decide
when to creep, sprint, change depth or fire one turn ahead.

Use pairs of integer coordinates for position and velocity. Reflect the
patrol velocity at the chart edges. Classify the relative vector into eight
compass sectors by comparing component magnitudes with the tangent of 22.5°.
Test range with squared distance and resolve a shot after moving the contact.
Single-key input, local variables, random deployment and a seven-line display
keep the game entirely in User RPL.

**HP 48 check.** The ASCII transfer round trip is covered by the CLI tests.
For a [ROM check](../development/DEVELOPMENT.md#hp-48-transfer-checks), press
1 to ping, check the fix and lock meter, then use Alpha Q to leave. Try the
practice patrol and confirm a hit on turn two. Emulator and hardware play
have not been verified.

### Two-axis landing

Add lateral drift and steering to the existing descent. Each turn, choose
a thrust vector within the fuel budget. Add gravity and thrust to velocity,
then add the new velocity to position for a one-second step. Show altitude,
horizontal offset, both speeds and fuel. At ground crossing, check the
interpolated landing point and both speed limits. Vary gravity by level.

**HP 48 check.** Replay a vertical descent with zero drift, then try a
safe vertical speed with excessive lateral speed. Waiting costs no fuel.

### Shape matching

Show three labeled vertices and their targets. Apply the same matrix to
each vertex per move. Offer quarter-turns, reflections and scaling, then
unlock shears and a one-move challenge with a player-entered matrix.

Try a quarter-turn with `[[0 -1][1 0]] [3 2] *` to get `[-2 3]`. For an
opening puzzle, map `[3 2]`, `[1 0]` and `[0 2]` to `[-2 3]`, `[0 1]`
and `[-2 0]` in one move. Check all three labels before awarding a win.

**HP 48 check.** Fit the coordinate pairs and move count on one screen.
Test a rotation followed by a reflection in both orders.

### Course and navigation variants

- **Wind and putting.** Enter a shot vector. Advance the ball in fixed
  steps using wind and rolling resistance. Test each segment against walls
  and the cup. On the HP 48, cap steps per stroke and test a shot that
  crosses the cup between samples.
- **Debris clearing.** Rotate the heading with a matrix and add the ship's
  velocity to each projectile's launch vector. Track hits and waves on a
  text grid. On the HP 48, limit active shots and test a fast crossing.
- **First-person maze.** Store walls in a grid, rotate nearby wall endpoints
  into the player's frame and project them onto the screen. Clip segments
  before dividing by depth. On the HP 48, draw only nearby walls and check
  that four quarter-turns restore the view.

### More puzzles and simulations

- **Grid switching.** Toggle a selected binary matrix cell and its orthogonal
  neighbors. Scramble from an empty board with legal moves so every puzzle
  has a solution. On the HP 48, test corners and replay the scramble in
  reverse. A later hint solver could use elimination modulo two.
- **Orbital rendezvous.** Plan limited burns around a planet. Update velocity
  with inverse-square gravity along the inward unit vector. Show relative
  distance and speed. On the HP 48, bound simulation steps per turn and
  test a close flyby that is too fast for rescue.
- **Resistor network.** Choose resistors from a short list, build the node
  conductance matrix and solve for voltages to compute branch currents.
  On the HP 48, start with two unknowns and test a disconnected node
  without losing the player's choices.
- **Cushion shots.** Aim with a velocity vector. Use dot products with
  cushion normals for reflections and the line of centers for equal-mass
  ball collisions. On the HP 48, start with two balls and compare a
  straight hit with a glancing one.
- **Cube rotations.** Store each sticker's position and outward normal as
  integer vectors. Apply quarter-turn matrices to one layer at a time and
  display an unfolded net. On the HP 48, check memory use and verify that
  four identical turns restore every sticker.

## Shared game controls and graphics

**Proposed follow-up.** Keep the first examples playable with text and
single-key turns. Explore an optional desktop game view above the keypad,
with theme colors, keyboard and touch input. Keep game state separate from
the calculator stack and undo history. Store any high scores separately.

A later RPN graphics and input interface could let authors draw points,
lines and text and read game actions. Prototype directional controls on
4/6 and 8/2, primary and secondary actions on 5 and Space, Enter to start
or confirm and ON to pause or exit. Scope these bindings to the game view.
Check HP 48 key conventions and exit behavior before assigning shortcuts.
Document any desktop-only features and retain text controls for terminal
play where practical.

## Other calculator games

Five earlier ideas are already playable. Try [Lunar Descent](../examples/lunar.rpn),
[Echo Hunt](../examples/echohunt.rpn), [Signal Lock](../examples/signallock.rpn),
[Fleet Command](../examples/fleet.rpn) or [Rock Paper Scissors](../examples/rps.rpn).

| Game | Objective | Difficulty | Status |
| --- | --- | --- | --- |
| [Higher or Lower](#higher-or-lower) | Find a hidden number in seven guesses | Low | Proposed |
| [Five-Dice Scorecard](#five-dice-scorecard) | Make the most of five dice and a limited scorecard | Medium | Proposed |
| [Nim](#nim) | Take the last counter against a perfect opponent | Low | Proposed |
| [Digit Recall](#digit-recall) | Repeat a growing sequence of digits | Low | Proposed |
| [Reaction Timer](#reaction-timer) | Respond to a surprise signal as quickly as possible | Low | Proposed |
| [Orbital Trade Routes](#orbital-trade-routes) | Build a fortune within a fixed number of flights | Medium | Proposed |
| [Hangman](#hangman) | Uncover a word before running out of misses | Medium | Proposed |

### Higher or Lower

Pick a random integer from 1 to 100. After each guess, show the remaining
range and guesses left. Halving the range each turn guarantees a win in
seven guesses. Use random numbers, numeric input and comparisons.

**HP 48 check.** Test both endpoints and make sure an out-of-range guess
doesn't consume a turn.

### Five-Dice Scorecard

Roll five dice, choose which to keep and reroll up to twice. Spend one
unused scoring category each turn. A list of face counts supports scoring
and lets players weigh a guaranteed score against the odds of improving it.

**HP 48 check.** Page through the scorecard on the seven-line display.
Verify that a used category scoring zero stays distinct from an unused one.

### Nim

Choose one pile and remove any positive number of counters from it.
Whoever takes the last counter wins. Use lists for the piles and bitwise
XOR for a perfect opponent. From piles of 3, 4 and 5, reducing 3 to 1
leaves the other player a position with XOR zero.

**HP 48 check.** Verify conversion between pile counts and binary integers.
Test a winning move and a legal reply when the XOR is already zero.

### Digit Recall

Flash a sequence of digits one at a time, then clear the display and
ask the player to repeat it. Append one random digit after each success.
Use a list, timed display updates and single-key input to test memory.

**HP 48 check.** Check the timing with repeated digits. Leave a blank
interval between flashes so two identical digits are distinguishable.

### Reaction Timer

Wait a random interval, flash a signal and measure the delay until the
next keypress. Reject early presses and report the median of five trials.
Use `key`, `wait` and OmaRPN's millisecond clock, `tmsc`.

**HP 48 check.** Identify a calculator timing source and verify its units
and resolution before comparing scores across platforms.

### Orbital Trade Routes

Buy cargo at one port and sell it at another. Each flight costs fuel
and may trigger a random encounter. Use lists for prices and inventory,
and track net profit after expenses. Give the player a fixed flight budget
so a low-margin trip has a real opportunity cost.

**HP 48 check.** Keep prices in whole credits and verify cash, cargo
capacity and fuel after a purchase, a flight and a sale.

### Hangman

Choose a hidden word and reveal every occurrence of each correctly
guessed letter. Track distinct misses and show the letters already tried.
If string indexing proves awkward, store each word as a list of letters
and build the display from the revealed positions.

**HP 48 check.** Test alpha-key input, repeated guesses and a word with
duplicate letters. Keep the word and miss count visible together.

## Maintaining this list

Use descriptive working titles and avoid references to branded games.
For each new idea, include the objective, mathematics, calculator features,
HP 48 considerations, difficulty and status. When a game becomes playable,
link its instructions in [the examples guide](../examples/README.md).
Record [HP 48 transfer checks](../development/DEVELOPMENT.md#hp-48-transfer-checks)
separately so readers can tell which versions have been tested.
