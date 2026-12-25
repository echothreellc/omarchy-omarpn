# Complex numbers

[← Number bases and bit operations](bases.md) · [Manual](README.md) · [Real vectors and matrices →](matrices.md)

[Complex roots, powers and logarithms](#complex-roots-powers-and-logarithms) · [Complex trigonometry and hyperbolic functions](#complex-trigonometry-and-hyperbolic-functions) · [Desktop complex numbers](#desktop-complex-numbers)

Enter `(real,imaginary)` as one RPN token with no spaces. Use decimal points
inside the pair, even with a decimal-comma display. Signs and exponents work
in either coordinate, as in `(-.5,2e-3)`. Each pair takes one stack level.
Use `(0,1)` for the imaginary unit. The name `i` remains available for variables
and loops. Quote the whole calculation in a shell.

```sh
omarpn-cli '(3,4) (1,-2) /'      # (-1,2)
omarpn-cli '(3,4) dup conj *'     # (25,0)
omarpn-cli '2 (0,1) /'           # (0,-2)
```

| Operation | Input | Result |
| --- | --- | --- |
| Combine y and x | `3 4 r->c` | `(3,4)` |
| Split into y and x | `(3,4) c->r` | `3 4` with 4 on top |
| Real part | `(3,4) re` | `3` |
| Imaginary part | `(3,4) im` | `4` |
| Conjugate | `(3,4) conj` | `(3,-4)` |
| Negate | `(3,4) neg` | `(-3,-4)` |
| Square | `(3,4) sq` | `(-7,24)` |
| Reciprocal | `(3,4) inv` | `(0.12,-0.16)` |
| Magnitude | `(3,4) abs` | `5` |
| Principal angle | `deg (0,2) arg` | `90` |
| Unit direction | `(3,4) sign` | `(0.6,0.8)` |
| Polar display | `deg polar (1,1)` | `1.414213562 ∠ 45°` |
| Rectangular display | `polar (3,4) rect` | `(3,4)` |

Use `abs` and `arg` on complex numbers or unitless reals. The angle lies
in (−180°, 180°] in DEG, (−π, π] in RAD and (−200, 200] in GRAD. On the
negative real axis, `arg` returns the positive half-turn. At zero, `arg`
reports an undefined result. For nonzero complex z, `sign` returns z/|z|.
At the origin, `(0,0) sign` returns `(0,0)`.

OmaRPN's `polar` command selects polar display directly. Use `rect` to
restore the default. Both commands work on an empty stack, support undo
and persist in named sessions. Angle and precision changes redraw the
view. Continue to enter pairs as `(a,b)`. Copy, `:full` and `--full` always
return rectangular coordinates. The origin displays as `0 ∠ —`. If the
radius or angle exceeds the supported exponent range, the display falls
back to rectangular coordinates. JSON reports `complexMode` as `RECT` or
`POLAR` and keeps rectangular components in `typed`.

The Unicode commands `r→c` and `c→r` work too. Combine two unitless reals,
including fractions. Split, component access and conjugation require a pair.
Use `re(z)`, `im(z)`, `conj(z)`, `abs(z)`, `arg(z)` and `sign(z)` in quoted
expressions with a complex variable or parameter. The lowercase names
`re`, `im`, `conj`, `abs`, `arg`, `polar` and `rect` are reserved.

For `+`, `-`, `*` and `/`, a unitless real paired with a complex number has
imaginary part zero. Results stay complex even when that part is zero.
Numeric equality compares both coordinates, so `(2,0) 2 ==` returns 1 and
`(2,0) 2 same` returns 0. Ordered comparisons, real-only functions and
statistics reject complex inputs. A failed operation preserves the stack.

Each component keeps up to 64 significant decimal digits. Use `:full` or
`--full` for the stored pair. JSON keeps the formatted fields and adds
`typed` when complex values are present. Its `rows` map uses zero-based
indices into the displayed rows. For example, `omarpn-cli --json '(3,4)'`
includes `{"type":"complex","real":"3","imaginary":"4"}` at `typed.rows["0"]`.
Named values and reported registers use `typed.variables` and `typed.registers`.
Lists containing pairs include a zero-based `items` map. Only entries that
contain complex numbers appear in these maps.

## Complex roots, powers and logarithms

Use a pair to select complex arithmetic explicitly. For example, `-1 sqrt`
still gives a real-domain error, while `(-1,0) sqrt` gives `(0,1)`.

| Input | Result |
| --- | --- |
| `(-4,0) sqrt` | `(0,2)` |
| `(3,-4) sqrt` | `(2,-1)` |
| `(0,1) 4 ^` | `(1,0)` |
| `(3,4) -2 ^` | `(-0.0112,-0.0384)` |
| `(-4,0) 1/2 ^` | `(0,2)` |
| `(-8,0) 3 root` | `(1,1.732050808)` |
| `2 (0,1) ^` | `(0.7692389014,0.6389612763)` |
| `4 (0,2) root` | `(0.7692389014,-0.6389612763)` |
| `(0,0) exp` | `(1,0)` |
| `(-1,0) ln` | `(0,π)` to stored precision |

- `sqrt` returns the principal square root. Its real part is positive
  unless the result lies on the imaginary axis, where the imaginary part
  is nonnegative.
- Put the base on level 2 and the exponent or root degree on level 1.
  A complex value in either position selects the principal complex result.
  The other operand may be a unitless real, including an exact fraction.
  With two real inputs, `-8 3 root` still returns `-2`.
- For nonzero z, `z w ^` computes exp(w ln(z)) and `z w root` computes
  exp(ln(z)/w). The degree w must be nonzero. Both use the principal
  logarithm in radians in every angle mode. Each operation returns one
  value. Integer powers use direct multiplication, so powers of `(0,1)`
  stay exact.
- A zero exponent gives `(1,0)`, including for a zero base. For a zero
  base, positive real exponents or degrees give `(0,0)`, negative ones
  report division by zero, and a nonzero imaginary part in the exponent
  or degree gives an undefined result.
- `exp` takes the imaginary component in radians. `ln` returns the natural
  logarithm of the magnitude and the principal angle in radians, even in
  DEG or GRAD. Its angle lies in (−π, π]. The logarithm of zero is undefined.
- Both `sqrt` and `ln` have a branch cut along the negative real axis.
  On the cut they select the positive imaginary side. Just below the cut
  the imaginary part is negative. Noninteger powers and roots use the same
  choice of logarithm. For example, `(-4,0) 2 root` gives `(0,2)`, while
  `(-4,-1e-400) 2 root` gives `(2.5e-401,-2)`.

Use the same operations on complex variables in quoted expressions.
For example, `(-4,0) z sto 'sqrt(z)^2' eval` returns `(-4,0)`.

## Complex trigonometry and hyperbolic functions

Use a pair to keep the result complex. The circular functions take complex
angles in radians, and their inverses return complex angles in radians.
DEG, RAD and GRAD still control real trigonometry and the polar display.
Hyperbolic functions and their inverses are independent of angle mode.

| Input | Result |
| --- | --- |
| `deg 30 sin` | `0.5` |
| `deg (0,1) sin` | `(0,1.175201194)` |
| `(1,2) cos` | `(2.032723007,-3.051897799)` |
| `(1,2) tanh` | `(1.166736257,-0.2434582012)` |
| `(2,0) asin` | `(1.570796327,1.316957897)` |
| `(-2,0) acosh` | `(1.316957897,3.141592654)` |

The forward functions are `sin`, `cos`, `tan`, `sinh`, `cosh` and `tanh`.
The inverse functions return principal values. A branch cut marks where
the limiting values from opposite sides differ. OmaRPN stores zero without
a sign. On a cut it uses the limit from positive imaginary values for a
real-axis cut, or positive real values for an imaginary-axis cut.

| Inverse | Branch cuts for z = x + iy | Singular inputs |
| --- | --- | --- |
| `asin`, `acos` | Real axis beyond −1 and 1 | None |
| `atan` | Imaginary axis beyond −i and i | ±i |
| `asinh` | Imaginary axis beyond −i and i | None |
| `acosh` | Real axis below 1 | None |
| `atanh` | Real axis beyond −1 and 1 | ±1 |

The poles of `tan` are odd multiples of π/2 on the real axis. The poles
of `tanh` are odd multiples of π/2 on the imaginary axis. For example,
`pi 2 / 0 r->c tan` reports an error and leaves the pair on the stack.
Adding a small imaginary part moves off the pole, so
`pi 2 / 1e-90 r->c tan` gives `(0,1e90)`.

## Desktop complex numbers

Press **F7** or choose **☰ → Complex**. To enter 3 + 4i, press **3 Enter 4 F7**
and choose **R→C**. Use **F7** then **I**, or tap **i** in the menu,
to push the imaginary unit `(0,1)`. The shortcut is active only in this menu.

| Menu key | Action |
| --- | --- |
| **R→C** / **C→R** | Combine y and x into `(y,x)`, or split a pair with its imaginary part on top |
| **RE** / **IM** | Extract the real or imaginary part |
| **CONJ** | Negate just the imaginary part |
| **ABS** / **ARG** | Calculate the magnitude or angle in the current angle unit |
| **SIGN** | Return the unit direction, or `(0,0)` at the origin |
| **RECT** / **POLAR** | Select the display format. A check mark shows the current selection. |

For direct entry, press **F7** then **E** or tap **Enter complex number**.
Type the real part, press **Tab** or tap **⇥**, then type the imaginary
part. Both fields accept signed decimals, a point or comma as the decimal
separator, and scientific notation. For example, enter `-3,5` and `4e-2`
for `(-3.5,0.04)`. Entry is always rectangular. The heading shows the
selected display format.

Press **Enter** or tap **Enter complex number** to push the pair. If you
were entering a number, it goes below the pair. One undo restores your
previous entry. **Esc** or **Cancel** discards the editor fields.

The **RECT** indicator appears beside the angle unit when the stack contains
a complex number. **POLAR** stays visible even on an empty stack. Tap the
indicator and choose either format with the soft keys or **R** and **P**.

Narrow windows reduce the font size and then the displayed digits to keep
both components on one line. Widen the window to show more digits. With a
decimal comma, the stack shows pairs like `(1,25;-2,75)`. Copy still uses
full-precision rectangular coordinates like `(1.25,-2.75)`. Errors and
gesture or shift hints temporarily occupy the top stack row.

The [Stack Inspector](desktop.md#stack-inspector) shows both components, magnitude,
and angle in the current angle unit. The angle at the origin is undefined.
If a calculation exceeds the numeric range, you can still copy the
original components. For example, inspecting `(3,4)` in POLAR mode shows
a magnitude of `5` and copies the pair as `(3,4)`.

The existing **±** key negates both components. Try **F7 I** followed
by the lavender shift and **√x** to square i and get `(-1,0)`.
See [Complex numbers](#complex-numbers) for arithmetic and precision.

---

[← Number bases and bit operations](bases.md) · [Manual](README.md) · [Real vectors and matrices →](matrices.md)
