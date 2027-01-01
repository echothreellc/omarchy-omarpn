# Vectors and matrices

[← Complex numbers](complex.md) · [Manual](README.md) · [Statistics →](statistics.md)

[Matrix Writer](#matrix-writer) · [TUI Matrix Writer](#tui-matrix-writer) · [Array entry and storage](#array-entry-and-storage) · [Vector calculations](#vector-calculations) · [Matrix calculations and indexing](#matrix-calculations-and-indexing) · [Rows, columns and submatrices](#rows-columns-and-submatrices) · [Determinants, inverses and linear systems](#determinants-inverses-and-linear-systems) · [Rank, conditioning and row reduction](#rank-conditioning-and-row-reduction) · [LU, LQ and QR decompositions](#lu-lq-and-qr-decompositions) · [Singular values and SVD](#singular-values-and-svd) · [Schur decomposition and eigenpairs](#schur-decomposition-and-eigenpairs)

## Matrix Writer

See [TUI Matrix Writer](#tui-matrix-writer) for terminal controls.

### Desktop Matrix Writer

Press **F7** or choose **Settings → Matrix**. The menu also runs common
array commands on the stack, including [vector magnitude (ABS)](#vector-calculations),
transpose, determinant, least squares,
[LU, LQ and QR](#lu-lq-and-qr-decompositions),
[SVL and SVD](#singular-values-and-svd), and
[SCHUR, EGV and EGVL](#schur-decomposition-and-eigenpairs).

A matrix in **X** can use up to four display lines while occupying one
stack level. Other matrices show one line. Starting a number temporarily
collapses the preview to make room for the entry. An ellipsis marks
omitted rows or values. Press **F11** to inspect the complete matrix in X.

Turn off **F7 → Multiline matrices** to keep every level on one line.
OmaRPN remembers this setting across desktop sessions.

| Shortcut | Action |
| --- | --- |
| F7 then M | Start a new matrix with one zero cell |
| F7 then V | Start a new vector with one zero cell |
| F7 then E | Edit the vector or matrix in x when the entry line is idle |
| Arrow keys | Move between cells |
| Enter or Tab / Shift+Tab | Confirm the cell and move forward / backward in row order |
| Ctrl+V | Paste a spreadsheet block starting at the selected cell |
| Ctrl+Shift+C | Copy the entire draft as TSV or CSV |
| Ctrl+Enter | Save the draft |
| Esc or Ctrl+G | Revert the current cell edit, discard the draft, then close the matrix menu on successive presses |

Tap a cell to see its full stored value in the field below the grid.
Use the keyboard or the on-screen keys for decimal numbers, exponents
and fractions such as `1/3`. **Keypad** shows or hides the touch keys.
**+ Row** and **+ Col** insert after the
selection. **− Row** and **− Col** remove the selected row or column.
Vectors use only the column controls.

Enter a complex cell as `(3,4)` with the keyboard or paste it. Desktop and
TUI writers use full-precision rectangular pairs even in POLAR mode.
Use a decimal point within each coordinate. CSV export quotes complex
fields, for example `"(1.25,-2)","(3,0)"`. TSV uses the pairs directly.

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

### TUI Matrix Writer

Press **F7**, type `matrix`, `vector` or `edit` to filter the menu, then
press Enter. **Edit x** appears when X is an array. A new draft starts
with one zero. Editing an existing value loads the stored cells, including
exact fractions and digits hidden by the display precision.

| Key | In the grid |
| --- | --- |
| Arrows, Page Up or Page Down | Select a cell or scroll by a page |
| Enter | Edit the selected value, then press Enter again to apply it to the draft |
| Type a number | Start replacing the cell |
| Tab or Shift+Tab | Apply a pending cell and move forward or backward in row order |
| r or c | Insert a zero row below or a zero column to the right |
| R or C | Remove the selected row or column |
| z | Set dimensions, such as `3x4` for a matrix or `4` for a vector |
| Ctrl+O | Apply any pending cell and save the entire draft in one undo step |
| Esc | Cancel a cell edit, or discard the draft from the grid |

Coordinates start at 1. Resize keeps the upper-left portion, trims excess
cells and fills new cells with zeros. Each dimension must be positive and
the total cannot exceed 1,024 cells. Vectors have one row and only column
controls. The grid keeps the active cell visible as the window changes size.

Use your terminal’s bracketed paste shortcut while navigating the grid.
A tab anywhere in the block selects TSV. Otherwise commas separate fields.
Each row must have the same number of values. Paste starts at the
selected cell and expands the draft as needed. A malformed block leaves
the draft unchanged. An invalid value reports its destination row and
column. To use a decimal comma in a single value, press Enter to edit it.

Try **F7**, type `matrix`, press Enter and paste these two lines.

```text
1,2
3,4
```

Press Ctrl+O to push the matrix. Open F7, type `det` and press Enter to
get −2. Use `undo` to restore the matrix. Saving **Edit x** replaces X.
Both paths return to your unfinished command. The same grid edits
[statistical observations](statistics.md#editing-data-in-the-tui).

## Array entry and storage

Enter an array on one line in the CLI or paste it with **Ctrl+V** on the
desktop. Each array occupies one stack level. A vector `[1 2]`, a row
matrix `[[1 2]]`, a column matrix `[[1][2]]` and a list `{ 1 2 }` are
four different values. Use `same` to compare both shape and contents.

```sh
omarpn-cli '[1 2] [[1 2]] same'                    # 0
omarpn-cli '[[1 2] [3 4]] data sto data rcl'       # [[1 2][3 4]]
omarpn-cli --full '[1/3 -2 4e-3] stoA A'     # [1/3 -2 0.004]
```

Use spaces between elements. Matrix rows can touch or have whitespace
between them. Each row must contain the same positive number of elements.
Arrays accept up to 1,024 numbers in decimal or scientific notation
and exact fractions such as `1/3`. Cells count toward the 10,000-item limit
in a containing list. Each snapshot can hold 10,000 array cells across the
stack, registers, variables, statistics and last operands, counting copies. In programs,
each cell parsed from a literal costs one additional instruction. Reduced
integer fractions keep `/1` so they retain their exact type on copy.
A rectangular pair promotes the entire array to complex values. For example,
`[1 (3,4)]` becomes `[(1,0) (3,4)]`. POLAR changes display only. Copy
and session storage preserve rectangular coordinates. ΣDAT stays real.
Commands, units and binary words are invalid inside an
array. Use [matrix calculations and indexing](#matrix-calculations-and-indexing)
to work with individual elements.

Arrays work in RPN programs, named variables, registers A–F, saved results
and sessions. The CLI shows dimensions for arrays above 12 elements.
The desktop shows dimensions for long vectors and a
[matrix preview](#matrix-writer) for matrices.
Use `/full`, `--full` or the desktop Stack Inspector to see every element.
Copy preserves full precision and exact fractions. In JSON, `typed.rows`
uses zero-based keys. Real arrays have a type, shape and string values in
row order, for example
`{"type":"matrix","shape":[1,2],"values":[["1/3","2"]]}`.
In a complex array each value is a rectangular record such as
`{"type":"complex","real":"3","imaginary":"4"}`. Promotion converts
exact fractions to their stored decimal coordinates.

## Vector calculations

Use real or complex Cartesian vectors. As on the HP 48GX, `dot` multiplies
without conjugation, so `[(1,2)] [(3,4)] dot` gives `(-5,10)`.
`[3 (0,4)] abs` returns 5 using both coordinates of each element. Addition, subtraction and `dot` require equal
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

Multiplication accepts a unitless real or complex scalar on either side. For scalar division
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

## Matrix calculations and indexing

For complex matrices, `trn` gives the conjugate transpose as on the HP 48GX.
Use `trn conj` for ordinary transpose. On a real array `conj` leaves every cell unchanged. Matrix multiplication uses ordinary
products without conjugation.

For `y x *`, the columns of **y** must match the rows of **x**. The product
has the rows of y and the columns of x. A matrix times a vector returns
a vector. A matrix times a one-column matrix returns a one-column matrix.
Addition and subtraction require matching dimensions. A unitless real or complex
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

`size` returns a [list](objects.md#lists) of dimensions. Use `{n}` for a vector or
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

## Rows, columns and submatrices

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

## Determinants, inverses and linear systems

Real and complex operands can be mixed for `det`, `trace`, `inv`, `/` and
`lsq`. For example, `[(5,1) (11,-2)] [[(1,1) 2][3 (4,-1)]] /` returns
`[(1,0) (2,0)]`. Multiply the matrix by this vector to check the original
right-hand side. Complex least squares minimizes the sum of squared
magnitudes and selects the shortest solution. Rank, condition number
and reduced row echelon form currently require real matrices.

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

## Rank, conditioning and row reduction

Each command replaces the matrix in x with one result. The same commands
are available under **F7** and in expressions such as `'rank(a)'`.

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

## LU, LQ and QR decompositions

For complex input, Q is unitary in QR and LQ. In SVD the second result
is Vᴴ and the singular values stay real. Permutation matrices remain real.
Use `trn` for the adjoint in reconstruction checks.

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
unitary Q (orthogonal for real input), even for rank-deficient inputs. Signs and the order of
tied pivots can vary between implementations.

```text
[[3 4]] lq  →  [[-5 0]] [[-0.6 -0.8][-0.8 0.6]] [[1]]
[[3][4]] qr  →  [[-0.6 -0.8][-0.8 0.6]] [[-5][0]] [[1]]
```

## Singular values and SVD

Use `svl` to get the singular values of a real or complex matrix as a vector, largest
first. For an m × n matrix, the vector has min(m, n) entries, including
zeros. Unlike `rank`, `svl` keeps small values below the rank cutoff.
For example, `[[1 0][0 1e-15]] svl` returns `[1 1e-15]`.

Use `svd` when you also need the singular vectors. Both commands return
the same vector in X. The other two results follow the HP 48 stack order.

| Level | Result | Shape |
| --- | --- | --- |
| 3 | U, left singular vectors in columns | m × m |
| 2 | Vᴴ, conjugated right singular vectors in rows | n × n |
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
must be at most 32 so the full unitary matrices fit.

## Schur decomposition and eigenpairs

These commands take a real or complex square matrix A up to 32 × 32. In stack
examples, X is on the right.

| Command | Stack result | Meaning |
| --- | --- | --- |
| `schur` | Q T | A = Q T Qᴴ, with Q unitary |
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
`[[1 0][0 1]] [[0 -1][1 0]]`. For this pair, `egvl` returns `[(0,1) (0,-1)]`. For complex input
`schur` returns unitary Q and upper triangular T with A = Q T Qᴴ.

---

[← Complex numbers](complex.md) · [Manual](README.md) · [Statistics →](statistics.md)
