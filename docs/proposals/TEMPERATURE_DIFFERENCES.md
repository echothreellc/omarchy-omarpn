# Temperature readings and differences

**Status** — Proposed, deferred from v0.10.0. No target release assigned.
All phases are open. Use `TEMP` for milestone commits, for example
`TEMP.2.1 Preserve temperature differences in stored values`.

## Why the distinction matters

A thermometer reads 20 °C in the morning and 30 °C at noon. The rise is
10 Celsius degrees, or 18 Fahrenheit degrees. A thermometer reading of
10 °C, however, is 50 °F.

The current CLI reproduces the problem with
`omarpn-cli '30_degC 20_degC - 1_degF convert'`. Subtraction gives
`10_degC`. Conversion then gives `50_degF` because the result carries no
indication that it measures a change. Converting an actual reading of
10 °C to 50 °F must continue to work.

Keep the [four temperature units](../manual/numbers.md) shared by all
frontends. Store whether a quantity is a **reading** or a **difference**
alongside its value and unit. Show Δ immediately before the unit of a
difference. A difference can be positive, negative or zero.

| Scale | Reading | Difference | Proposed portable difference literal |
| --- | --- | --- | --- |
| Celsius | 10 °C | 10 Δ°C | `10_delta:degC` |
| Fahrenheit | 18 °F | 18 Δ°F | `18_delta:degF` |
| Kelvin | 10 K | 10 ΔK | `10_delta:K` |
| Rankine | 18 °R | 18 Δ°R | `18_delta:degR` |

The earlier idea of adding `ddegC`, `ddegF`, `dK` and `ddegR` would double
the menu entries. A one-shot modifier keeps the catalog small. The kind
belongs to each quantity so both kinds can coexist on the stack. Changing
the display or reopening the calculator must never reinterpret a value.

## HP precedent and boundaries

- The [HP 48G Series User’s Guide, 10-10 through 10-12](https://www.hp.com/ctg/Manual/c00442262.pdf#page=128)
  uses context. Standalone scale conversions include offsets. Rates such
  as 25 °C/min convert by scale alone, giving 45 °F/min. Comparisons use
  temperature levels. Ordinary addition and subtraction have scale restrictions.
- HP provided **TDELTA** and **TINC** in Equation Library utilities.
  See the [48G/GX Pocket Guide, p. 70](https://literature.hpcalc.org/community/hp48g-pg-en.pdf#page=72)
  and the [48G operation index, G-48](https://www.hp.com/ctg/Manual/c00442262.pdf#page=528),
  which points to stack diagrams H-28 and H-29. Use these names for the
  two binary operations. Persistent Δ metadata, automatic inference,
  the entry syntax and the toggle are proposed OmaRPN extensions.
- [ΔLIST, G-24](https://www.hp.com/ctg/Manual/c00442262.pdf#page=504)
  computes successive list differences. Leave that spelling available for
  list operations. Avoid a generic unary `delta` command. The Δ glyph in
  this proposal is scoped to temperature entry and display.

## Proposed calculator behavior

In each row below Y is level 2 and X is level 1. Both operands are
consumed on success and one result returns at X. The examples describe
the proposed typed operations. Verify the HP command contracts in phase 1.

| Y | X | Operation | Result |
| --- | --- | --- | --- |
| 20 °C initial | 86 °F final | `tdelta` | 10 Δ°C |
| 86 °F initial | 20 °C final | `tdelta` | −18 Δ°F |
| 20 °C initial | 18 Δ°F change | `tinc` | 30 °C |
| 74 °F initial | −10 Δ°C change | `tinc` | 56 °F |
| 30 °C | 20 °C | `-` | 10 Δ°C |
| 20 °C | 10 Δ°C | `+` | 30 °C |
| 20 °C | 10 Δ°C | `-` | 10 °C |
| 10 Δ°C | 5 Δ°C | `+` | 15 Δ°C |
| 10 Δ°C | 15 Δ°C | `-` | −5 Δ°C |

**Order matters.** The proposed `tdelta` takes the initial reading first
and computes final minus initial in the initial scale. Ordinary subtraction
still computes Y minus X. `tinc` applies a signed change to the initial
reading. Use the explicit commands for mixed-scale inputs. Require a
marked difference for the increment in the typed form. Verify HP's
handling of unmarked increments before choosing any shorthand.

**Conversion.** For readings, convert through Kelvin with the existing
offsets. For differences, one Celsius degree equals one kelvin and one
Fahrenheit degree equals 5/9 kelvin. Apply the ratio of source to target
scale factors with no offset. A conversion target such as `1_degF`
selects the scale and the source supplies the kind. Thus the original
example should return `18_delta:degF`. Reject attempts to convert a reading
into a difference or vice versa by specifying a conflicting modifier.

**Compatibility decisions.** Preserve the current same-scale requirement
for ordinary temperature addition and subtraction initially. Allow
difference + reading to yield a reading. Reject difference − reading
and comparisons across kinds. Keep mixed-scale comparisons, products,
quotients, powers, dimension cancellation and compound rates under review
until their semantics are tested. Never silently discard the marker.
In particular, current `20_degC 10_degC +` yields `30_degC`. Decide how to
support existing scripts before rejecting two readings or interpreting an
unmarked operand as a change. Apply any physical lower bound only to
readings. Do not change existing negative-Kelvin input rules incidentally.

## Entry and display

In **Units → Temperature**, offer a single-use Δ toggle when attaching a
unit to a number. Keep the same four buttons in the same order.

```text
Temperature                  [ Δ ]
   °C       °F       K       °R

Temperature                  [✓ Δ]
  Δ°C      Δ°F      ΔK      Δ°R
```

Reset on successful attachment or cancellation. When converting an existing
quantity, show its kind and preserve it. Keep Δ visible in the stack,
inspection, history, registers and variables. Offer TDELTA and TINC in
the temperature menu without assigning another physical keypad key.

For CLI and TUI input, evaluate `10_delta:degC` as the canonical ASCII
form and `10_ΔdegC` and `10_Δ°C` as input aliases. Preserve the original
input in command history. Copy, export and machine output need an
unambiguous, re-readable form. These spellings are candidates pending the
parser and compatibility checks below.

## Phases and milestones

Each numbered milestone is a separate commit with its own regression
checks. Complete the exit check before enabling the next phase.

### Phase 1 — Verify HP behavior and compatibility

- [ ] **TEMP.1.1** Follow [command verification](../development/DEVELOPMENT.md#command-verification).
  Cite G-48 and H-28–H-29 in fixtures. Verify operand order, sign, output
  scale, arity and errors with unequal inputs in both directions. Check
  bare numbers, unmarked increments and symbolic forms separately.
  Record the calculator or emulator model for ambiguous cases.
- [ ] **TEMP.1.2** Audit names and syntax. Today `delta`, `tdelta` and
  `tinc` can all name variables. Check quoted names, case, programs,
  stored definitions, old sessions, imported objects and completion.
  Decide how existing names remain accessible before reserving anything.
- [ ] **TEMP.1.3** Freeze the arithmetic table, literal grammar, target
  semantics and migration plan. Record the current CLI examples as
  baselines. Resolve two-reading addition and the impact of changing
  subtraction on existing programs and serialized output.

**Exit check** — Publish verified examples, explicit extensions and a
compatibility decision for every changed behavior. Leave unsupported HP
overloads open.

### Phase 2 — Represent and convert differences

- [ ] **TEMP.2.1** Add the kind to the shared value model. Validate it
  against the unit and object type. Preserve it in equality, change
  detection, undo, redo, LAST X, registers, variables, lists and results.
- [ ] **TEMP.2.2** Version storage as needed. Round-trip desktop and
  terminal sessions, imports, exports and history. Load older temperatures
  as readings without guessing from past expressions. Reject malformed
  metadata without altering the live session.
- [ ] **TEMP.2.3** Implement scale-only conversion in the decimal engine.
  Test all 16 scale pairs, exact fractions, negative changes, zero,
  cancellation and full precision after repeated conversions.

**Exit check** — A reading and a difference with the same numeric value
and scale remain distinguishable after save, restore, copy and conversion.

### Phase 3 — Commands and arithmetic

- [ ] **TEMP.3.1** Implement the verified `tdelta` and `tinc` contracts
  in the shared engine. Register approved spellings, help and reserved
  names together. Check invalid inputs and recovery in programs.
- [ ] **TEMP.3.2** Infer differences from subtraction and propagate the
  kind through the approved arithmetic and comparison rules. Keep
  unsupported combinations explicit. Test ordinary minus independently
  of `tdelta` to catch reversed operands.
- [ ] **TEMP.3.3** Verify stack depth, register recall, LAST X, undo
  grouping and rollback. Invalid operations must preserve the complete
  stack, pending input, session and undo timeline.

**Exit check** — The opening example yields an 18 °F rise. Applying that
rise to 20 °C returns 30 °C. A 10 °C reading still converts to 50 °F.

### Phase 4 — Desktop, CLI and TUI

- [ ] **TEMP.4.1** Implement the approved literals in the shared parser.
  Cover CLI and TUI highlighting, Tab completion, help, algebraic and RPN
  input, scripts, clipboard, raw history and JSON round trips. Exercise
  malformed input with and without highlighting.
- [ ] **TEMP.4.2** Add the desktop toggle and temperature actions, keyboard
  navigation, accessible names and translations. Check one-shot reset,
  cancellation and conversion of an existing difference.
- [ ] **TEMP.4.3** Verify display and inspection across the three clients.
  Check terminal cell widths and narrow layouts, and test the desktop at
  292 × 440, 416 × 620 and a taller size in light and dark themes.

**Exit check** — Each client can enter, inspect, store, recall and convert
the same difference without losing its kind or adding unit catalog entries.

### Phase 5 — Restricted calculations and release qualification

- [ ] **TEMP.5.1** Preserve the current unsupported response for
  `temperature_interval` until restricted evaluation can validate typed
  results. Test “rose by 10 °C” versus “rose to 10 °C”, decreases and
  ambiguous questions. Keep consent, isolated preview, explicit acceptance
  and stale-target checks intact. Review MCP separately before widening
  its accepted units or operations.
- [ ] **TEMP.5.2** Add independent numerical references, old-profile
  fixtures and end-to-end checks. Run the test, coverage, numerical and
  sanitizer suites. Verify both terminal conversation suites actually ran.
- [ ] **TEMP.5.3** Update manuals, examples, migration notes, translated
  help and the roadmap for the selected release. Document any differences
  from HP behavior and publish tested command examples.

**Exit check** — All supported paths preserve the distinction. Unsupported
paths fail clearly without changing calculator state. Release timing remains
a separate decision.
