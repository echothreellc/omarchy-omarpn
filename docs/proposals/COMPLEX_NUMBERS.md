# Complex numbers

**Design proposal · Phases 1–5D complete.** Track progress in the [roadmap](../../ROADMAP.md#complex-numbers).

A complex number occupies one stack level. Enter it as a pair of real
coordinates, calculate with it like any other number and inspect its
magnitude or angle when needed. The CLI and desktop share one math engine.

## A quarter turn on the stack

Multiplying by the imaginary unit rotates a point 90° counterclockwise
around the origin. Start at 3 + 4i and take two turns.

```text
omarpn> (3,4)
X 1  (3,4)
omarpn> (0,1) *
X 1  (-4,3)
omarpn> (0,1) *
X 1  (-3,-4)
omarpn> abs
X 1  5
```

The point has moved to the opposite side of the origin. Its distance from
the origin is still 5. Four turns should recover the original pair exactly.

## Command conventions

Use the [HP 48G series complex menu](https://literature.hpcalc.org/community/hp48g-pg-en.pdf#page=20)
as a guide to names and stack behavior. Examples use lowercase CLI spelling.
The left operand is y and the right operand is x.

| CLI | Legend | Example | Result |
| --- | --- | --- | --- |
| `r->c` | R→C | `3 4 r->c` | `(3,4)` |
| `c->r` | C→R | `(3,4) c->r` | y = 3, x = 4 |
| `re` | RE | `(3,4) re` | 3 |
| `im` | IM | `(3,4) im` | 4 |
| `conj` | CONJ | `(3,4) conj` | `(3,-4)` |
| `abs` | ABS | `(3,4) abs` | 5 |
| `arg` | ARG | `(0,2) arg` | 90 in DEG, π/2 in RAD, 100 in GRAD |
| `neg` | NEG | `(3,4) neg` | `(-3,-4)` |
| `sign` | SIGN | `(3,4) sign` | `(0.6,0.8)` |

Accept `r→c` and `c→r` as well. Keep `i` available as a variable, including
in `for i` loops. Use `(0,1)` for the imaginary unit. Defer algebraic forms
such as `3+4i` until the parser can distinguish them from variable references.

## Implementation phases

### 1. Separate negation from sign (complete)

OmaRPN uses `neg` for negation and `sign` for the
[sign function](https://literature.hpcalc.org/books/hp48-handbook-ed1.pdf#page=184).
For real inputs, `-7 neg` returns 7 and `-7 sign` returns −1. Zero and
positive inputs give 0 and 1 respectively with `sign`. Both commands
also work in algebraic expressions.

The ± key, N shortcut and algebraic unary minus still negate. In
`--keys` mode the legacy physical key ID `sign` still invokes ±.
OmaRPN translates old uses of `sign` to `neg` when loading saved programs
and expressions. Update external scripts that used `sign` for negation
before running them again.

Phase 3 extends `sign` to return z / |z| for nonzero complex inputs.
Define `(0,0) sign` as `(0,0)` without dividing by zero.

### 2. Rectangular values and arithmetic (complete)

Store a tagged pair of real decimals. Keep the tag when the imaginary part
is zero. This lets the caller explicitly choose the complex domain.
Promote a real operand to `(real,0)` when paired with a complex operand.
Convert exact fractions at working precision. Initially reject words,
quantities and nested pairs as components.

- Parse `(a,b)` as one complete RPN token, allowing signs, decimal points
  and exponents. Keep `1,5` outside parentheses subject to existing entry
  rules. Use decimal points inside portable literals. Preserve argument
  commas in definitions such as `'diff(a,b)=a-b' define`.
- Start with construction, splitting, component access, conjugation,
  negation, `+`, `-`, `*`, `/`, `square` and `inv`. Check stack capacity
  before splitting a value. Preserve both operands on division by zero.
- Keep calculations in the math engine. Use MPFR at 512 bits or higher
  for each component. Keep rational intermediates exact with GMP through
  cancellation. Round each final component once to 64 significant
  digits. Apply the existing exponent bounds to each stored result.
  Use scaled division and magnitude calculations to avoid range errors
  from intermediate squares.
- Carry the pair through registers, variables, programs, `lastx`,
  `lastarg`, undo, redo, result recall and named sessions. Extend the
  existing serializer with a tagged value containing two decimal strings.
  Reject missing or invalid components before replacing live state.
- Use the canonical pair for copy, scripts, `/full` and `--full`. Preserve
  existing JSON display fields. Expose typed values with full-precision
  string components wherever structured values are returned.

Numeric equality compares both coordinates after promotion. `same` retains
type distinctions, so `(2,0) 2 same` returns 0. Reject ordered comparisons,
real-only tests and statistical observations with complex inputs.

### 3. Magnitude, direction and polar display (complete)

Implement `abs`, `arg` and complex `sign`. Use a two-argument arctangent
with the imaginary component first. Return the principal angle in
(−π, π] converted to the active angle unit. Choose +π on the negative
real axis. Treat `arg` at the origin as a domain error.

Use `polar` and `rect` to change the view of the same stored value. In DEG, `(1,1)` displays
approximately `1.414213562 ∠ 45°`. Changing angle mode or display precision
only redraws the value. Copy always preserves the rectangular coordinates.
Defer polar input syntax until it can share coordinate conventions with
[vectors](VECTORS_AND_MATRICES.md).

### 4. Roots, powers and scientific functions

#### 4A. Principal square roots, integer powers, exp and ln (complete)

Keep real calculations in the real domain by default. `-1 sqrt` retains
its current domain error. `(-1,0) sqrt` returns `(0,1)`. This makes the
choice explicit in a script without adding a global mode.

Start with principal square roots, integer powers, `exp` and `ln`.
Choose the square root with positive real part, or nonnegative imaginary
part when the real part is zero. The imaginary part of `ln` uses the
principal angle in radians regardless of display mode. Reject `ln` at zero.
Use integer exponentiation directly so `(0,1) 4 ^` gives `(1,0)`.

#### 4B. General powers and roots (complete)

Both commands use the [principal logarithm](../manual/complex.md#complex-roots-powers-and-logarithms)
when either operand is complex. The engine forms the reciprocal of a root
degree exactly with GMP. MPFR evaluates the phase in multiples of π to keep
axis-aligned results exact. Integer exponents retain the Phase 4A path.

In a local x86_64 comparison, GNU MPC 1.4.1 selected the expected side of
the negative real axis for a positive imaginary zero. At 512 and 1,024 bits,
converting the decimal pair (0.6,0.8) to binary before raising it to i left
a small nonzero imaginary part. The decimal pair lies exactly on the unit
circle. Computing its squared magnitude as a rational before taking the
logarithm preserves that property. Powers and roots continue to use GMP and MPFR.

#### 4C. Trigonometric and hyperbolic functions (complete)

GNU MPC evaluates [complex trigonometric and hyperbolic functions](../manual/complex.md#complex-trigonometry-and-hyperbolic-functions)
and their principal inverses. Complex angles use radians in all modes.
The engine supplies positive zeros on the cuts and recognizes stored
quarter turns before calling MPC to preserve exact zeros and poles.
Both Arch builds require `libmpc`.

### 5. Desktop entry and discovery

#### 5A. Complex menu (complete)

Open **☰ → Complex** or press **F6**. Combine two real levels with R→C
or press **I** in the menu to push the imaginary unit. The menu includes
component access, conjugation, magnitude, angle, direction and the
rectangular/polar selector. The keypad and shifted legends stay in place.

#### 5B. Stack display (complete)

Show RECT when the stack contains complex numbers and POLAR whenever
selected. Tap the indicator to switch formats. Fit both components to
the row width without changing stored values or clipboard precision.

#### 5C. Complex entry (complete)

**F6 → E** opens a rectangular editor with real and imaginary fields.
Both accept decimal points or commas and scientific notation. Use Tab
or the touch keypad to move between fields. Enter pushes the pair in
one undo step. Cancel preserves unfinished entry and the display mode.

#### 5D. Full-precision inspector (complete)

Press and hold a complex stack row to inspect it, or use **F11** to inspect x.
The inspector shows the stored coordinates, magnitude, and argument in
the current angle unit. Copy a single value or the rectangular pair
without modifying entry, stack, or history.

## Acceptance checks

| Input or action | Expected result |
| --- | --- |
| `(3,4) (1,-2) -` | `(2,6)` |
| `(3,4) (1,-2) /` | `(-1,2)` |
| `2 (0,1) /` | `(0,-2)` |
| `(3,4) enter conj *` | `(25,0)` |
| `(3,4) c->r r->c` | `(3,4)` |
| `(1e9000,1e9000) (1e9000,1e9000) /` | `(1,0)` |
| `(-4,0) sqrt` | `(0,2)` |
| `(-1,0) ln` | `(0,π)` to stored precision in every angle mode |
| Save `(1,1e-80)`, restart, recall and apply `im` | `1e-80` even at low display precision |

Test both sides of each branch cut with independent high-precision
references. Include cancellation, malformed literals, overflow, underflow,
a full stack during C→R and an invalid operation inside a program. Check
that errors preserve the stack, unfinished input, memory and undo history.
Run the engine suite and coverage checks for each implementation phase.

See [Phase 8 of the array proposal](VECTORS_AND_MATRICES.md#8-complex-vectors-and-matrices)
for complex vectors and matrices. DOT is bilinear, TRN takes the conjugate
transpose and ΣDAT remains real. See the [GX checks](VECTORS_AND_MATRICES.md#hp-48gx-checks).
