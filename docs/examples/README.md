# RPN examples

## Hypotenuse

After running `bin/build`, try `build/omarpn-cli -f docs/examples/hypot.rpn 3 4`.
The [script](hypot.rpn) reads two side lengths from the stack and returns 5.
See [script arguments](../manual/scripts.md#pass-arguments-from-the-shell).

## Playable examples

See [Game ideas](../proposals/GAMES.md) for proposed games.

From the repository root, run `bin/build` once. Choose a game in a terminal.

```sh
build/omarpn-cli --file docs/examples/lunar.rpn
build/omarpn-cli --file docs/examples/watch.rpn
build/omarpn-cli --file docs/examples/echohunt.rpn
build/omarpn-cli --file docs/examples/fleet.rpn
build/omarpn-cli --file docs/examples/signallock.rpn
build/omarpn-cli --file docs/examples/rps.rpn
build/omarpn-cli --file docs/examples/tictactoe.rpn
build/omarpn-cli --file docs/examples/blackjack.rpn
```

Each file leaves saved sessions untouched. Game controls take a single
keypress. Press **Enter** to confirm a typed bet. **Esc** or **Ctrl+G** cancels the
running program during a key wait.

For replay, start `build/omarpn-cli --fresh --no-config` and load a game
with `/run docs/examples/lunar.rpn`, substituting the filename you want.
After a game ends, type its filename without `.rpn` to play again.
Use an empty stack to leave room for Blackjack's deck.

For HP 48 ASCII transfer, use the [User RPL translator](../manual/transfer.md#hp-48-user-rpl-files).
For example, `build/omarpn-cli --export-hp48 docs/examples/lunar.rpn > build/lunar.asc`
produces a single program. Evaluate it in an empty calculator directory.
Letter shortcuts use the HP alpha keyboard plane. For example, to quit
Fleet Command on the calculator, press **Alpha** then **Q**. The games
use the built-in display and keyboard commands. The CLI draws the border
around the display.

## [Lunar Descent](lunar.rpn)

Land at **3 m/s or slower**. You start 300 m up, descending at 18 m/s
with 68 fuel units. Press **0** to coast or **1–9** to burn for two
seconds. **Q** aborts. Watch the speed label switch from Down to Up
if you brake too hard.

Each setting spends that many fuel units per full turn and supplies
0.6 m/s² of upward acceleration per unit against 1.62 m/s² of gravity.
Settings 1 and 2 slow the increase in downward speed. Start at 3 or
higher to brake. A burn is capped at the remaining fuel. If fuel runs
out, the game calculates the rest of the free fall automatically.

The simulation checks the first surface crossing inside each turn.
A partial final turn consumes only the fuel burned before contact.
The display rounds the telemetry, while the unrounded impact speed
determines the result.

## [Fleet Command](fleet.rpn)

Sink the computer’s three ships before it sinks yours. Each side starts
with a random fleet on a 6×6 chart. Ships run across or down and occupy
three, two and two cells. They can touch. Seven hits win.

- On **TARGET**, press the row and then the column, both **1–6**.
  For example, **2** then **5** fires at row 2, column 5. No Enter needed.
- Press **0** to cancel a partial shot and view your **FLEET**. Press
  **0** again to return. Checking your fleet and repeating a shot cost
  no turn. **Q** ends the patrol.
- `.` marks untested water, `o` a miss, `X` a hit and `S` an intact ship
  segment. Enemy ships stay hidden until the final chart.

The right side shows each player’s hit count and last shot. For example,
`25 sunk` means the shot at row 2, column 5 finished a ship. The computer
fires once after each new shot unless you just won. It searches at random
and follows up hits on unsunk ships by trying adjacent cells.

## Nine Fathom Watch

[Play the RPN game](watch.rpn) with `build/omarpn-cli -f docs/examples/watch.rpn`.
In the TUI, enter `/run docs/examples/watch.rpn` from the repository root.
You have three torpedoes and 18 battery units. Hit the moving submarine
before it gets a lock on you. Take your time between keys. The contact
moves only when you commit a turn.

```text
NINE FATHOM WATCH 1
Sub 55 6fm  Ear E
Bat 17 Lock 2/6 T3
Fix 65 E 6fm
0 Quiet    1 Ping
2 Move     3 Dash
4 Depth 5 Fire Q Quit
```

**Read the chart.** Each digit runs from 1 to 9. Column comes first and
increases eastward. Row increases northward. You start at 55, six fathoms
deep. `Ear` gives the current compass bearing. `HERE` means the same square,
possibly at another depth. A ping gives a fix after the contact moves.
In the example it is at 65, heading east at six fathoms. It will be at 75
next turn. It travels one square per turn and reverses at the edge.
The heading in a fix always points toward its next square.

| Key | Action | Change to enemy lock |
| --- | --- | --- |
| 0 | Run silent and stay put | −2 |
| 1 | Ping for an exact fix | +2 |
| 2 | Move one square using 8 north, 2 south, 4 west or 6 east | −1 |
| 3 | Dash two squares with the same controls | +2 |
| 4 | Cycle depth from 6 to 9 to 3 fathoms and back to 6 | −1 |
| 5 | Fire. Enter the target column, then row. Match its depth and lead by one turn. | +2 |
| Q | End the patrol and reveal the final fix | No turn |

Each turn costs one battery unit, or two for a dash. Lock cannot go below
zero. A shot can travel up to three squares in a straight line, including
diagonals within that radius. Press **0** during course or aim selection
to cancel. Cancelled or impossible orders cost nothing. A direct hit wins
even on your last shot. Otherwise you lose at six lock points, zero battery
or zero torpedoes.

**Practice intercept.** Start `build/omarpn-cli --fresh --no-config` or
`build/omarpn-tui --fresh --no-config`. Enter `/run docs/examples/watch.rpn`
and press **Q** to leave the random patrol. Enter `5 5 1 0 6 nfPatrol` to
put the contact at 55 heading east. Press **1** to see the display above,
then **5**, **7**, **5** to score a hit. Try firing at 65 instead to see
why aiming at the last fix misses. Enter `watch` for a new random patrol.

## [Echo Hunt](echohunt.rpn)

Catch the glasswing before your lamp fades. A glasswing and a chasm
occupy two different random rooms. You start in safe room 1. Rooms 1–6
form one ring, rooms 7–12 form another. Each room connects to its two
neighbors and the matching room on the other ring, six numbers away.

```text
ECHO HUNT    Room 1
Light 14   Bolts 3
Go  1:6  2:2  3:7
Aim 4:6  5:2  6:7
Growl! Pit in 7
Find the glasswing
0 Scan      Q Quit
```

- **1–3** move through a tunnel. **4–6** fire a capture bolt through
  the corresponding tunnel. In the example, **1** moves to room 6
  and **4** fires into room 6.
- A growl means the glasswing is one tunnel away. A pit warning names
  the nearby chasm room. Entering either occupied room ends the hunt.
- **0** spends two light units to identify the glasswing's ring. In the
  example, a scan pointing to rooms 1–6 narrows the target to 2 or 6.
- Each move or missed shot costs one light. Hit the glasswing to win.
  Running out of light or bolts ends the hunt. **Q** quits.

## [Rock Paper Scissors](rps.rpn)

Press **1** for Classic or **2** to add Lizard and Spock. The computer
picks a random move each round. Press one key to play.

| Key | Move | Beats |
| --- | --- | --- |
| **1** | Rock | Scissors and Lizard |
| **2** | Paper | Rock and Spock |
| **3** | Scissors | Paper and Lizard |
| **4** | Lizard | Paper and Spock |
| **5** | Spock | Rock and Scissors |

Classic uses only the first three moves. The display shows the winning
rule after each round. Ties are counted separately. Press **Q** to finish
and see who won the most rounds, or **0** to reset scores and choose a
mode again. To replay from the calculator prompt, type `rps`.

## [Signal Lock](signallock.rpn)

Recover a four-digit code in **eight turns**. Each digit is **1–6** and
may repeat. Press four digits to submit a guess automatically. Use
**Backspace** before the fourth digit to edit, or **Q** to reveal the
code and quit.

The last four guesses stay on the panel. **Hit** counts correct digits
in their exact positions. **Near** counts correct digits in other positions.
Each occurrence counts once. For a code of `1122`, guessing `1211` gives
one Hit and two Near matches.

Press **0** before typing a guess to reveal the sum of the hidden digits.
The hint costs one turn, stays visible and can be used once, before turn 8.

## [Tic-tac-toe](tictactoe.rpn)

Choose a mode at the opening menu. X moves first. Against the computer,
you play X and the computer plays O.

| Key | Mode | How it plays |
| --- | --- | --- |
| **1** | Two players | Take turns at the same keyboard. |
| **2** | Computer · Easy | O picks a random empty square. |
| **3** | Computer · Expert | O takes wins, blocks threats, and creates or defends forks. |

Choose an empty square with **1–9** or press **0** to quit from the menu
or during a game. The computer moves automatically.

```text
  1 | 2 | 3
 ---+---+---
  4 | 5 | 6
 ---+---+---
  7 | 8 | 9
```

In two-player mode, try **1, 4, 2, 5, 3** for a win across the top row. An occupied square
leaves the turn with the same player. The program stores X as 1, O as −1
and empty squares as 0. A row, column or diagonal wins if its sum is ±3.

A fork creates two winning threats in one move. Try opposite corners
**1** and **9** against Expert. O takes the center, then plays an edge
to force you to defend. When there are no tactics to play, O prefers the
center, then the opposite corner, another corner, and finally a side.

## [Blackjack](blackjack.rpn)

Start with **100 play chips**. Your balance carries into each new hand
until you cash out or lose your last chip. To start with a different
positive balance after loading the file with `/run`, enter `250 bjSession`
for 250 chips.

1. Type a whole-chip bet and press **Enter**. Use **Backspace** to edit.
   Zero and bets above your balance are rejected. **A** immediately bets
   everything, including any fractional chips.
2. Press **H** to hit or **S** to stand. Try to get closer to 21 than
   the dealer without going over. A natural or a total of 21 ends your turn.
3. Check the new balance and the change from the hand. Place another bet
   or press **Q** at the bet prompt to cash out. The final balance is
   returned to the stack. Running `blackjack` again starts a fresh game.

A win earns the amount you bet. A natural blackjack pays 3:2, so a
5-chip bet earns 7.5 chips. A loss costs the bet and a push leaves the
balance unchanged.

- The dealer's hidden card appears as `?`. A ten appears as `T`.
- Aces count as 11 when possible and 1 otherwise. Face cards count as 10.
- A two-card 21 is a natural blackjack. Two naturals tie. A tie is a push.
- The dealer draws below 17 and stands on all 17s, including soft 17.
- Each round uses one fresh 52-card deck. The program randomly selects
  a remaining card with `roll` and removes it. Suits don't affect scoring.
  Splitting, doubling down and insurance are unavailable.

These examples use [OmaRPN's programmable display and keyboard commands](../manual/interactive.md#single-keys-and-timing).
