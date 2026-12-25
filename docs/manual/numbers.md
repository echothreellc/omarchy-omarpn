# Fractions, units and precision

[← CLI settings and sessions](sessions.md) · [Manual](README.md) · [Number bases and bit operations →](bases.md)

[Fractions](#fractions) · [Units](#units) · [Precision](#precision)

## Fractions

Enter a fraction as one CLI operand or paste it into the desktop calculator.
For example, `3/4 2/3 +` gives `17/12`. A separate `/` still divides y by x.
To get a fraction with the keypad, press **1 SPC 3 ÷ → 7** for `1/3`.

| CLI | Cyan shift | Example | Result |
| --- | --- | --- | --- |
| `toq` | **→ 7** (→Q) | `7.896 toq` | `987/125` |
| `toqpi` | **→ 8** (→Qπ) | `pi 2 / toqpi` | `π/2` |
| `eval` | **→ 9** (EVAL) | `1/8 eval` | `0.125` |

Fractions use [GMP](https://gmplib.org/) and reduce automatically. With a
fraction operand, addition, subtraction, multiplication, division, sign
change, reciprocal and square keep exact rational results. For example,
`1/3 1/3 + 1/3 +` gives exactly `1`. Numerators and denominators can each
have up to 256 digits. A zero denominator leaves the stack unchanged.
Compatible multiples of π also simplify, for example `π/2 3 *` gives `3π/2`.
Other operations such as trigonometry use the stored decimal value.

**→Q** and **→Qπ** look for a simple fraction of x or x/π using continued
fractions with denominators up to 1,000,000. A result that differs at stored
precision is marked **≈**. In that case, calculations, copy and **EVAL** use
the original decimal. Otherwise copy preserves the fraction. **EVAL** returns
the top value to decimal form. Stack levels, registers, named variables,
undo and saved sessions retain each value's representation independently.

## Units

Enter a number and its unit together with an underscore. In the desktop app,
press **F6** or choose **☰ → Units**. Choose a category and tap a unit to
attach it to x. If x already has units, the same action converts it. You can
also paste quantities such as `1/2_ft` or `9.81_m/s^2`.

`convert` takes the value from y and the target unit from x. The numerical
part of x is ignored. `ubase` expresses x in SI base units. Both commands
are available at the bottom of the Units menu.

| CLI expression | Result |
| --- | --- |
| `100_km 1_mi convert` | `62.13711922_mi` |
| `60_mph 1_m/s convert` | `26.8224_m/s` |
| `32_degF 1_degC convert` | `0_degC` |
| `2_ft 3_in +` | `27_in` |
| `12_m 3_s /` | `4_m/s` |
| `1_N ubase` | `1_kg*m/s^2` |

Addition and subtraction use x's unit. Products, quotients, squares and
reciprocals combine units. Dividing like dimensions cancels the units.
Use `*`, `/` and integer exponents from −12 to 12 (excluding zero) inside
unit expressions. Products and quotients group left to right. Quote a shell
argument containing `*` to avoid filename expansion.

Units are case-sensitive. You can enter `°F` for `degF` and `°C` for `degC`
in the CLI, scripts, program definitions and desktop paste. Keep the underscore,
as in `32_°F 1_°C convert`, which gives `0_degC`. Stored values, program
definitions, output and Tab completion use `degF` and `degC`.
Convert these offset scales to Kelvin before multiplication or division.
For addition or subtraction, first put both temperatures on the same scale.
US liquid measures are used except for `galUK` (imperial). `hp` is mechanical
horsepower, `cal` is the thermochemical calorie, and `u` denotes micro in the
listed symbols. Use one of these symbols or combine them into a compound unit.

| Category | Units |
| --- | --- |
| Length | `nm` `um` `mm` `cm` `m` `km` `in` `ft` `yd` `mi` `nmi` |
| Area | `mm^2` `cm^2` `m^2` `km^2` `in^2` `ft^2` `yd^2` `mi^2` `ha` `acre` |
| Volume | `cm^3` `m^3` `in^3` `ft^3` `mL` `L` `tsp` `tbsp` `floz` `cup` `pt` `qt` `gal` `galUK` |
| Mass | `ug` `mg` `g` `kg` `t` `oz` `lb` `st` |
| Time | `ns` `us` `ms` `s` `min` `hr` `d` `wk` |
| Speed | `m/s` `km/hr` `ft/s` `mph` `knot` |
| Temperature | `degC` `degF` `K` `degR` |
| Angle | `deg` `rad` `grad` `arcmin` `arcsec` |
| Force and pressure | `N` `kN` `lbf` `Pa` `kPa` `MPa` `bar` `atm` `psi` `torr` |
| Energy and power | `J` `kJ` `cal` `kcal` `Wh` `kWh` `W` `kW` `MW` `hp` |
| Frequency | `Hz` `kHz` `MHz` `GHz` |
| Electrical units | `A` `mA` `V` `mV` `kV` `ohm` `kohm` `F` `uF` `C` `H` |
| Other SI base units | `mol` `cd` |

### Angles

Use `deg`, `rad` or `grad` to set the mode for plain numbers and inverse trig results.
A right angle is 90 degrees, π/2 radians or 100 gradians.
An explicit angle overrides the mode for one `sin`, `cos` or `tan` operation.
For example, `rad 90_deg sin` returns `1` and leaves the calculator in RAD mode.

You can enter `_°`, `_′` and `_″` for `_deg`, `_arcmin` and `_arcsec`.
For example, `1_° 0_arcmin convert` returns `60_arcmin`, and
`1_′ 0_arcsec convert` returns `60_arcsec`.

## Precision

OmaRPN uses [GNU MPFR](https://www.mpfr.org/) for arithmetic and scientific functions, including roots, logarithms, and trigonometry. [GNU MPC](https://www.multiprecision.org/mpc/) provides complex trigonometric and hyperbolic functions and their inverses. The [math engine](../../src/decimal.cpp) uses round-to-nearest mode.

| Stage | Precision |
| --- | --- |
| Calculation | At least 512 bits of working precision (about 154 decimal digits) |
| Decimal storage | Up to 64 significant decimal digits for stack values, memory, copied results, and saved sessions |
| Display | 1–20 significant digits in Automatic mode, with 10 by default |

Try `1 Enter 3 /`. The default display shows `0.3333333333`, but the next operation uses all 64 stored digits. Changing the display precision never changes the value on the stack.

Each decimal operation rounds its result for storage, so subtracting nearly equal values can still lose precision. The supported decimal exponent range is −10,000 to +10,000. A result above this range reports overflow. A nonzero result too small to store reports underflow.

---

[← CLI settings and sessions](sessions.md) · [Manual](README.md) · [Number bases and bit operations →](bases.md)
