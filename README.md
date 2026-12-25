# OmaRPN

[![Build and test](https://github.com/echothreellc/omarchy-omarpn/actions/workflows/test.yml/badge.svg?branch=main)](https://github.com/echothreellc/omarchy-omarpn/actions/workflows/test.yml)
[![Core line coverage requirement](https://img.shields.io/badge/core_line_coverage-100%25_required-2e7d32)](DEVELOPMENT.md#building-and-testing)
[![License MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

OmaRPN by **Echo Three, LLC** is a compact scientific calculator for [Omarchy](https://omarchy.org/) with reverse Polish notation (RPN), a dual-shift keypad, and a scrollable 100-level stack.

**[Download latest release](https://github.com/echothreellc/omarchy-omarpn/releases/latest)** · [Install](#install-on-omarchy) · [CLI](#command-line-calculator) · [Bar widget](#omarchy-bar-widget) · [First calculation](#first-calculation) · [Keypad](#keypad) · [Keyboard](#keyboard) · [Development](DEVELOPMENT.md) · [Roadmap](ROADMAP.md) · [Report an issue](https://github.com/echothreellc/omarchy-omarpn/issues/new/choose)

<p align="center">
  <img src="docs/screenshots/preview-dark.png" width="320" alt="OmaRPN in Catppuccin with 35 highlighted below π, √2 and ⅓">
  <img src="docs/screenshots/preview-light.png" width="320" alt="The same stack and shifted key legends in Catppuccin Latte">
</p>

- **Keyboard and touch** — use shortcuts, tap the colored shift keys, or swipe to undo a whole number.
- **Scientific functions** — work with powers, roots, logarithms, trigonometry, and six memory registers.
- **[GNU MPFR](https://www.mpfr.org/) math engine** — calculate with at least 512 bits of working precision and keep up to 64 significant decimal digits per result.
- **Desktop integration** — follow the active Omarchy theme and resume your stack after closing the app.

## Install on Omarchy

Both **v0.7.0** Arch packages include the desktop app (`omarpn`) and the
command-line calculator (`omarpn-cli`). Choose the package matching `uname -m`.

| Architecture | Download |
| --- | --- |
| `x86_64` (Intel or AMD) | [Arch Linux package](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.7.0/omarpn-0.7.0-1-x86_64.pkg.tar.zst) |
| `aarch64` (ARM64) | [Arch Linux ARM package](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.7.0/omarpn-0.7.0-1-aarch64.pkg.tar.zst) |

Save the matching package and [SHA256SUMS](https://github.com/echothreellc/omarchy-omarpn/releases/download/v0.7.0/SHA256SUMS)
in `~/Downloads`. Keep the original filenames and leave the package compressed.

For additional verification before installing, use the
[GitHub CLI](https://cli.github.com/manual/gh_release_verify-asset) from
`~/Downloads` to confirm the package belongs to the release. If this
optional check fails, stop.

```sh
gh release verify-asset v0.7.0 "omarpn-0.7.0-1-$(uname -m).pkg.tar.zst" --repo echothreellc/omarchy-omarpn
```

Run the entire block. It checks only the package for your architecture and
requests administrator privileges only if verification succeeds.

```sh
(
  cd "$HOME/Downloads" || exit 1
  arch=$(uname -m)
  case "$arch" in
    x86_64|aarch64) ;;
    *) echo "Unsupported architecture" >&2; exit 1 ;;
  esac
  package="omarpn-0.7.0-1-$arch.pkg.tar.zst"
  digest=$(awk -v file="$package" '$2 == file { print $1 }' SHA256SUMS) || exit 1
  printf '%s  %s\n' "$digest" "$package" | sha256sum --check --strict - &&
    sudo pacman -U "./$package"
)
```

If checksum verification fails, stop and download both files again from the same release.

Press **Super+Space** and search for **OmaRPN**. Installation leaves Omacalc and your key bindings unchanged.

On Hyprland, the calculator requests a centered 416 × 620 floating window with seven visible stack levels at startup. **Super+T** toggles tiling. A taller window reveals more stack levels. Enlarging both dimensions scales the keypad and display together.

To uninstall the Arch package, run `sudo pacman -R omarpn`.

<details>
<summary>Build from source and install for your user account</summary>

Choose one installation method. A copy in `~/.local/bin` can take precedence over the Arch package.

```sh
sudo pacman -S --needed git base-devel cmake libedit gmp mpfr libmpc qt6-base qt6-declarative qt6-svg
git clone https://github.com/echothreellc/omarchy-omarpn.git
cd omarchy-omarpn
bin/build
```

Try `./build/omarpn` for the desktop or `./build/omarpn-cli '3 4 +'` for
the terminal. Install both for your account from the project directory.

```sh
cmake --install build --prefix "$HOME/.local"
```

</details>

<details>
<summary>Match the launcher icon to your Omarchy theme</summary>

After installation, run `omarpn-theme-icon` once as your regular user. It adds OmaRPN to your Papercraft and Arcade icon overlays. Omarchy redraws the tile, stack and return arrow from the theme background, foreground and accent even when the calculator is closed. The OmaRPN helper leaves custom icons and the previous RPN Calc icon in place.

The running calculator follows the palette automatically. The standalone launcher icon uses a slate background and cyan arrow.

</details>

## Command-line calculator

With the combined package or a standard source install, run `omarpn-cli`
to open the interactive calculator. Desktop and CLI sessions stay separate.

For a CLI-only source install, use CMake, a C++17 compiler, pkg-config,
Qt 6 Core, libedit, GMP, GNU MPC and MPFR 4.2 or later. The CLI runs without a graphical session.

```sh
cmake -S . -B build/cli -DOMARPN_BUILD_GUI=OFF
cmake --build build/cli
cmake --install build/cli --prefix "$HOME/.local"
```

With `~/.local/bin` on your PATH, try these calculations.

```sh
omarpn-cli 12 3 /                  # 4
omarpn-cli '5 fact'                   # 120
omarpn-cli '3 square 4 square + sqrt'  # 5
omarpn-cli '-2.5 100 *'           # -250
printf '12 3 /\n2 +\n' | omarpn-cli  # 6
```

Use `pi` (π), `tau` (2π), `euler` (Euler’s number), and `phi`
(the golden ratio) as operands. For example, `omarpn-cli 'tau 3 *'` gives
the circumference of a circle with radius 3. In `--keys` mode, `e` still
starts an exponent.

Each number pushes one operand. Use `dup` to copy the top object,
`sq` to square x and `rand` to push a random number strictly between 0 and 1.
`enter`, `square` and `random` are also accepted. On an empty stack `dup`
reports a missing operand and `enter` does nothing. Random sequences use
Qt’s random generator and do not reproduce the HP seed sequence.
For real x, use `neg` to negate x and `sign` to get −1, 0 or 1 according to its sign.
For example, `-7 neg` gives `7` and `-7 sign` gives `-1`. The keypad’s
**±** key still changes the sign, including during exponent entry.
In `--keys` mode, the legacy key ID `sign` still presses **±**.

Use `fact` to calculate the factorial of the top
value. It must be an integer from 0 through 4000.
Quote expressions containing `*` so the shell leaves it intact. Run
`omarpn-cli` in a terminal for a numbered stack with level 1 at the bottom.
Use **↑** and **↓** to recall commands across launches. Use **←** and
**→** to move the cursor, edit the line, then press **Enter** to run it.
Press **Ctrl+R** and type part of a command to search backward through
history. Press **Ctrl+R** again for an older match, **Enter** to run the
match, or **Ctrl+G** to cancel. Search includes saved commands unless you
started with `--fresh`.

Commands and control words are lowercase and case-sensitive. The register
commands keep their uppercase letters (`A` through `F` and `stoA` through
`stoF`). Only exact spellings are reserved, even inside single quotes.
For example, `pos` searches a list or string, while `POS` and `Pos` are
distinct variable names. Conversion commands accept both ASCII and Unicode
arrows (`->str` or `→str`, `str->` or `str→`, `->list` or `→list`, `list->` or `list→`).
Programs also accept `<< >>` for `« »`, `->` for `→`, and `!=`, `<=`, `>=`
for `≠`, `≤`, `≥`. All seven [games](docs/examples/README.md) use the Unicode spellings.

Press **Tab** to complete a command, constant, saved variable name or unit.
For example, type `49 sqr` and press **Tab** to complete `sqrt`, or type
`60_mp` and press **Tab** to complete `60_mph`. Matching is case-sensitive.
If several choices share a prefix, press **Tab** again to list them.
Type `help` to list commands or `help root` to see operand order and an example.
For `27 3 root → 3`, the rightmost input is x (3) and the number below it
is y (27). Results also show the top of the stack on the right.
Press **Tab** after `help sqr` to complete `sqrt`. From the shell, use
`omarpn-cli help sqrt` or `omarpn-cli --help sqrt`. Help leaves the stack
and undo history unchanged. Type `undo` to reverse a step or `quit` to exit.

Interactive output follows your terminal palette. Cyan marks the prompt,
stack levels and labels. Bold green highlights x and red marks errors.
As you type, the CLI highlights commands and program delimiters in cyan,
numeric literals in green, names and quoted text in yellow, and units in
magenta. Numeric literals include fractions, complex numbers, integer
words, vectors and matrices. The editor checks each array as a whole.
For example, `[[3][4]] qr` shows the matrix in green and `qr` in cyan.
A ragged matrix like `[[1][2 3]]` stays red until the rows have equal length.

Red also flags malformed numbers, unknown units and unexpected symbols.
A name can be a new variable, so its color does not imply it exists.
Highlighting leaves the input and history unchanged.

Run `omarpn-cli --no-color` or set `NO_COLOR=1` to disable colors.
One-shot commands, pipes, JSON, keypad mode and dumb terminals stay plain.

To inspect the calculator, enter a command at the prompt or put it at the end
of an expression. These commands leave stack values, registers and undo history intact.

| Command | Output |
| --- | --- |
| `stack` | Every occupied level, right-aligned up to 100, with `X 1` at the bottom and `Y 2` above it |
| `regs` | All six registers, A through F |
| `status` | Angle unit, base, word size, precision, stack depth, observation count and fit model |
| `vars` | Named variables and their values |

At the interactive prompt, use `:full` for a one-time view at stored precision.
For example, after `1 3 /`, type `:full` to see all 64 significant digits.
The next calculation uses your usual display precision.

| Command | Show at stored precision |
| --- | --- |
| `:full` | x only |
| `:full 2` | y, or use any occupied level number |
| `:full stack` | Every level, regardless of `stack_depth` |
| `:full regs` | Registers A–F |
| `:full vars` | Named variables |
| `:full results` | Saved calculations and their results |

These commands use the same formatting as `--full`. They leave the stack,
undo and redo, command history and saved results unchanged.

For example, `42 stoA` stores 42 in A and leaves it on the stack. Use `A` to
recall it or `regs` to see `A = 42` alongside the other registers. The same
pattern applies through `stoF` and `F`. With `--full`, all listed levels and
registers use stored precision. With `--json`, `regs` adds a `registers` object
to the snapshot.

Use `n pick` to copy level n to the top or `n roll` to move it there.
Both consume the depth before counting from x (level 1). For example,
`10 20 30 3 pick` leaves `10 20 30 10` on the stack. `1 pick` duplicates x
like `enter`, and `2 pick` copies y like `over`.

Use `lastx` to push a copy of x from just before the last successful
calculation or conversion. For example, `10 4 / lastx` leaves `2.5 4`,
so `*` returns 10. Repeated recalls, stack operations (including `clear`),
memory commands, mode changes and failed calculations leave LAST X intact.
Undo and redo restore it along with the stack. Before the first calculation,
`lastx` reports that no previous X value is available.

Use `lastarg` to recall all operands of that calculation in their original
order. For example, `10 4 / lastarg` leaves `2.5 10 4`. A following `-`
computes 10 − 4 and leaves `2.5 6`. For a unary operation such as `sqrt`,
`lastarg` and `lastx` both recall x. For `%`, `lastarg` recalls y and x even
though the calculation also keeps y. Recall is one undoable step and requires
room for every operand. Older sessions that saved only x recall just that
value until the next calculation.

The interactive CLI saves the stack, last operands, six registers, named variables, angle unit, number base,
and word size after each change. By default it keeps the last 100 command lines, skipping
consecutive duplicates. Type `history` for a numbered list or `history 10` for
the last ten commands. Numbers keep increasing during a session. After command
101, the list runs from 2 to 101. The history file stores only commands, so
the next launch numbers those same entries from 1 to 100. Listing history
leaves the stack and history unchanged.
By default the interactive CLI saves up to 100 calculator steps across launches.
Each change counts separately, so `10 4 /` takes three steps. After restarting,
`undo` restores 10 and 4. You can quit, reopen and use `redo` to divide again.
A new calculator change clears redo. Command history is separate, so even
after `clear`, previous values may still be recovered with `undo`.
The CLI stores its own state under `$XDG_STATE_HOME/omarpn-cli/` (default
`~/.local/state/omarpn-cli/`), separate from the desktop calculator.
Only one terminal can open each persistent session at a time, including the
unnamed session. Use a different name or `--fresh` in another terminal.
Close older CLI versions before managing their sessions, since those
versions do not check session locks.

At the interactive prompt, enter a shortcut on its own line to echo and run
a previous command. History records the expanded command. A failed lookup
leaves both the stack and history unchanged.

| Shortcut | Command to run |
| --- | --- |
| `!!` | Previous command |
| `!42` | Entry numbered 42 in `history` |
| `!-3` | Third most recent command |
| `!sin` | Most recent command starting with `sin` |
| `!?sqrt?` | Most recent command containing `sqrt` |

Run `omarpn-cli --fresh` to start empty without reading or writing either file.
One-shot calculations, pipes, `--json` and `--keys` always run in isolation.

Arguments and pipes print the final top value by default. A [program display](#program-display)
can replace it. Use `--full` for stored precision
or `--json` for a final display snapshot. A failed operation stops batch input
with exit status 1. In the prompt, the operands remain available for correction.

**Existing scripts** should add `--keys` to keep the original keypad and JSON
protocol. See [the command-line examples](DEVELOPMENT.md) for details.

### Real vectors and matrices

Enter an array on one line in the CLI or paste it with **Ctrl+V** on the
desktop. Each array occupies one stack level. A vector `[1 2]`, a row
matrix `[[1 2]]`, a column matrix `[[1][2]]` and a list `{ 1 2 }` are
four different values. Use `same` to compare both shape and contents.

```sh
omarpn-cli '[1 2] [[1 2]] same'                    # 0
omarpn-cli '[[1 2] [3 4]] data sto data rcl'       # [[1 2][3 4]]
omarpn-cli --full '[1/3 -2 4e-3] stoA clear A'     # [1/3 -2 0.004]
```

Use spaces between elements. Matrix rows can touch or have whitespace
between them. Each row must contain the same positive number of elements.
Arrays accept up to 1,024 real numbers in decimal or scientific notation
and exact fractions such as `1/3`. Cells count toward the 10,000-item limit
in a containing list. Each snapshot can hold 10,000 array cells across the
stack, registers, variables, statistics and last operands, counting copies. In programs,
each cell parsed from a literal costs one additional instruction. Reduced
integer fractions keep `/1` so they retain their exact type on copy.
Commands, units, binary words and complex pairs are invalid inside an
array. Use [matrix calculations and indexing](#matrix-calculations-and-indexing)
to work with individual elements.

Arrays work in RPN programs, named variables, registers A–F, saved results
and sessions. The CLI shows dimensions for arrays above 12 elements.
The desktop shows dimensions for long vectors and a
[matrix preview](#matrix-writer) for matrices.
Use `:full`, `--full` or the desktop Stack Inspector to see every element.
Copy preserves full precision and exact fractions. In JSON, `typed.rows`
uses zero-based keys. Each array has a type, shape and string values in
row order, for example
`{"type":"matrix","shape":[1,2],"values":[["1/3","2"]]}`.

#### Vector calculations

Use real Cartesian vectors. Addition, subtraction and `dot` require equal
lengths. For `cross`, enter two three-element vectors in **y × x** order.
Reversing them reverses the sign of the result. To use a 2D vector in a
cross product, supply zero as its third component.

| Operation | Input | Result |
| --- | --- | --- |
| Add | `[1 2 3] [4 5 6] +` | `[5 7 9]` |
| Subtract | `[4 2 -3] [1 5 6] -` | `[3 -3 -9]` |
| Negate | `[1 -2] neg` | `[-1 2]` |
| Scale | `[1 2 3] 2 *` | `[2 4 6]` |
| Divide by a scalar | `[2 4 6] 2 /` | `[1 2 3]` |
| Magnitude | `[3 4] abs` | `5` |
| Unit vector | `[3 4] enter abs /` | `[0.6 0.8]` |
| Dot product | `[1 2 3] [4 5 6] dot` | `32` |
| Cross product | `[1 0 0] [0 1 0] cross` | `[0 0 1]` |

Multiplication accepts a unitless real scalar on either side. For scalar division
the scalar must be x and nonzero. Use `dot` or `cross` for two vectors.
Products accumulate before rounding. Exact fractions work in vector
arithmetic, including `[1/3 1/2] [1 1] dot`, which returns `5/6`.
In programs each vector operation costs one extra instruction per component.

Pass vectors as arguments to functions or refer to stored vectors by name.
The lowercase command names `dot` and `cross` are reserved.

```sh
omarpn-cli "'magnitude(v)=sqrt(dot(v,v))' define [3 4] magnitude"  # 5
omarpn-cli "[1 2 3] u sto [4 5 6] v sto 'cross(u,v)' eval"      # [-3 6 -3]
```

#### Matrix calculations and indexing

For `y x *`, the columns of **y** must match the rows of **x**. The product
has the rows of y and the columns of x. A matrix times a vector returns
a vector. A matrix times a one-column matrix returns a one-column matrix.
Addition and subtraction require matching dimensions. A unitless real
scalar can multiply on either side. For scalar division, put the scalar in x. For a
[linear system](#determinants-inverses-and-linear-systems), put the coefficient matrix in x.

| Operation | Input | Result |
| --- | --- | --- |
| Matrix product | `[[1 2][3 4]] [[5 6][7 8]] *` | `[[19 22][43 50]]` |
| Matrix times vector | `[[1 2 3][4 5 6]] [1 0 -1] *` | `[-2 -2]` |
| Add | `[[1 2]] [[3 4]] +` | `[[4 6]]` |
| Subtract | `[[1 2]] [[4 1]] -` | `[[-3 1]]` |
| Negate | `[[1 -2]] neg` | `[[-1 2]]` |
| Scale | `2 [[1 2]] *` | `[[2 4]]` |
| Divide | `[[1 2]] 2 /` | `[[0.5 1]]` |
| Transpose | `[[1 2 3][4 5 6]] trn` | `[[1 4][2 5][3 6]]` |
| Identity | `2 idn` | `[[1 0][0 1]]` |
| Constant array | `{2 3} 7 con` | `[[7 7 7][7 7 7]]` |
| Reshape | `[1 2 3] {2 2} rdm` | `[[1 2][3 0]]` |
| Random array dimensions | `{2 3} ranm size` | `{ 2 3 }` |
| Read by row and column | `[[1 2 3][4 5 6]] {2 1} get` | `4` |
| Replace by position | `[[1 2 3][4 5 6]] 4 9 put` | `[[1 2 3][9 5 6]]` |

`size` returns a [list](#lists) of dimensions. Use `{n}` for a vector or
`{rows columns}` for a matrix. Dimensions and positions start at 1 and
must be integers. Matrix positions count across each row before continuing
to the next. For a vector, `2` and `{2}` both select the second element.

- `idn` takes a square matrix or a real size rounded to the nearest integer
  from 1 to 32. Halfway values round away from zero.
- `con` and `ranm` accept a dimension list or an array of the desired shape.
  `ranm` draws integers from −9 through 9. Zero has probability 10% and
  each other integer has probability 5%.
- `rdm` reads in row order and drops excess elements or pads with zeros.
- `get` and `put` preserve LAST X. A quoted name with `get` reads the stored
  element. With `put`, `trn`, `idn`, `con` or `rdm`, a quoted array name
  updates the variable in place and leaves no result. Use `rcl` for a copy.

```sh
omarpn-cli "[[1 2][3 4]] data sto 'data' {2 1} 99 put data rcl"  # [[1 2][99 4]]
omarpn-cli "'gram(m)=trn(m)*m' define [[1 2][3 4]] gram"        # [[10 14][14 20]]
```

In programs, matrix multiplication costs one extra instruction per scalar
product term. Constructors, transpose and componentwise calculations cost
one extra instruction per output element. Failed operations preserve the
stack and stored values.

#### Rows, columns and submatrices

Use one-based positions. In the examples, x is on the right.

| Operation | Input | Result |
| --- | --- | --- |
| Split into rows and push the count | `[[1 2][3 4]] ->row` | `[1 2] [3 4] 2` |
| Assemble columns | `[1 3] [2 4] 2 col->` | `[[1 2][3 4]]` |
| Insert before row 2 | `[[1 2][5 6]] [3 4] 2 row+` | `[[1 2][3 4][5 6]]` |
| Remove column 1 and return it in x | `[[1 2][3 4]] 1 col-` | `[[2][4]] [1 3]` |
| Swap rows | `[[1 2][3 4]] 1 2 rswp` | `[[3 4][1 2]]` |
| Multiply row 2 by 5 | `[[1 2][3 4]] 5 2 rci` | `[[1 2][15 20]]` |
| Add −3 times row 1 to row 2 | `[[1 2][3 4]] -3 1 2 rcij` | `[[1 2][0 -2]]` |
| Extract a rectangle | `[[1 2 3][4 5 6]] {2 2} {1 3} sub` | `[[2 3][5 6]]` |
| Replace a block | `[[1 2][3 4]] {1 2} [[8][9]] repl` | `[[1 8][3 9]]` |
| Read and advance | `[4 5] 2 geti` | `[4 5] 1 5` |
| Write and advance | `[4 5] 1 9 puti` | `[9 5] 2` |

`->row` and `->col` split in order. Reverse the arrow to assemble with
`row->` or `col->`. Both pairs also convert between vectors and scalars.
All outputs must fit on the 100-level stack.

`row+` and `col+` accept a matching vector or matrix block. Use the size
plus one to append. `row-` and `col-` cannot remove the last row or column.
Use `cswp` to swap columns. On vectors these commands operate on elements.
Line numbers and assembly counts round to the nearest integer.
`lastarg` recalls every operand, including all four inputs to `rcij`.

`sub` includes both opposite corners in either order. `repl` starts at the
upper left of the replacement area. The patch must fit and have the same
rank as the target. Both commands operate on arrays only. Use numeric
positions for vectors. Matrices also accept `{row column}` coordinates.

`geti` leaves the object, next index and retrieved item. `puti` leaves the
updated object and next index. Both accept lists, arrays and quoted names,
preserve the index format and wrap to the first element. Matrices advance
across each row. HP flag −64 for column traversal is unavailable.

#### Determinants, inverses and linear systems

To solve **Ax = b**, enter the right-hand side **b** first, then the
coefficient matrix **A**. Use `/` for a square system with a unique solution.
Use `lsq` for a least-squares fit, including rectangular or singular systems.

| Operation | Input | Result |
| --- | --- | --- |
| Determinant | `[[1 2][3 4]] det` | `-2` |
| Sum of diagonal entries | `[[1 2][3 4]] trace` | `5` |
| Inverse | `[[1 2][3 4]] inv` | `[[-2 1][1.5 -0.5]]` |
| Solve a square system | `[5 11] [[1 2][3 4]] /` | `[1 2]` |
| Solve two systems by column | `[[5 8][11 18]] [[1 2][3 4]] /` | `[[1 2][2 3]]` |
| Fit a line to three observations | `[1 1 4] [[1 0][1 1][1 2]] lsq` | `[0.5 1.5]` |
| Minimum-norm solution | `[3 3] [[1 0 1][0 1 1]] lsq` | `[1 1 2]` |

For an m × n coefficient matrix, supply an m-element vector or a matrix
with m rows. Each column represents one right-hand side. The result is
an n-element vector or a matrix with n rows, respectively. In the line
fit above, the result gives the intercept and slope. `lsq` minimizes the
residual length and chooses the shortest solution when several fit equally well.

`det`, `trace` and `inv` require a square matrix. A singular matrix has
determinant zero. Inverting it or dividing by it reports `Singular matrix`
and preserves the stack. Square solves use partial pivoting. All five
operations work with the stored numbers as exact rationals internally,
so a tiny nonzero pivot counts as nonzero. Decimal results round only
on output to the stack. Exact fraction inputs retain fraction results.

To check a solution, multiply by A and subtract b. For example,
`[[1 2][3 4]] dup [5 11] swap / * [5 11] - abs` returns `0`.
In algebraic expressions use `det(a)`, `trace(a)`, `inv(a)`, `b/a`
or `lsq(b,a)` with arrays stored as `a` and `b`.

#### Rank, conditioning and row reduction

Each command replaces the matrix in x with one result. The same commands
are available under **F9** and in expressions such as `'rank(a)'`.

| Operation | Input | Result |
| --- | --- | --- |
| Numerical rank | `[[1 2 3][2 4 6]] rank` | `1` |
| Condition number | `[[1 2][3 4]] cond` | `21` |
| Reduced row echelon form | `[[0 1 2][1 0 3]] rref` | `[[1 0 3][0 1 2]]` |

`rank` counts singular values greater than 10⁻¹⁴ times the largest singular
value. A zero matrix has rank zero. `rref` accepts rectangular and augmented
matrices and keeps the original shape. It treats entries at or below
10⁻¹⁴ of the largest absolute value in their **own column** as zero
before and after reduction. Both commands use the HP 48GX default
for flag −54. OmaRPN has no switch for that flag.

For example, `[[1 0][0 1e-15]] rank` returns `1`, while
`[[1 0][0 1e-15]] rref` returns `[[1 0][0 1]]`. The small entry is the
only nonzero value in its column. The direct solvers and `lsq` still use
exact rank decisions on the stored inputs.

`cond` requires a square matrix. It multiplies the maximum absolute
column sum of the matrix by that of its inverse. A large result warns
that small input changes may significantly affect the solution. A singular
matrix reports `Infinite result` and leaves the stack unchanged.

#### LU, LQ and QR decompositions

Each command replaces an m × n matrix A with three matrices. The
permutation matrix P lands in X. Use `stack` to see all three results.
Both dimensions must be at most 32 so each square factor fits in 1,024 cells.

| Command | Levels 3, 2, 1 | Reconstruction | Factor sizes |
| --- | --- | --- | --- |
| `lu` | L U P | PA = LU | All n × n, requires square A |
| `lq` | L Q P | PA = LQ | L m × n, Q n × n, P m × m |
| `qr` | Q R P | AP = QR | Q m × m, R m × n, P n × n |

`lu` pivots rows and puts the ones on the diagonal of U. For example,
`[[1 2][2 2]] lu` leaves `[[2 0][1 1]] [[1 1][0 1]] [[0 1][1 0]]`.
Some singular matrices still have valid factors. If a zero pivot would
require division by zero, as in `[[0 1][0 2]] lu`, OmaRPN reports
`Singular matrix` and preserves the stack.

`lq` pivots rows and leaves zeros above the diagonal of L. `qr` pivots
columns and leaves zeros below the diagonal of R. Both return a full
orthogonal Q, even for rank-deficient inputs. Signs and the order of
tied pivots can vary between implementations.

```text
[[3 4]] lq  →  [[-5 0]] [[-0.6 -0.8][-0.8 0.6]] [[1]]
[[3][4]] qr  →  [[-0.6 -0.8][-0.8 0.6]] [[-5][0]] [[1]]
```

#### Singular values and SVD

Use `svl` to get the singular values of a real matrix as a vector, largest
first. For an m × n matrix, the vector has min(m, n) entries, including
zeros. Unlike `rank`, `svl` keeps small values below the rank cutoff.
For example, `[[1 0][0 1e-15]] svl` returns `[1 1e-15]`.

Use `svd` when you also need the singular vectors. Both commands return
the same vector in X. The other two results follow the HP 48 stack order.

| Level | Result | Shape |
| --- | --- | --- |
| 3 | U, left singular vectors in columns | m × m |
| 2 | Vᵀ, right singular vectors in rows | n × n |
| 1 (X) | Singular values | min(m, n) elements |

For example, run `omarpn-cli '[[0 4 0][0 0 3]] svd stack'`.

```text
  3  [[1 0][0 1]]
Y 2  [[0 1 0][0 0 1][1 0 0]]
X 1  [4 3]
```

To reconstruct the input, place the values from X on the diagonal of an
m × n zero matrix. Multiply U by that matrix, then by the matrix at level 2
as returned. In the example, the diagonal matrix is `[[4 0 0][0 3 0]]`.
Signs can differ between calculators, and repeated or zero singular values
can give different orthonormal bases.

`svl` accepts matrices up to the 1,024-cell limit. For `svd`, both dimensions
must be at most 32 so the full orthogonal matrices fit.

#### Schur decomposition and real eigenpairs

These commands take a real square matrix A up to 32 × 32. In stack
examples, X is on the right.

| Command | Stack result | Meaning |
| --- | --- | --- |
| `schur` | Q T | A = Q T Qᵀ, with Q orthogonal |
| `egv` | V λ | Each column of V is a right eigenvector for the corresponding entry of λ |
| `egvl` | λ | The same eigenvalues in the same order, including repetitions |

For example, run `omarpn-cli '[[2 3][0 6]] egv stack'`.

```text
Y 2  [[1 0.75][0 1]]
X 1  [2 6]
```

The second column is the vector `[0.75 1]`. Multiplying it by A gives
`[4.5 6]`, which is six times that vector. To get only the eigenvalues,
use `[[2 3][0 6]] egvl` or store A as `mat` and evaluate `'egvl(mat)'`.

Eigenvalues follow the Schur order and can appear in any numerical order.
Each eigenvector has a component of maximum absolute value scaled to +1.
A defective matrix has fewer independent eigenvectors than eigenvalues
counted with multiplicity. For example, `[[1 1][0 1]] egv` returns
`[[1 1][0 0]] [1 1]`. The repeated column is intentional.

T is upper triangular except for real 2 × 2 diagonal blocks representing
complex conjugate pairs. For example, `[[0 -1][1 0]] schur` leaves
`[[1 0][0 1]] [[0 -1][1 0]]`. For such a pair, `egv` and `egvl` report
`Complex eigenvalues` and leave the stack unchanged.

### Complex numbers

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

#### Complex roots, powers and logarithms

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

#### Complex trigonometry and hyperbolic functions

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

### Script files

Save the following as `triangle.rpn`:

```text
#!/usr/bin/env -S omarpn-cli -f
# Find the hypotenuse
3 square
4 square    # second side
+ sqrt
```

Run `omarpn-cli --file triangle.rpn` to print **5**. The short form is
`omarpn-cli -f triangle.rpn`. With `omarpn-cli` on your PATH, the optional
first line also lets you run `chmod +x triangle.rpn` and then `./triangle.rpn`.

Scripts launched with `--file` start empty and share one stack across lines. Use the same
RPN expressions as at the prompt, without shell quoting. Blank lines are
ignored. A standalone `#` starts a comment through the end of the line.
Word literals such as `#FFh` remain valid. A program definition can span
multiple lines between `<<` and `>>` (or `«` and `»`). Put the name and
`sto` on the line with the closing delimiter. Errors in the definition
refer to its first line.

Only the final x is printed by default. End with `stack`, `regs`, `vars` or
`status` for a report. Use `--full` for stored precision or `--json` for a
single final snapshot. The first failed operation stops execution with exit
status 1 and a filename and line number on standard error. Running with
`--file` leaves saved sessions and history untouched.

#### Run a script at the calculator prompt

Use `:run PATH` to run a file on the current stack. For example, if
`double.rpn` contains `2 *`, try:

```text
omarpn> 21
X 1  21
omarpn> :run double.rpn
X 1  42
```

Relative paths start in the directory where you launched the CLI. You can
use `~/` or an absolute path. The rest of the line is the path, so enter
spaces without quotes. Only RPN expressions and reports run inside the file.
Shell commands and interactive commands such as `:run` and `quit` are unavailable.

Successful runs use the current session’s variables, registers and modes.
Each operation keeps its usual undo step. Command history records the
`:run` invocation and `results` records calculation lines. If the script
fails, the prompt reports the error and restores the calculator, undo/redo
and results to their state before the run.

### Startup configuration

The interactive CLI reads `$XDG_CONFIG_HOME/omarpn-cli/config` (normally
`~/.config/omarpn-cli/config`). The file is optional. Here are the built-in
defaults, with an example named session commented out:

```ini
# Display
color = auto
highlight = on
stack_depth = 10
precision = 10

# New sessions
angle = deg
base = dec
word_size = 64
# default_session = work

# History
history_size = 100
undo_size = 100
results_size = 100
```

Use one setting per line. A `#` starts a comment. Invalid settings produce a
warning with the file and line number. Other settings still apply.

- `color` accepts `auto`, `never` or `always`. The last enables colors even
  when `TERM` is unset. `--no-color`, `NO_COLOR` and `TERM=dumb` disable colors.
- `highlight` accepts `on` or `off`. Use `highlight = off` to keep colored
  prompts, results and errors while typing in plain text.
- `stack_depth` (1–100) sets how many levels appear automatically (default 10).
  With 17 levels, `⋮  7 more` appears above the top 10. Type `stack` to see
  every level or set `stack_depth = 100` to always show the full stack.
- `precision` (1–20) controls displayed
  significant digits. `--full` shows stored precision.
- `angle` (`deg`, `rad` or `grad`), `base` (`bin`, `oct`, `dec` or `hex`) and
  `word_size` (1–64 bits) apply to new sessions. Restored sessions keep
  their saved modes.
- `default_session` selects a [named session](#named-sessions). An explicit
  `--session NAME` takes precedence. `--fresh` uses the configured defaults
  without loading or saving a session.
- `history_size` (1–10000) limits command lines. `undo_size` (1–255) limits
  undo and redo steps combined. `results_size` (1–255) limits saved results.
  Lower limits can discard older entries when the files are next saved.

Use `--no-config` to skip this file. Combine it with `--fresh` for an empty
calculator with built-in defaults. Batch expressions, pipes, `--file`,
`--json`, `--keys` and the desktop app ignore this file.

### Multiline editing

At the interactive prompt, press **Enter** inside a program or an open
single-quoted expression to continue at `...>`. Nested programs work with
either `<< >>` or `« »`. Closing the outer program pushes a program object.
To store it immediately, include its quoted name and `sto` on the closing line.

```text
omarpn> « → a b
...>   « a sq
...>     b sq + sqrt »
...> » 'hypotenuse' sto
omarpn> 3 4 hypotenuse
X 1  5
```

End any calculation line with a backslash (`\`) to keep writing. For
example, enter `3 square \` and then `4 square + sqrt` to get 5.

While the continuation prompt is visible, enter a command on its own line.

| Command | Effect |
| --- | --- |
| `:show` | Review the lines entered so far. |
| `:back` | Remove the last line so you can replace it. Removing the first line returns to the main prompt. |
| `:cancel` | Discard the draft without changing the stack or history. |

Edit the current line as usual. Blank continuation lines are ignored.
The CLI joins completed lines with spaces and runs the command once.
Use **↑** to recall the whole command for editing. **Ctrl+D** on an empty
line exits without running the draft. Script files still use one command
line per submission.

### Configurable prompt

Add a `prompt` line to `~/.config/omarpn-cli/config` to choose what appears
before each command. Omit it to keep `omarpn>` or `omarpn[work]>`.

```ini
prompt = {session} [{angle} {base}] ({depth}) >
```

In an empty session named `work`, the prompt follows your calculations.

```text
work [DEG DEC] (0) > 3 4 +
X 1  7
work [DEG DEC] (1) > rad
X 1  7
work [RAD DEC] (1) >
```

| Field | Value |
| --- | --- |
| `{session}` | Active name, `(unnamed)` or `(fresh)` |
| `{angle}` | DEG, RAD or GRAD |
| `{base}` | BIN, OCT, DEC or HEX |
| `{depth}` | Total stack depth, even when `stack_depth` hides levels |
| `{word_size}` | Current word size in bits |

Mix fields with plain text or use a fixed prompt such as `prompt = >`.
The CLI adds a trailing space and applies your color settings. Braces
are reserved for fields. Unknown fields, control characters and empty
prompts trigger a warning and leave the previous setting in effect.

### Automatic startup script

To define variables at each interactive launch, save this example as
`~/.config/omarpn-cli/startup.rpn` (or `$XDG_CONFIG_HOME/omarpn-cli/startup.rpn`):

```text
# Standard gravity and speed of light
9.80665 gravity sto
299792458 light_speed sto
```

At the prompt, `gravity rcl` now pushes 9.80665. The file is optional and
uses the same [RPN script syntax](#script-files) as `:run`. It works with or
without a `config` file.

The script runs before the first prompt, after settings and any saved
session have loaded, and when you create a session with `:session new`. It runs for every named session and for `--fresh`.
Changes persist with the session unless you use `--fresh`. A line such as
`2 *` would double the restored x on every launch. Use `sto` to define
variables without leaving extra values on the stack.

If any operation fails, the CLI reports the file and line, restores the
pre-script state and continues to the prompt. If initialization fails during
`:session new`, the CLI keeps the original session active and cancels creation. Startup lines stay out of
`history` and `results`. Reapplying definitions that leave the calculator
unchanged preserves undo and redo history.

Use `--no-startup` to skip only the script or `--no-config` to skip both
startup files. Batch commands, pipes, `--file`, `--keys`, `--json` and the
desktop calculator never run the startup script.

### Named sessions

Start or resume a named session from the shell:

```sh
omarpn-cli --session work
omarpn-cli --session lab
omarpn-cli --list-sessions
omarpn-cli --list-sessions --json
```

The prompt shows the active name, for example `omarpn[work]>`. Each name
has its own stack, registers, variables, statistics, modes, last operands,
undo/redo, saved results and command history. Type `quit` and reopen the same
name to continue. Run `omarpn-cli --no-config` to open the original unnamed session even
when a default name is configured.

`--list-sessions` always prints `(unnamed)` first. It marks a configured
`default_session` with `(default)`. For example, with two saved names and
`work` configured as the default, the output is

```text
(unnamed)
lab
work (default)
```

Use `--list-sessions --json` in scripts. The first entry, `null`, represents
the unnamed session. A null `default_session` means no named default is set.

```json
{"default_session":"work","sessions":[null,"lab","work"]}
```

If the configured name has no saved directory, the listing marks it
`(default, not saved)` and JSON reports it only in `default_session`.
Listing never creates sessions or runs startup scripts. Add `--no-config`
to ignore the configured default.

Names are case-sensitive and contain 1–64 ASCII letters, digits, hyphens or
underscores. Start with a letter or digit. Named sessions live under
`$XDG_STATE_HOME/omarpn-cli/sessions/NAME/`. Use `--session` only at an
interactive terminal. You can combine it with `--full` or `--no-color`.
Use `--fresh` on its own for a temporary session.

#### Managing sessions at the prompt

Use `:session` to inspect your current calculator, or `:session list` to
see the stack depth, number of named entries and last modification time of
each session. An asterisk marks the active session.

| Command | Action |
| --- | --- |
| `:session` | Show counts, history limits, undo and redo depths and active modes |
| `:session list` | List the unnamed and named sessions |
| `:session new NAME` | Create a session with configured defaults and switch to it |
| `:session use NAME` | Switch to an existing session |
| `:session use` | Return to the unnamed session |
| `:session -` | Switch back to the previous session |
| `:session copy NAME` | Copy calculator state without history, leaving the current session active |
| `:session copy NAME --full` | Also copy command history, results, undo and redo |
| `:session rename NAME` | Rename the current named session |
| `:session delete NAME` | Delete an inactive named session after confirmation |
| `:session help` | Show these commands. `help :session` works too. |

For example, try a calculation in a copy and switch back to the original.

```text
omarpn[work]> 42
X 1  42
omarpn[work]> :session copy trial
Created session trial
omarpn[work]> :session use trial
Switched to session trial
X 1  42
omarpn[trial]> 2 *
X 1  84
omarpn[trial]> :session -
Switched to session work
X 1  42
```

Both copy modes include the stack, last operands, registers, variables,
programs, functions, statistics and modes. Changes to a copy are independent.
New sessions run `startup.rpn` unless disabled. Copying and switching to
existing sessions skip it. The display settings stay the same across switches.

**Tab** completes `:session`, its subcommands, existing names for `use` and
`delete`, and `--full` after a copy name. Switching reloads arrow-key recall,
**Ctrl+R**, history expansion and completion names. Loaded command history
starts at 1. Session commands stay out of the command history, results and
undo/redo. With `--fresh`, only session details and help are available.

A failed switch leaves the current session active. Creation, copying and
renaming refuse existing names. Delete requires `y` or `yes`. Press Enter
to cancel. **Deletion cannot be undone.** If you rename or delete your
configured default, update `default_session` to avoid recreating the old
name on the next launch.

See the [session management proposal](docs/proposals/SESSION_MANAGEMENT.md)
for locking, storage, failure handling and the three implementation phases.

### Calculation results

At the interactive prompt, use `results` to list saved calculations,
`results 10` for the ten most recent, or `results sqrt` to search expressions
without regard to case. For example, in an empty session:

```text
omarpn> 10 4 /
X 1  2.5
omarpn> 49 sqrt
Y 2  2.5
X 1  7
omarpn> results
    1  10 4 /  →  2.5
    2  49 sqrt  →  7
omarpn> clear
omarpn> 2 result
X 1  7
```

`2 result` pushes a copy of saved result 2 in one undoable step. You can
continue calculating on the same line, as in `2 result 3 *`. The value keeps
its stored precision, fraction, units and word type. Recalling a random
number gives you the original draw. Running a command again with `!2`
uses command history and evaluates it again.

By default the CLI keeps the last 100 results in its session file. Result numbers are
independent of `history` and stay the same across restarts. Each successful
calculation line saves its final x. Entering a value also counts. Failed lines,
reports alone, stack rearrangements, `undo`, `redo` and standalone result
recalls add nothing. Clearing the stack leaves results available. Use
`--fresh` to keep results local to a single run.

### Lists

Braces group values into one stack object. Lists can span lines and contain
numbers, fractions, units, words, strings, quoted expressions, programs and
other lists. For example, `{ 1 "red" { 2 3 } << 1 + >> }` has four items.
The program stays unevaluated. Items retain their full precision and type.
Lists can nest 16 levels deep and contain up to 10,000 items across all levels.

| Operation | Example | Result |
| --- | --- | --- |
| Pack the preceding n objects in stack order | `7 4 9 3 ->list` | `{ 7 4 9 }` |
| Unpack and leave the count on top | `{ 7 4 9 } list->` | `7 4 9 3` |
| Count top-level items | `{ 1 { 2 3 } } size` | `2` |
| Read a one-based position | `{ 7 4 9 } 2 get` | `4` |
| Replace an item | `{ 7 4 9 } { 2 } 8 put` | `{ 7 8 9 }` |
| Find the first exact match, or zero if absent | `{ 7 4 7 } 7 pos` | `1` |
| Join lists | `{ 1 2 } { 3 } +` | `{ 1 2 3 }` |
| Append or prepend a single object | `"a" { 2 } +` | `{ "a" 2 }` |

Both `get` and `put` accept an integer index or a single-item list.
Use a quoted global or local name to access a stored list directly.
Named `put` updates the variable and leaves no result.

```text
{ 0 0 0 } board sto
'board' 2 "X" put
'board' 2 get
```

The last line returns `"X"`. Both commands preserve LAST X.
Packing, unpacking, `size` and `pos` save the original x in LAST X.
Unpacking needs room for every item and the count on the 100-level stack.
For strings, `size` counts Unicode code points and `pos` finds a substring.

The Unicode spellings `→list` and `list→` also work.

### Strings

Double quotes put text on the stack. Single quotes still delimit algebraic
expressions and names. Spaces, `#`, and program commands inside a string
are literal. Use `""` for an empty string, `\"` for a quote and `\\` for a
backslash. OmaRPN accepts single-line strings without control characters,
up to 65,536 UTF-16 code units including quotes and escapes.

| Command | Effect | Example |
| --- | --- | --- |
| `→str` or `->str` | Convert x using the current display format. An existing string stays unchanged. | `42 →str` gives `"42"` |
| `str→` or `str->` | Consume a string and execute its contents as RPN. | `"7 3 -" str→` gives `4` |
| `+` | If either operand is a string and neither is a list, join y then x, converting the other operand as above. | `"Score: " 12 +` gives `"Score: 12"` |

The ASCII arrow spellings are OmaRPN aliases. Quote the whole expression in
a shell to protect both the double quotes and the redirection character.

```sh
omarpn-cli '<< "Player " swap + >> label sto "X" label'  # "Player X"
omarpn-cli '10 "3 -" str->'                             # 7
```

Use `str→` only with trusted text. It can change variables and calculator
modes. It shares program limits and exclusions, including the ban on
interactive commands and reports. A program literal becomes a program
object on the stack. Use `eval` to run that object. A failed conversion
restores the original string and calculator state. A successful conversion
is one undo step. Display rounding can lose digits in a string, so use
`lastx` to recover the original operand.

### Program display

Use the seven-line display to show a message or draw a board. Try this at
the interactive prompt, pressing Enter after each line.

```text
<< cllcd
" X | O | X" 1 disp
"---+---+---" 2 disp
" O | X | O" 3 disp
"---+---+---" 4 disp
"   |   | X" 5 disp
7 freeze >> board sto
board
```

```text
 X | O | X
---+---+---
 O | X | O
---+---+---
   |   | X
```

| Command | Stack effect and display behavior |
| --- | --- |
| `object line disp` | Consume both values and replace one line. Strings lose their outer quotes. Other objects use display formatting. Lines below 1 select the top, above 7 the bottom. |
| `cllcd` | Blank all seven lines without dropping any stack values. |
| `mask freeze` | Consume the mask and keep selected areas visible when the program returns. Use `7 freeze` for the whole display. |

Use unitless integers for line and mask. Add 1 for status (lines 1–2), 2 for stack
(lines 3–7) and 4 for the menu (unused in the CLI). Zero restores normal
output. Masks outside 0–7 select all areas. Each line fits 22 Unicode
characters. Longer lines show the first 21 followed by an ellipsis.

On a terminal, programs that use `disp` get a seven-line panel at `wait`,
`input` and `msgbox`. Each turn redraws the panel in place. Try
`omarpn-cli --file docs/examples/echohunt.rpn` and press **0** to scan.
Earlier shell output stays above the panel. The border uses the CLI label
color and remains visible with `--no-color` or `NO_COLOR`.

The panel needs at least 27 columns and 10 rows. On a narrow or dumb
terminal, or when the window size is unknown, updates print as plain text
with a blank line between turns. If the window changes size or a prompt
wraps, the next update starts below the previous one.

Direct `disp` and `cllcd` automatically hold the display. Inside a program,
use `freeze` before returning to show the final frame. A frozen stack area
replaces normal result output. Explicit reports such as `stack` still work.
The next interactive submission starts with a fresh display. Redirected
output contains only the final display. Sessions and undo history store
calculator values only.

With display output, `--json` and `--keys` snapshots keep `rows` for the
calculator stack and add `freeze` for the mask and `lcd` for the seven lines
(blank for hidden areas, or an empty list when no text area is frozen).

### Interactive programs

`input` and `msgbox` pause a running program for a terminal response.
Try these at the prompt.

```text
"Move (1–9)?" "5" input
"X wins" msgbox
```

- `"prompt" "initial" input` consumes both strings. Edit the initial
  text or press Enter to accept it. The cursor starts at the end.
  The result is one string, including any leading and trailing spaces.
  Use `""` for a blank starting value.
- `"prompt" { options } input` takes a nonempty list in place of the
  initial string. Options can appear in any order. The default is a blank
  line with the cursor at the end in insert mode.
- `"message" msgbox` consumes one string, displays up to 75 characters
  in the terminal and waits for Enter. It returns no value.

| List option | Effect |
| --- | --- |
| `"text"` | Start with this editable text. Supply at most one string. |
| `n` | Start at character n, counting from 1. Negative positions overwrite instead of inserting. Zero moves to the end. |
| `{ row column }` | Start at a one-based row and column. A negative row selects overwrite. Column zero moves to the end of that row. |
| `alg` | Request algebraic/program entry. The CLI already accepts program text. |
| `α` or `alpha` | Request alpha lock. Letters are always available on a terminal keyboard. |
| `v` | Check the reply as one or more RPL objects without executing them. On invalid syntax, edit the same text and try again. |

Give at most one cursor position. OmaRPN edits one logical line, counting
Unicode characters in rows of 22 for the two-number form. Positions past
the text move to its end. The flags are unquoted inside lists. You can
still use `v`, `alg` and `alpha` as variable names outside lists.

Try `"Move?" { "5" -1 v } input`. Press **9** and **Enter** to replace
the default and return `"9"`. The `v` flag checks syntax only. For example,
`1 0 /` is valid input and returns a string without performing division.
HP 48 export maps `alg`, `alpha` (or `α`) and `v` to `ALG`, `α` and `V`.

For example, this program draws a board, asks for a move and echoes it.
Press Enter after each line. Pressing Enter at the move prompt accepts 5.

```text
<< cllcd "1 2 3" 1 disp "4 5 6" 2 disp "7 8 9" 3 disp
"Move?" "5" input "You chose " swap + msgbox >> askMove sto
askMove
```

The CLI prints pending display lines before prompting, even without
`freeze`. Accepting input clears the program display. Responses are
literal text. A reply like `2 3 +` stays a string unless you explicitly
execute it with `str->`. Only execute trusted replies.

**Ctrl+G** cancels a prompt and rolls back the enclosing program, even
inside `iferr`. Undo and redo never repeat prompts. Replies stay out of
command history but can appear in saved stack values and results.

Prompts work at the CLI, in `:run` scripts, and with command-line
expressions or `--file` when both input and output are terminals.
Startup scripts may define interactive programs. Calling either prompt
during startup, in a pipe, with redirected input or output, or in
`--keys` or `--json` mode returns an error without reading a response.

### Single keys and timing

Try [Lunar Descent](docs/examples/lunar.rpn),
[Echo Hunt](docs/examples/echohunt.rpn), [Fleet Command](docs/examples/fleet.rpn),
[Signal Lock](docs/examples/signallock.rpn),
[Rock Paper Scissors](docs/examples/rps.rpn),
[Tic-tac-toe](docs/examples/tictactoe.rpn) or [Blackjack](docs/examples/blackjack.rpn).
See the [example guide](docs/examples/README.md) for controls and replay.

```sh
build/omarpn-cli --file docs/examples/lunar.rpn
build/omarpn-cli --file docs/examples/echohunt.rpn
build/omarpn-cli --file docs/examples/fleet.rpn
build/omarpn-cli --file docs/examples/signallock.rpn
build/omarpn-cli --file docs/examples/rps.rpn
build/omarpn-cli --file docs/examples/tictactoe.rpn
build/omarpn-cli --file docs/examples/blackjack.rpn
```

| Command | Stack effect |
| --- | --- |
| `key` | Poll once. Push 0 when idle. With a key, push the HP row-column code followed by 1. |
| `0 wait` | Consume 0, wait for a key without Enter and return its HP row-column code with the keyboard plane after the decimal point. |
| `-1 wait` | Same as `0 wait`. The CLI has no HP menu area to redraw. |
| `seconds wait` | Consume a positive duration and pause for that many seconds. Fractional seconds work. |

For example, run `"Press 1" 1 disp 0 wait stack` and press **1**.
The report shows `82.1`. Polling the same key with `key` gives `82 1`,
with 1 at level 1. Use `wait` to avoid exhausting the program instruction
limit in a polling loop. A wait prints pending display lines before it pauses.

| Terminal key | HP position | Plane |
| --- | --- | --- |
| 1–3, 4–6, 7–9 | 82–84, 72–74, 62–64 | 1 |
| 0, decimal point, Space, + | 92, 93, 94, 95 | 1 |
| Enter, Backspace, /, *, − | 51, 55, 65, 75, 85 | 1 |
| A–F, G–L, M–R, S–X, Y–Z | 11–16, 21–26, 31–36, 41–46, 52–53 | 4 uppercase, 5 lowercase |

**Ctrl+G** cancels a key wait. Unmapped keys are ignored. With no terminal,
`key` returns 0 and a blocking key wait fails without consuming script input.
Timed waits work in ordinary CLI runs, including pipes. The CLI rounds delays
up to milliseconds, with a maximum of 2,147,483,647 ms. Startup scripts,
`--json` and `--keys` disable all waits and report no pending key.

### HP 48 User RPL files

The CLI can translate a portable subset of User RPL without executing it.
Use lowercase commands in OmaRPN and the HP spellings in calculator files.
Both translation commands read one file and write to standard output. Run
these commands from the repository root after `bin/build`.

```sh
build/omarpn-cli --export-hp48 docs/examples/fleet.rpn > build/fleet.asc
build/omarpn-cli --import-hp48 build/fleet.asc > build/fleet-import.rpn
```

Export produces one HP 48 ASCII transfer object with the
`%%HP: T(3)A(D)F(.);` header and decimal character escapes. Use ASCII
transfer mode. A single program stays a program. A script becomes an outer
program that creates its named definitions and runs the script when evaluated.
The games store helper programs in the current calculator directory, so use
a fresh directory to avoid overwriting existing names.

Import reads that transfer format or a UTF-8 program with HP commands.
It writes an unevaluated program to stdout. Inspect the result before using
`eval` on trusted code. Neither translation opens a calculator session.
To play the imported copy of Fleet Command in your terminal, run

```sh
build/omarpn-cli "$(cat build/fleet-import.rpn)" eval
```

#### Command spellings

The two OmaRPN columns below produce the same exported commands. The
HP column shows the characters after decoding the ASCII transfer escapes.

| OmaRPN | ASCII alternative or alias | HP 48 |
| --- | --- | --- |
| `«` and `»` | `<<` and `>>` | `«` and `»` |
| `→` | `->` | `→` |
| `r→c` and `c→r` | `r->c` and `c->r` | `R→C` and `C→R` |
| `→str` and `str→` | `->str` and `str->` | `→STR` and `STR→` |
| `→list` and `list→` | `->list` and `list->` | `→LIST` and `LIST→` |
| `→row` and `row→` | `->row` and `row->` | `→ROW` and `ROW→` |
| `→col` and `col→` | `->col` and `col->` | `→COL` and `COL→` |
| `≠`, `≤`, `≥` | `!=`, `<=`, `>=` | `≠`, `≤`, `≥` |
| `dup` | `enter` | `DUP` |
| `rand` | `random` | `RAND` |
| `sq` | `square` | `SQ` |

Most other supported commands change case only. The exporter also maps
`sqrt` to `√`, `pi` to `π` and `purg` to `PURGE`. It strips script comments
and the shebang. Import normalizes spacing between tokens and uses the
first column above. For instance, `<< -> n << n square >> >>` comes back
as `« → n « n sq » »`.

#### Transfer limits

The translator supports the examples' arithmetic, stack, lists, strings,
real decimal vectors and matrices on one line, array commands, control flow, name operations and display commands. Use spaces between
tokens and ASCII letters and digits in names, starting with a letter.
It preserves name case and string contents. Use quoted targets for `sto`,
`rcl` and `purg`. Avoid names that match HP commands. For example, `POS`
is a valid OmaRPN variable but conflicts with the HP command, so export
rejects it. Use a name such as `cursorPos` instead.

Use `rect`, `abs`, `arg` and `sign` in portable programs. The OmaRPN display
command `polar` is unavailable in HP transfers.

Unsupported objects include units, exact fraction
literals, quoted algebraic expressions and strings with embedded escapes.
Binary objects, serial communication and arbitrary HP libraries are outside
the translator's scope. Names can refer to external definitions, so a
successful conversion alone cannot guarantee that a program will run.

### Named variables

Use `sto` to move the top value into a named variable, `rcl` to push a copy,
and `purg` to delete the variable. Type `vars` to list names and values in
alphabetical order. Try these lines at the interactive prompt.

```text
5 'radius' sto
vars
radius sq pi *
'radius' purg
```

The calculation gives `78.53981634`. To run it from a shell, use
`omarpn-cli "5 'radius' sto radius sq pi *"`. In JSON mode the
`variables` field lists the formatted values.

Names are case-sensitive. Start with an ASCII letter and use letters,
digits or underscores after it. For `sto`, `rcl` and `purg`,
OmaRPN also accepts an unquoted target name.
With or without quotes, names cannot be CLI commands, constants, `e`, or
registers `A` through `F`. Put the target immediately before `sto`, `rcl` or
`purg` in the same submission.

Storing again replaces the previous value. Named `sto` consumes the top
value, while `stoA` through `stoF` leave it on the stack. Variables retain
full precision and word type. Use `undo` to reverse a store or deletion.

### Named RPN programs

Store a sequence of operations under a name and use it inline at the prompt:

```text
omarpn> << 3 ^ >> 'cube' sto
omarpn> 3 cube 4 square +
X 1  43
```

You can also write `« 3 ^ » 'cube' sto`. HP’s `«`, `»` and `→` are
interchangeable with `<<`, `>>` and `->`, including in scripts. Keep spaces
around these symbols. Use [multiline editing](#multiline-editing) at the
prompt. Script files can span multiple lines inside a program too.
The calculator displays program delimiters and local bindings as `<<`,
`>>` and `->` in `rcl`, `vars` and `help cube`.

From a shell, quote the whole expression to protect the delimiters from redirection:

```sh
omarpn-cli '<< 3 ^ >> cube sto 3 cube 4 square +'
```

Programs use the current stack, modes and memory. Try `<< + 2 / >> avg sto`
followed by `10 20 avg` to get 15. A program can call another by name.
For example, `<< cube 2 * >> twiceCube sto` makes `3 twiceCube` return 54.
Calls look up the current definition at execution time. A bare name
evaluates its stored object. Numbers, strings and lists return their values,
programs run and expressions evaluate. A quoted name stays on the stack
until consumed. Use `rcl` to fetch an object without executing it.

```text
42 'score' sto
score 1 + 'score' sto
'score' eval
```

The last line returns 43. You can also evaluate an anonymous program with
`4 « dup * » eval` to get 16. Nested program objects stay unevaluated until
called, so `« « sq » 'power' sto 5 power » eval` returns 25.

| Command | Effect |
| --- | --- |
| `vars` | List programs and numeric variables together |
| `help cube` | Show the definition without changing the stack |
| `cube rcl` | Push the program itself onto the stack |
| `3 cube rcl eval` | Execute the recalled program on 3 to get 27 |
| `cube rcl backup sto` | Copy the program to another name |
| `cube purg` | Delete the definition |

When x is a program, `eval` removes it and runs that copy on the remaining
stack. Redefining or deleting the original name after `rcl` leaves the
recalled copy intact. A failed `eval` restores the program and its inputs.
Undoing a successful `eval` also restores both. Nested calls share the same
execution limits as calls by name. For fractions, `eval` still converts to
decimal, so `1/8 eval` returns 0.125.

Programs share the naming rules and storage of [named variables](#named-variables).
Storing a number or program under an existing name replaces its previous value.
Names complete with **Tab**. Definitions persist per session. Use
[`startup.rpn`](#automatic-startup-script) to define common programs on launch.
Script files can define and call programs too.

A successful call is one undo step. A failure restores the state immediately
before the call, including operands, registers, variables and modes. Earlier
operations on the same line remain in effect. A call can nest up to 32 levels
and execute up to 10,000 instructions before returning or accepting a key
through a blocking `0 wait` or `-1 wait`. Each such key starts a fresh
10,000-instruction allowance. Polling and timed delays do not reset it.
Each definition can contain
up to 10,000 tokens. Program bodies exclude reports,
interactive commands, `undo` and `redo`.

#### Local variables and parameters

Use `→` or `->` followed by parameter names and a delimited body. For example:

```text
omarpn> « → a b « a square b square + sqrt » » 'hypot' sto
omarpn> 3 4 hypot
X 1  5
```

Binding removes one value per name from the stack. The rightmost name
receives x, so here `a` is 3 and `b` is 4. Each use of a local name pushes
a copy of its value. For a subtraction example, define
`<< -> a b << a b - >> >> diff sto`. Then `10 4 diff` returns 6.

Use a binding anywhere in a program to name intermediate values. For
example, `<< square -> area << area 2 * >> >> doubleArea sto` squares
the input and binds the result to `area` for the inner block.

- Use distinct, unquoted names in each parameter list. The usual variable
  naming rules apply. Put spaces around `->`, `<<` and `>>`.
- Within a block, `a` and `'a' rcl` recall the local value. `7 'a' sto` updates
  that local value. `'a' purg` is invalid while `a` is local.
- An inner block can see outer locals and temporarily reuse their names.
  A called program has its own scopes. Locals disappear at the closing
  `>>`, leaving any same-named global variable or program intact.
- Up to 32 blocks can nest per program, counting locals, conditionals and loops. Missing operands or an error
  inside any block roll back the entire call.

#### Conditionals

Use lowercase `if … then … else … end` inside a named program. For example,
this program returns the larger of two inputs:

```text
omarpn> << -> a b << if a b > then a else b end >> >> larger sto
omarpn> 9 3 larger
X 1  9
```

`then` removes the test value from the stack. Any nonzero unitless real
number selects the first branch. Zero selects the optional `else` branch.
Only the selected branch runs. If you omit `else`, a false test skips to
`end`. For example, `<< if enter 0 < then neg end >> positive sto` makes
a negative input positive and leaves other inputs unchanged.

Comparisons work both at the prompt and in programs. They compare y to x
and return 1 for true or 0 for false. For example, `1/2 0.5 ==` returns 1.

| Test | Operator | ASCII alternative |
| --- | --- | --- |
| Equal | `==` | |
| Unequal | `≠` | `!=` |
| Less or greater | `<`, `>` | |
| Less than or equal | `≤` | `<=` |
| Greater than or equal | `≥` | `>=` |

Use real numbers or quantities with the same unit. Convert different units
first and use `b2r` for binary words. Comparisons use stored values, including
exact rational fractions. In the shell, quote the whole expression to protect
`<` and `>` from redirection.

Use `same` to check whether two objects have the same type and stored
contents. It accepts any two stack objects and returns 1 for a match or 0
otherwise. It compares recalled programs by their stored definitions
without executing them. The lowercase command name `same` is reserved.

| Expression | Result | Reason |
| --- | --- | --- |
| `1/2 0.5 ==` | 1 | Equal numeric values |
| `1/2 0.5 same` | 0 | Fraction and decimal |
| `1/2 2/4 same` | 1 | Both fractions reduce to 1/2 |
| `#10d 10 same` | 0 | Binary word and real number |
| `1_m 100_cm same` | 0 | Different stored units |
| `cube rcl cube rcl same` | 1 | Identical program definitions |

The names `if`, `then`, `else` and `end` are reserved. Conditional blocks
can nest inside each other and local blocks. Close each block before
leaving the surrounding scope. The calculator rejects mismatched keywords
when storing the definition. An unhandled error rolls back the call.

#### Multiple branches

Use `case … end` to test alternatives in order. Each branch has its own
`then … end`. The final `end` closes the whole structure.

```text
omarpn> << case enter 0 < then drop -1 end enter 0 > then drop 1 end drop 0 end >> classify sto
omarpn> -3 classify
X 1  -1
omarpn> 0 classify
Y 2  -1
X 1  0
```

Each `then` pops a unitless real test value. Zero skips that branch. The first
nonzero result runs its branch and skips all remaining tests and actions.
If no test succeeds, the optional commands after the last branch run.
Here `drop 0` is the default. Use at least one branch and omit `else`.
The lowercase name `case` is reserved. Type `help case` for a shorter example.

#### Handling errors

Use `iferr … then … [else …] end` to recover from a failed command.
The commands after `iferr` run first. On error, execution jumps to `then`.
On success, it jumps to the optional `else` branch or continues after `end`.
Unlike `if`, `iferr` does not consume a test value.

```text
omarpn> << iferr inv then drop 0 end >> safeInv sto
omarpn> 0 safeInv
X 1  0
omarpn> 4 safeInv
Y 2  0
X 1  0.25
```

When `inv` fails, its argument is still on the stack. The handler drops
that argument and pushes 0. Earlier successful commands keep their effects.
A call to another program counts as one command, so an unhandled error in
that program restores the state from just before the call.

An outer `iferr` can catch errors in either branch. Instruction and recursion
limits always stop the whole call. The lowercase name `iferr` is reserved.
Use `help iferr` for a quick example.

#### Loops

Use `first last start … next` to repeat a calculation without naming a
counter. This program doubles 1 three times.

```text
omarpn> << 1 1 3 start 2 * next >> tripleDouble sto
omarpn> tripleDouble
X 1  8
```

`start` takes the two bounds from the stack. After each pass, `next` adds 1
to the internal counter and repeats if it is still at or below the finish
value. The body runs once even when the start exceeds the finish.

Use `first last start … increment step` to choose the size and direction
of each step without naming the counter. This example doubles 1 at counter
values 5, 3 and 1.

```text
omarpn> << 1 5 1 start 2 * -2 step >> powers sto
omarpn> powers
X 1  8
```

The body runs at least once. As with `for … step`, each pass must leave
a nonzero, unitless increment on top of the stack for `step` to consume.

Use `first last for name … next` to count upward in a named program.
This example sums 1 through 5:

```text
omarpn> << 0 1 5 for i i + next >> total sto
omarpn> total
X 1  15
```

The first 0 is the running sum. `for` consumes the two bounds and binds
the start value to a local counter. The first `i` names the counter and
the second pushes its value for addition. `next` increases the counter
by 1 and repeats while the new value is at most the finish value.
As on the HP 48, the body runs **at least once**, even if the start is
greater than the finish. Bounds can be fractional, unitless real numbers.
The counter goes out of scope when the loop ends.

Use `first last for name … increment step` to choose the increment.
For example, sum the odd numbers from 5 down to 1.

```text
omarpn> << 0 5 1 for i i + -2 step >> odds sto
omarpn> odds
X 1  9
```

`step` pops a nonzero, unitless real increment after each pass. Positive
increments count up and negative increments count down. The loop includes
the finish value if the counter lands on it. The body always runs once.
You can use fractions or compute the increment each time. For example,
`1 8 for i i i step` leaves 1, 2, 4 and 8 on the stack.

Use `while … repeat … end` when the test should run before every iteration:

```text
omarpn> << while enter 0 > repeat 1 - end >> down sto
omarpn> 3 down
X 1  0
```

Here `enter` duplicates x so the comparison leaves the original number
available. `repeat` removes the test value. Zero skips the body and exits.
Any other unitless real value runs the body, then `end` returns to the test.

Use `do … until … end` to run the body at least once and test after each pass.

```text
omarpn> << do 1 + until enter 3 >= end >> up sto
omarpn> 0 up
X 1  3
omarpn> 5 up
Y 2  3
X 1  6
```

Here `1 +` runs before the comparison, even when the input already exceeds 3.
The test after `until` must leave a unitless real number on top of the stack.
`end` removes that number, repeats on zero and exits on any nonzero value.

Loops can nest and use local variables and conditionals. Iterations and
nested calls share the 10,000-instruction limit. If the limit is reached,
a counter cannot advance at stored precision, or an operation fails,
the calculator restores the state from before the call. Use `help start`, `help for`,
`help step`, `help while` or `help do` at the prompt. The lowercase names
`start`, `for`, `next`, `step`, `while`, `repeat`, `do` and `until` are reserved.

### Algebraic functions

Write an equation in single quotes and use `define` to store it. To call
the function, push the arguments from left to right and type its name.

```text
omarpn> 'cube(x)=x^3' define
omarpn> 3 cube
X 1  27
omarpn> 'diff(a,b) = a - b' define
omarpn> 10 3 diff
Y 2  27
X 1  7
```

Use `eval` to calculate a quoted expression. The quotes keep the expression
on the stack until you evaluate it. You can include spaces inside the quotes
and nest calls to functions created with `define`.

```text
omarpn> clear 'diff(cube(3), 2)' eval
X 1  25
```

From a shell, preserve the single quotes by wrapping the line in double quotes.

```sh
omarpn-cli "'hyp(a,b)=sqrt(a^2+b^2)' define 3 4 hyp"
omarpn-cli "'2+3*4' eval"
```

- Use decimal or scientific numbers, parentheses, unary signs, and
  `+`, `-`, `*`, `/`, `^`. Write multiplication explicitly as `2*x`.
  Powers associate right to left, so `2^3^2` gives 512 and `-2^2` gives -4.
- Constants are `pi`, `tau`, `phi` and `euler`. Functions include `sqrt`,
  `sq`, `square`, `inv`, `neg`, `sign`, `fact`, `ln`, `log`, `exp`, `ten`, the trig and
  hyperbolic functions and their inverses, `root(y,x)`, `logx(y,x)` and
  `mod(y,x)`. For [vectors](#vector-calculations), use `abs(x)`, `dot(y,x)`
  and `cross(y,x)`. Matrices support `trn(x)` and `idn(x)`. Argument order follows the corresponding stack command.
- Parameters are local. Other names refer to stored values at call time.
  For example, `2 rate sto 'price(x)=x*rate' define 7 price` returns 14.
  Names follow the [variable rules](#named-variables). The command `define`
  is reserved. Defining an existing name replaces its value or program.
- Use `vars`, `help cube`, `cube rcl` and `cube purg` to inspect, recall and
  delete functions. A recalled equation can run with `eval` using arguments
  already below it on the stack. Expressions and definitions persist per session.
- RPN programs can call algebraic functions and use local variables in
  quoted expressions, as in `<< -> x << 'x + 1' eval >> >> inc sto`.
  Inside an algebraic expression use mathematical functions and stored
  algebraic definitions. General stack programs run from RPN.
- Evaluation is numeric. Unknown names, wrong argument counts and math errors
  leave the stack as it was before the failing call or `eval`. Calls share
  the program recursion and instruction limits. One undo reverses a call.

## Omarchy bar widget

The optional [OmaRPN launcher](https://github.com/echothreellc/omarchy-omarpn-plugin#installation) adds a button to the Omarchy bar. Install the desktop calculator first. The launcher has its own repository and updates independently of the calculator.

## First calculation

In RPN, enter the numbers first, then press the operator. To calculate **(3 + 4) × 5**, type `3 Enter 4 + 5 *`.

| Keys | What happens |
| --- | --- |
| `3 Enter` | Push 3 onto the stack. |
| `4 +` | Add 4 to 3. The result is 7. |
| `5 *` | Multiply 7 by 5. The result is **35**. |

Operators finish the current entry automatically. An empty stack shows blank values at depth 0. **Enter** finishes an entry or duplicates the top value, including zero. With no entry or value, **Enter** does nothing. The bottom row is level 1 (**x**), and the row above it is level 2 (**y**). For subtraction and division, order matters. `12 Enter 4 /` computes **y ÷ x**, giving **3**.

## Matrix Writer

Press **F9** or choose **Settings → Matrix**. The menu also runs common
array commands on the stack, including [vector magnitude (ABS)](#vector-calculations),
transpose, determinant, least squares,
[LU, LQ and QR](#lu-lq-and-qr-decompositions),
[SVL and SVD](#singular-values-and-svd), and
[SCHUR, EGV and EGVL](#schur-decomposition-and-real-eigenpairs).

A matrix in **X** can use up to four display lines while occupying one
stack level. Other matrices show one line. Starting a number temporarily
collapses the preview to make room for the entry. An ellipsis marks
omitted rows or values. Press **F8** to inspect the complete matrix in X.

Turn off **F9 → Multiline matrices** to keep every level on one line.
OmaRPN remembers this setting across desktop sessions.

| Shortcut | Action |
| --- | --- |
| F9 then M | Start a new matrix with one zero cell |
| F9 then V | Start a new vector with one zero cell |
| F9 then E | Edit the vector or matrix in x when the entry line is idle |
| Arrow keys | Move between cells |
| Enter or Tab / Shift+Tab | Confirm the cell and move forward / backward in row order |
| Ctrl+V | Paste a spreadsheet block starting at the selected cell |
| Ctrl+Shift+C | Copy the entire draft as TSV or CSV |
| Ctrl+Enter / Esc | Save the draft / cancel |

Tap a cell to see its full stored value in the field below the grid.
Use the keyboard or the on-screen keys for decimal numbers, exponents
and fractions such as `1/3`. **Keypad** shows or hides the touch keys.
**+ Row** and **+ Col** insert after the
selection. **− Row** and **− Col** remove the selected row or column.
Vectors use only the column controls.

Copy a rectangle from a spreadsheet and choose **Paste**. The writer starts
in **TSV** mode with tabs between cells and newlines between rows. Both
decimal points and decimal commas work. Tap **TSV** to switch to **CSV**
for comma-separated numeric cells with decimal points. Omit column headings.
**Copy** puts the whole draft on the clipboard in the selected format,
including fractions and full precision, without committing the edit.
The grid expands as needed and fills any gaps with zeros. Vectors
accept one row. Blank or invalid cells, uneven rows and blocks that would
exceed 1,024 cells leave the draft unchanged.

**OK** pushes a new array or replaces x in one undoable step. If you start
a new array during number entry, OK also finishes that entry. **Cancel**
leaves the calculator and its undo history untouched.

## Stack Inspector

Press **F8** to inspect **x** or tap any occupied stack row to inspect that
level. The entry line stays separate. If you're typing a new number, F8
shows the stored value beneath it. **Esc** or **Close** returns to the
calculator without changing entry, stack, or undo history.

| Value | Inspector contents |
|---|---|
| Real | Full stored precision |
| Fraction | Fraction and decimal equivalent |
| Quantity | Numeric value and unit |
| Complex | Real and imaginary parts, magnitude, and angle |
| Binary integer | BIN, OCT, DEC, and HEX, including stored bits hidden by the current word size |
| Vector or matrix | Dimensions and all elements at stored precision |
| List | Element count and one line per top-level element |
| String, program, or algebraic expression | Complete text or source |

Scroll for long values. **Copy** copies an individual field. **Copy value**
or **Ctrl+C** copies the complete value with decimal points, including
exact fractions, units, and list delimiters. For example, inspecting
`1/4_m` shows `1/4`, `0.25`, and `m`. **Ctrl+C** copies `1/4_m`.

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

The [Stack Inspector](#stack-inspector) shows both components, magnitude,
and angle in the current angle unit. The angle at the origin is undefined.
If a calculation exceeds the numeric range, you can still copy the
original components. For example, inspecting `(3,4)` in POLAR mode shows
a magnitude of `5` and copies the pair as `(3,4)`.

The existing **±** key negates both components. Try **F7 I** followed
by the lavender shift and **√x** to square i and get `(-1,0)`.
See [Complex numbers](#complex-numbers) for arithmetic and precision.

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

## Statistics

Press **F5** or choose **☰ → Statistics** to open the statistics menu.
The active dataset (ΣDAT) is a real matrix with one observation per row
and one variable per column. It is independent of the stack, named variables
and A–F registers.
The header shows the number of observations × columns. The menu opens
on **Data** with entry commands and descriptive statistics.

| In F5 | Action |
| --- | --- |
| E or **Edit data** | Open ΣDAT in the [Matrix Writer](#matrix-writer) |
| R or **Regression** | Choose columns and a model, fit a curve or predict a value |
| D or **Data** | Return to data entry and descriptive statistics |

**Edit data** starts a one-cell draft when ΣDAT is empty. Edit cells or
paste a spreadsheet block in TSV or CSV format. **Apply** or Ctrl+Enter
replaces ΣDAT in one undo step, leaving the stack, unfinished entry,
selected columns and model intact. **Cancel** or Esc discards the draft.
Both paths return to the same F5 tab so you can run a calculation immediately.
Use **CLΣ** to remove all observations.

On **Regression**, use − and + to select the independent and dependent
columns. Each model shows its equation. Choose one or use **BESTFIT**.
A check mark identifies the active model. These settings take effect immediately.
Choose an operation under **Calculate** to run it.
For **PREDY** or **PREDX**, enter the prediction input before opening F5.
Calculations close the menu and put the result on the stack.

| CLI | GUI | Effect |
| --- | --- | --- |
| `sig+` | Σ+ | Append a scalar, one vector row or all rows of a matrix |
| `sig-` | Σ− | Remove the newest observation and push it onto the stack |
| `nsig` | NΣ | Push the row count |
| `stosig` | STOΣ | Consume a matrix and replace the entire dataset |
| `rclsig` | RCLΣ | Push an independent matrix copy, even for a single column |
| `clsig` | CLΣ | Clear the dataset and leave the stack intact |
| `mean` | MEAN | Arithmetic mean |
| `median` | MEDIAN | Middle value or mean of the two central values |
| `tot` | TOT | Sum of the observations |
| `minsig` | MINΣ | Smallest observation |
| `maxsig` | MAXΣ | Largest observation |
| `sdev` | SDEV | Sample standard deviation |
| `psdev` | PSDEV | Population standard deviation |
| `var` | VAR | Sample variance |
| `pvar` | PVAR | Population variance |
| `i j colsig` | Both column selectors | Select independent column i and dependent column j |
| `i xcol` | Independent column | Change only the independent column |
| `j ycol` | Dependent column | Change only the dependent column |
| `corr` | CORR | Pearson correlation of the selected columns |
| `cov` | COV | Sample covariance of the selected columns |
| `linfit` | LINFIT | Select the linear model (default) |
| `logfit` | LOGFIT | Select the logarithmic model |
| `expfit` | EXPFIT | Select the exponential model |
| `pwrfit` | PWRFIT | Select the power model |
| `bestfit` | BESTFIT | Choose a model by absolute correlation |
| `lr` | LR | Push the fitted coefficients b then m |
| `x predy` | PREDY | Replace x with the fitted y value |
| `y predx` | PREDX | Solve the fitted equation for x given y |

For example, store two observations, append a third and recall the matrix.

```text
omarpn-cli '[[1 65][2 70]] stosig [3 75] sig+ rclsig'
[[1 65][2 70][3 75]]
```

The first observation sets the width. For multiple columns, use an explicit
vector such as `[3 75]`. Unlike the HP 48G, OmaRPN never takes several
stack levels for `sig+`. A width mismatch leaves the stack and data intact.
`sig-` returns the newest row as a vector or a scalar for one column.
Removing the last row or running `clsig` resets the width.

The matrix holds up to 1,024 cells. Older one-column datasets above that
limit can still be reduced with `sig-` before recall. When copying scalar
observations into a matrix, `rclsig` uses the stored decimal value for
symbolic π fractions and approximate labels. Ordinary fractions stay exact.

Each descriptive statistic from `mean` through `pvar` works on every column
independently. One column gives a scalar. Multiple columns give one vector
in column order. For example, enter hours studied and exam scores.

```text
omarpn> [[1 65][2 70][3 75][4 85][5 90]] stosig
omarpn> mean
X 1  [3 77]
omarpn> median
Y 2  [3 77]
X 1  [3 75]
```

`median` is an OmaRPN extension. It sorts a copy of each column, preserving
the original rows. With an even number of rows it averages the two central
values. For example, `[[3 10][1 30]] stosig median` returns `[2 20]`.
If a calculation fails in any column, the stack and dataset stay unchanged.

Try `omarpn-cli '10 sig+ 20 sig+ 30 sig+ mean'` to get **20**. At the
interactive prompt, enter the same expression, then type `sdev` to push
**10** above the mean. Calculating a statistic leaves the observations
available for reuse. Use `clsig` before starting another dataset.

Sample variance uses n − 1 and requires at least two observations.
Population variance uses n and requires at least one. Each standard
deviation is the square root of the corresponding variance. Enter real
numbers or fractions. Convert binary words with `b2r` before adding them.

Clearing the stack keeps the data. Undo and redo include dataset changes.
The desktop and interactive CLI each save their own observations across
launches. Batch commands and `--fresh` sessions start empty.

### Correlation and covariance

With the default linear model, select hours studied first and exam score second.
The two selectors are consumed. Each calculation pushes one scalar.

```text
omarpn> clear 1 2 colsig corr
X 1  0.9912407072
omarpn> cov
Y 2  0.9912407072
X 1  16.25
```

Columns start at 1. The default pair is 1 and 2. To change just the
dependent column in a three-column dataset, use `3 ycol`. Selecting the
same column twice in linear mode gives its sample variance with `cov`. Descriptive
statistics such as `mean` continue to use all columns.

You can choose columns before entering data. OmaRPN rounds each index to
the nearest integer (ties away from zero) and requires a result from 1 to
1,024. Clearing or replacing the data keeps the selected columns. Undo, redo and
session restore include the selection.
If either column is missing when you run `corr` or `cov`, select a valid pair
or load a wider dataset.

Both commands require at least two rows. For sample covariance, subtract
each column’s mean, multiply the deviations in each row, then divide the
sum of those products by n − 1. A constant column makes
covariance zero and correlation undefined. OmaRPN reports
`Undefined result` for that correlation and leaves the stack intact.

### Linear regression and prediction

In linear mode, `lr` fits **y = b + m × x** by least squares using the selected columns.
The intercept b goes to level 2 and the slope m to level 1. Leave two free
stack levels for the result. Use `linfit` to return to linear mode.

```text
omarpn> [[1 65][2 70][3 75][4 85][5 90]] stosig
omarpn> clear 1 2 colsig linfit lr
Y 2  57.5
X 1  6.5
omarpn> clear 6 predy
X 1  96.5
omarpn> clear 77 predx
X 1  3
```

The fitted score rises by 6.5 points per hour. The estimate for six hours
is an extrapolation beyond the observed range of one to five hours.
`predx` solves the same equation in reverse. A score of 77 corresponds to
three hours on this line.

OmaRPN recomputes the fit from the current rows and selected columns on
every prediction. You can use `predx` or `predy` without running `lr` first.
Predictions use unrounded coefficients and save the original input in LAST X.

The fit requires at least two rows with distinct independent values.
A constant independent column gives `Singular fit`. For a horizontal line,
`predy` returns the intercept and `predx` reports `Division by zero`.

### Nonlinear fitting and model selection

Choose a model before running `lr`, `corr`, `cov`, `predx` or `predy`.
The model commands leave the stack unchanged. `status` shows the active
model. Clearing or replacing observations keeps the model and columns.
Undo, redo and saved sessions include the model. Older sessions start
in `linfit`.

| Model | Fitted equation | Columns used for regression, correlation and covariance | Required values |
| --- | --- | --- | --- |
| `linfit` | y = b + m × x | x, y | All real x and y |
| `logfit` | y = b + m × ln(x) | ln(x), y | x > 0 |
| `expfit` | y = b × exp(m × x) | x, ln(y) | y > 0 |
| `pwrfit` | y = b × xᵐ | ln(x), ln(y) | x > 0 and y > 0 |

OmaRPN fits a straight line to the transformed data by least squares. For `expfit` and `pwrfit`, the fitted line has
intercept ln(b). `lr` returns **b** on level 2 and **m** on level 1.
Predictions take and return values on the original scale. The positivity
rules also apply to prediction inputs. An invalid value in any row makes
the calculation fail. Descriptive statistics always use the original data.

For example, the following observations follow y = 3 × x².

```text
omarpn> [[1 3][2 12][3 27]] stosig bestfit lr
Y 2  3
X 1  2
omarpn> clear 4 predy
X 1  48
omarpn> clear 48 predx
X 1  4
```

`bestfit` chooses the model with the greatest absolute Pearson correlation
after transformation. Decreasing curves compete on equal terms with
increasing ones. A model must accept every row to qualify. Ties prefer
`linfit`, then `logfit`, `expfit` and `pwrfit`. A constant y column selects
`linfit` for a horizontal line. A constant x column gives `Singular fit`
and preserves the previous model. After editing the data, run `bestfit`
again to compare models. Predictions automatically refit the selected model.

### Upper-tail probabilities

These CLI and program commands replace their unitless real inputs with
one probability, P(X > x). The threshold x goes on level 1. The commands
work independently of ΣDAT, the selected columns and the regression model.

| Command | Distribution | Example | Default display |
| --- | --- | --- | --- |
| `mean variance x utpn` | Normal | `2 4 4 utpn` | 0.1586552539 |
| `n x utpt` | Student’s t | `1 1 utpt` | 0.25 |
| `n x utpc` | Chi-square | `2 2 utpc` | 0.3678794412 |
| `n1 n2 x utpf` | F | `2 4 2 utpf` | 0.25 |

For the normal example, variance 4 means a standard deviation of 2.
The threshold is one standard deviation above the mean. With zero variance,
the probability is 1 below the mean and 0 at or above it. Negative variance
is invalid.

Degrees of freedom round to the nearest integer, with halves rounded up
for positive inputs. OmaRPN accepts rounded values from 1 through 1,000,000.
For F, enter numerator degrees first and denominator degrees second.
Chi-square and F return 1 for nonpositive thresholds. For a two-sided
Student’s t test with 9 degrees of freedom and observed t = −2, use
`9 -2 abs utpt 2 *` to double the upper tail at the absolute statistic.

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

## Keypad

Press **?** or open **☰ → Key reference** to browse functions and worked examples. Search by key or description, such as `#B`, `ROLL` or `bits`. The **Shortcuts** section lists keyboard controls. Press Escape or tap Close to return to your calculation.

Tap the lavender **←** or cyan **→**, then the key below the matching legend. The shift clears after one operation. Tap the same arrow again or press Escape to cancel.

| Key | ← Lavender | → Cyan |
| --- | --- | --- |
| SIN, COS, TAN | Inverse trig | |
| √x | Square | xth root of y |
| yˣ | 10ˣ | Base-10 logarithm |
| 1/x | eˣ | Natural logarithm |
| ENTER | Switch degrees/radians | Hyperbolic mode |
| ± | π | Euler’s number |
| # | R→B converts x to an unsigned word | B→R converts x to an ordinary decimal |
| . or , | EEX (enter exponent) | |
| x↔y | Undo one keystroke | ROLL by the entered depth |
| A–F | Store x in that register | |
| 0 | TSEC pushes the current Unix time in whole seconds | TMSC pushes the current Unix time in milliseconds |
| 7 | OVER copies y to the top | →Q converts x to a fraction |
| 8 | DROP discards the entry or removes x | →Qπ expresses x as a multiple of π |
| 9 | % computes x percent of y and keeps y | EVAL returns x to decimal form |
| ⌫ | Clear stack | |

Both timestamps count from midnight UTC on January 1, 1970. Redo restores the original timestamp. Copy preserves the full integer even when the display rounds it.

Tap the **DEG**, **RAD** or **GRAD** indicator to choose an angle mode in the first three memory slots. Tap the indicator again or press Escape to cancel. **← ENTER** toggles DEG and RAD. From GRAD it selects DEG.

For sinh, press **→ ENTER SIN**. For inverse sinh, press **→ ENTER ← SIN**. Hyperbolic functions ignore angle units.

Press **2nd** to replace the A–F keys with six additional functions.

| Key | Function |
| --- | --- |
| CPY / PST | Copy the current number or paste a single number |
| MOD | y modulo x |
| x! | Factorial |
| LOGₓ | Logarithm of y in base x |
| RND | Random number strictly between 0 and 1 |

### Number bases

Press **BASE** directly below A or tap the base indicator at the top. The A–D keys become **BIN**, **OCT**, **DEC**, and **HEX**. The current base is highlighted. E and F become **STWS** and **RCWS**. Choose a base to restore the memory keys, or tap the indicator again or press Escape to cancel. On a keyboard, press **F3** followed by **B**, **O**, **D**, or **H**. New sessions start in decimal. The saved session remembers your choice.

Ordinary numbers use decimal digits. Calculations between two ordinary numbers retain signed arithmetic and full precision. Press **#** before each unsigned word to use the selected base. For example, in HEX, **10 SPC #10 ENTER** puts decimal 10 and hexadecimal #10h (16) on the stack. Switch to BIN and only the word changes appearance, to **#10000b**.

To convert an existing value, press **← #** (R→B). With HEX selected and a 64-bit word, **← 0 ← #** displays the current Unix time in hexadecimal. Press **→ #** (B→R) to return to decimal. R→B rounds to the nearest integer (halves up), maps negatives to zero and keeps only the current word width. B→R uses the visible bits. Converting a value already in the requested form leaves it unchanged.

<p align="center">
  <img src="docs/screenshots/preview-dark-hex.png" width="320" alt="OmaRPN in HEX showing decimal 16 and 255 alongside their hexadecimal equivalents #10h and #FFh">
</p>

To enter one word in a different base, type a lowercase suffix on the keyboard. In HEX, `#1010b` gives `#Ah`, `#377o` gives `#FFh`, and `#255d` also gives `#FFh`. In DEC, `#FFh` gives `#255d`. Use uppercase **B** and **D** for hexadecimal digits to distinguish them from **b** and **d**. The calculator checks typed digits against the suffix or, if omitted, the selected base when you finish the number.

On the keypad, press **#** then **BASE** and choose the input base before entering digits. For example, with DEC selected, **# BASE HEX ← 6 ← 6 ENTER** gives **#255d**. The suffix stays at the end of the entry, and the stack display base stays DEC. Backspace removes the suffix first.

After **#**, the keypad dims unavailable digits and disables the decimal point and EEX. SPC starts a fresh decimal entry. Backspace over **#** to return to decimal input.

- **BIN** accepts 0 and 1.
- **OCT** accepts 0–7.
- **DEC** accepts 0–9.
- **HEX** accepts 0–9 and A–F. Tap the lavender **←** before each digit from **1** through **6** to enter A through F, or type the letters directly. During hexadecimal entry, C and E enter digits. The A–F toolbar still controls memory.

Switching bases commits a complete entry in its original base. An incomplete exponent or an invalid word keeps the entry and display base unchanged. Undo restores the previous base and entry.

Copying a stacked word includes its base suffix. Paste accepts **#101b**, **#377o**, **#255d** and **#FFh** in any base. A word without a suffix uses the selected base. Unprefixed numbers paste as decimals. Word entry and paste keep the low 64 bits.

### Programmer keys

Use the row below A–F in any base, including DEC. On the keyboard, **Ctrl+1** through **Ctrl+6** select these keys from left to right. Press the left or right arrow first for a shifted operation.

| Key | ← Lavender | → Cyan |
| --- | --- | --- |
| BASE | MASKL | MASKR |
| AND | NAND | BSET |
| OR | NOR | BCLR |
| XOR | NOT | BTST |
| SHL | ROL | #B |
| SHR | ROR | ASR |

- With ordinary numbers, **AND**, **OR**, **XOR**, **NOT**, **NAND**, and **NOR** use Boolean logic. Zero is false. Every other value, including a negative number or fraction, is true. The result is an ordinary 0 or 1.
- With a word operand, these keys operate bit by bit and return a word. For example, in DEC, **2 ENTER 4 AND** gives **1**, while **#2 ENTER #4 AND** gives **#0d**. **#B** counts set bits.
- **SHL** and **SHR** shift Y left or right by X positions, filling with zeros. **ASR** copies the high bit into the vacated positions. **ROL** and **ROR** rotate left and right, wrapping around at the word size.
- **BSET**, **BCLR**, and **BTST** set, clear, or test bit X of Y. The low bit is position 0. BTST returns 1 or 0.
- **MASKL** and **MASKR** set the leftmost or rightmost X bits of an otherwise empty word. X can range from zero through the word size.

Bitwise operations require integers. Data uses the low bits of the configured word and results are unsigned. Counts and positions use the full nonnegative input. For example, with 8-bit words in HEX, **#81 ENTER 1 ← SHL** rotates left to give **#3h**, and **4 ← BASE** produces **#F0h**.

### Word size

Words in all four bases share an unsigned word size that defaults to **64 bits**. To set it, enter a bit count in DEC, open BASE, and tap **STWS** (Store Wordsize). This consumes X and rounds it to the nearest integer, which must be 1–64. **RCWS** (Recall Wordsize) pushes the current count as a decimal value. Undo and saved sessions include the word size.

Narrowing the width hides high bits on the stack and in memory. Widening it reveals those bits again. Arithmetic between words uses the visible bits and wraps results to the selected width. Division drops the remainder. For example, set **8 STWS** in DEC and switch to HEX. **#FF ENTER #1 +** gives **#0h**, and **#7 ENTER #2 ÷** gives **#3h**.

For **+**, **−**, **×** and **÷**, mixing a word and an ordinary number converts the ordinary number with **R→B** first. The result is a word. In DEC with 8-bit words, **#7 ENTER 2 ÷** gives **#3d**. For a decimal result, use **B→R** first. **#7 ENTER → # 2 ÷** gives **3.5**. If the divisor rounds or wraps to zero, the calculation stops and leaves the entry intact.

### Stack and memory

- **X 1** marks the top of the stack and **Y 2** the value below it. While typing, the editable line appears separately with a **›** marker.
- SPC separates numbers on one editable line. Try `12 Space 4 ÷` for **3**. ENTER pushes the whole line. **← .** (EEX) starts the exponent, then ± changes its sign.
- ROLL consumes a depth and moves that level to the top. Try `10 Space 20 Space 30 Space 3 → x↔y` to bring 10 to the top.
- **← A** stores x in A without removing it. Tap **A** to recall. B–F work the same way.
- x↔y exchanges x and y. Backspace erases a digit or drops x when no entry is active.
- % keeps the base. Try `80 Enter 15 % +` for 80 plus 15% (92).

### Undo and redo

Swipe or click and drag horizontally across the stack, then release. Move at least 32 pixels **right to undo** or **left to redo**. A swipe treats a number and its Enter as one step. After typing `56`, swipe right to remove the whole entry. To remove just the 6, tap **← x↔y**, press **Left** then **E**, or use **Ctrl+Z**.

The desktop app remembers up to 100 undo and redo steps across launches.
Swipes still follow number boundaries after reopening.

### Desktop autosave

After about two seconds without changes, OmaRPN saves the stack,
unfinished input, memory, statistics, modes, settings and undo/redo history.
Closing normally saves pending changes immediately. After a crash, the app
restores the last completed save. Changes since that save can be lost.

The first window owns the saved session. Additional windows open a copy of
the last save and show **OmaRPN (temporary)** in the title. Their changes
stay temporary even if the first window closes. CLI sessions are separate.

## Keyboard

| Keys | Action |
| --- | --- |
| Enter | Finish entry or duplicate |
| Space | Separate numbers on the entry line |
| F1 | Open or close settings |
| Left, Right, F2 | Lavender shift, cyan shift, 2nd |
| F3 then B, O, D, H | Select BIN, OCT, DEC, HEX |
| F3 then S or R | Store or recall the word size |
| F4 then D, R or G | Select degrees, radians or gradians |
| F5 | Open statistics |
| F6 | Open units |
| F7 | Open the Complex menu |
| R / P with the coordinate selector open | Choose RECT / POLAR |
| F7 then E | Enter real and imaginary parts |
| F7 then I | Push the imaginary unit `(0,1)` |
| F8 | Open the Stack Inspector for x |
| F9 | Open the [Matrix menu and writer](#matrix-writer) |
| # | Start a word in the selected base |
| A–F | Enter hexadecimal digits in a word |
| b, o, d, h | Specify the input base of the current word |
| 0–9, period or comma | Enter a decimal number or continue a word with valid digits |
| E, N | Exponent during ordinary entry, change sign |
| + − * / ^ % | Add, subtract, multiply, divide, y to the power x, percent |
| X, P, R | Swap, π, square root |
| S, C, T | Sine, cosine (outside hexadecimal entry), tangent |
| Backspace, Delete | Backspace erases a digit or drops x when idle. Delete drops the entry or x. |
| Ctrl+Delete | Clear stack |
| Ctrl+Z, Ctrl+Shift+Z | Undo or redo one keystroke |
| Ctrl+C, Ctrl+V | Copy top, paste a single number |
| ?, Esc, Q | Help, cancel a mode or dismiss help, quit |

## Display and settings

OmaRPN follows the language selected in Omarchy and supports English, Danish, French, German, and Spanish.

Open **☰** or press **F1**. Tap a setting to toggle it or cycle through its values. Use − and + to adjust precision.

- Automatic formatting shows up to 10 significant digits by default. Choose 1–20 under **Significant digits**. This applies to the stack display. Typed entries remain unrounded.
- Fixed, scientific and engineering notation share a separate **Decimal places** setting from 0 to 15. Fixed notation switches to scientific for values too large or small to show.
- **Decimal separator** defaults to **Automatic**, following the Omarchy locale or the system locale if no Omarchy language is set. Choose **Comma** or **Point** to override it. Both keys work for entry. Digit grouping uses the opposite separator. Copied numbers retain their stored precision and use a decimal point.
- Keys highlight when pressed. A–F show only their letters. Tap a letter to recall its stored value.
- Tips, shortcuts, and version information are also available.

## Precision

OmaRPN uses [GNU MPFR](https://www.mpfr.org/) for arithmetic and scientific functions, including roots, logarithms, and trigonometry. [GNU MPC](https://www.multiprecision.org/mpc/) provides complex trigonometric and hyperbolic functions and their inverses. The [math engine](src/decimal.cpp) uses round-to-nearest mode.

| Stage | Precision |
| --- | --- |
| Calculation | At least 512 bits of working precision (about 154 decimal digits) |
| Decimal storage | Up to 64 significant decimal digits for stack values, memory, copied results, and saved sessions |
| Display | 1–20 significant digits in Automatic mode, with 10 by default |

Try `1 Enter 3 /`. The default display shows `0.3333333333`, but the next operation uses all 64 stored digits. Changing the display precision never changes the value on the stack.

Each decimal operation rounds its result for storage, so subtracting nearly equal values can still lose precision. The supported decimal exponent range is −10,000 to +10,000. A result above this range reports overflow. A nonzero result too small to store reports underflow.

### Correcting an error

The status line identifies missing operands. For example, **+** on an empty stack shows **Need X and Y values**. With one value it shows **Need Y value**. Your stack, unfinished entry, registers, and undo history stay intact. For example, `8 Enter 0 /` shows **Division by zero**. Press `Backspace 2 /` to replace the zero and get **4**.

## Credits

HP’s RPN calculators inspired the stack display and paired shift keys.
Tom Kerrigan’s iOS calculator inspired the compact touchscreen keypad.
Omacalc inspired the Omarchy theme integration
and the way the interface scales with the window.

OmaRPN is an independent project by Echo Three, LLC. No affiliation with or endorsement by the creators of these products is implied.
