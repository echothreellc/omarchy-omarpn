# Vectors and matrices

**Phases 1–7 implemented.** See [array entry and storage](../manual/matrices.md#real-vectors-and-matrices),
[vector calculations](../manual/matrices.md#vector-calculations),
[matrix calculations](../manual/matrices.md#matrix-calculations-and-indexing),
[row and column operations](../manual/matrices.md#rows-columns-and-submatrices) and
[linear systems](../manual/matrices.md#determinants-inverses-and-linear-systems). Track progress in the [roadmap](../../ROADMAP.md#vectors-and-matrices).
The [advanced statistics proposal](ADVANCED_STATISTICS.md) uses the same array
objects, editor and file formats.

A vector or matrix occupies one stack level, regardless of its dimensions.
A student can enter a dataset, keep a copy in a named variable, extract a
column for a calculation and edit the original later. The CLI and desktop
share the representation and arithmetic.

## A calculation from start to finish

Enter two real matrices and multiply them in stack order. The left operand
is y, the right operand is x.

```text
omarpn> [[1 2][3 4]] coefficients sto
omarpn> coefficients rcl [[5 6][7 8]] *
X 1  [[19 22]
      [43 50]]
omarpn> trn
X 1  [[19 43]
      [22 50]]
omarpn> {2 1} get
X 1  22
```

The stored matrix remains unchanged. To replace an entry and save the result,
use `coefficients rcl {2 1} 99 put coefficients sto`. The replacement is now
in row 2, column 1. Each operation can be undone.

## Array conventions

OmaRPN draws on the [HP 48G series math menus](https://literature.hpcalc.org/community/hp48g-pg-en.pdf#page=20)
for command names, operand order and stack behavior. Use lowercase commands
in the CLI and uppercase legends in menus and help. Accept both `->` and `→`
where parsing is unambiguous.

Three distinctions matter from the outset.

- `[1 2]` is a vector. `[[1 2]]` is a one-row matrix and `[[1][2]]` is a
  one-column matrix. Preserve those distinctions through `same`, storage,
  copy and recall.
- Array positions are one-based. Use a **list** such as `{2 1}` for a
  matrix coordinate. A single integer counts across rows starting at 1.
  For a matrix with three columns, position 4 and `{2 1}` select the same cell. See the
  [guide to extracting and replacing elements](https://www.hp.com/ctg/Manual/c00442262.pdf#page=171).
- Use `egv` for EGV and `egvl` for EGVL. Do not introduce `eig` as a
  second spelling. Preserve `fact` for factorial when presenting the FACTR menu.

## Eight implementation phases

### 1. Array objects, entry and storage

Vectors and rectangular matrices occupy one level each. Their row-major
storage is shared across copies and undo snapshots. Session tags 14 and 15
preserve the distinction between a vector and a one-row matrix. Restore
checks the element count and column count before reading cells, then
reparses each cell to validate its stored decimal and exact fraction.

The shared tokenizer groups bracketed literals in CLI input, RPN programs
and lists. Cells accept decimal and scientific notation and exact rational
numbers. Malformed literals fail as one operand. Commands inside brackets
never execute. Unit-bearing arrays remain outside this proposal.

Each array holds 1–1,024 cells. Each snapshot allows 10,000 cells across the
stack, registers, variables and previous arguments, including copies and
arrays inside lists. Each cell parsed during program execution costs one
additional instruction. Matrix products and solves also charge for work
based on the input and output dimensions.

### 2. Vector calculations

OmaRPN supports the real Cartesian subset of VECTR from the
[HP 48G User’s Guide, pp. 13-4–5](https://www.hp.com/ctg/Manual/c00442262.pdf#page=160).
Each example starts with an empty stack.

| CLI input | Expected x |
| --- | --- |
| `[1 2 3] [4 5 6] +` | `[5 7 9]` |
| `[4 5 6] [1 2 3] -` | `[3 3 3]` |
| `[1 2 3] 2 *` | `[2 4 6]` |
| `[2 4 6] 2 /` | `[1 2 3]` |
| `[3 4] abs` | `5` |
| `[1 2 3] [4 5 6] dot` | `32` |
| `[1 0 0] [0 1 0] cross` | `[0 0 1]` |

The HP 48G pads 2D inputs to CROSS with a zero third component. OmaRPN
currently requires three components. Coordinate modes and the conversions
→V2, →V3 and V→ remain future work.

The algebraic parser accepts `abs(x)`, `dot(y,x)` and `cross(y,x)`. For
example, `'magnitude(v)=sqrt(dot(v,v))' define` followed by `[3 4] magnitude`
returns 5. For extreme values prefer `abs`, which takes the square root
before checking the stored exponent range.

### 3. Basic matrix operations and access

The implementation follows [matrix arithmetic](https://www.hp.com/ctg/Manual/c00442262.pdf#page=175)
and [special matrix construction](https://www.hp.com/ctg/Manual/c00442262.pdf#page=166).
Matrices support equal-shape addition and subtraction, negation with `neg`,
scalar multiplication and division, matrix multiplication and matrix-vector
products. Multiplication checks inner dimensions and the 1,024-cell output
limit before computing each entry with the vector dot product.

| CLI input | Expected x |
| --- | --- |
| `[[1 2 3][4 5 6]] [1 0 -1] *` | `[-2 -2]` |
| `[[1 2 3][4 5 6]] trn` | `[[1 4][2 5][3 6]]` |
| `3 idn` | `[[1 0 0][0 1 0][0 0 1]]` |
| `[[10 20][30 40]] {2 1} get` | `30` |
| `[[10 20][30 40]] {2 1} 99 put` | `[[10 20][99 40]]` |

`size` returns `{n}` for vectors and `{rows columns}` for matrices.
`get` and `put` accept one-based positions or coordinate lists. Quoted
names address stored arrays directly. Named `put`, `con`, `rdm`, `idn` and
`trn` update the variable without pushing a result.

`idn` accepts a rounded size or a square matrix. `con` and `ranm` accept
dimensions or a template array. [Random elements](https://www.hp.com/ctg/Manual/c00442262.pdf#page=167)
range from −9 to 9 with twice the probability for zero.
[Reshaping](https://www.hp.com/ctg/Manual/c00442262.pdf#page=174) with
`rdm` preserves row order, truncates excess cells and pads with zeros.

### 4. Rows, columns and submatrices

The shared engine and CLI support ROW+, ROW−, COL+, COL−, RSWP, CSWP,
RCI and RCIJ. →ROW and →COL split arrays and return a count. ROW→ and
COL→ consume the count and assemble arrays. SUB and REPL operate on arrays.
GETI and PUTI advance in row-major order with wraparound. HP flag −64
is outside this phase. ROW and COL remain available as variable names.

The shared row and column access is ready for real ΣDAT. Tests cover
rectangular arrays, stack limits and recall of all operands after restore.

### 5. Determinants, inverses and systems

DET, TRACE and INV accept square matrices. Square division uses partial
pivoting to solve directly. INV solves against the identity. Singular
inputs return zero for DET and an error for INV or division.

Both [square division](https://www.hp.com/ctg/Manual/c00442262.pdf#page=176)
and [least squares](https://www.hp.com/ctg/Manual/c00442262.pdf#page=179)
use `b A` for Ax = b. The HP 48GX ROM agrees with the instructions on
page 14-15. The [command index](https://www.hp.com/ctg/Manual/c00442262.pdf#page=505)
reverses the operands. Rectangular systems require LSQ. A matrix right-hand
side supplies one system per column.

LSQ projects onto the column space and solves in the row space to select
the minimum-norm solution. Rank decisions use exact stored values.
For example, `[1 2 3] [[1 0][1 1][1 2]] lsq` returns `[1 1]`.
Tests check the residual for a nonsymmetric square system and its
orthogonality to the columns of A for an inconsistent system.

In programs, TRACE charges one instruction per cell. For an m × n matrix
and p right-hand sides, the other operations charge
`min(m,n) × (mn + (m+n)p)` instructions. DET uses p = 0 and INV uses p = n.

### 6. Desktop Matrix Writer

The [Matrix Writer](../manual/matrices.md#matrix-writer) opens from the desktop
Matrix menu (F7). Start a matrix
with M, a vector with V or edit x with E. Keyboard and touch input share
a scrollable table and a full-precision field. The writer accepts
rectangular spreadsheet paste and supports row and column changes.

The table model owns a draft. OK pushes or replaces an array in one
undoable step. Cancel discards the draft. The writer and table model can
be reused for ΣDAT when the [statistics interface](ADVANCED_STATISTICS.md#6-desktop-statistics-interface)
supports multivariable data.

### 7. Advanced linear algebra

All four stages operate on real inputs and return real results. The
[command verification guide](../development/DEVELOPMENT.md#command-verification)
covers HP 48GX command names, operand order, result levels and error
recovery. See the README for normalization, singular cases and limits.

Engine and CLI regressions check stored precision, reconstruction and
error recovery, including stack capacity for multiple outputs. Numerical
comparisons allow equivalent signs and bases for repeated values.

#### 7A. Rank, conditioning and row reduction

[RANK, COND and RREF](../manual/matrices.md#rank-conditioning-and-row-reduction)
are implemented for real matrices. See the HP 48G User’s Guide on
[norms and rank](https://www.hp.com/ctg/Manual/c00442262.pdf#page=173)
and [row reduction](https://www.hp.com/ctg/Manual/c00442262.pdf#page=184).
The GX ROM drops values equal to the default flag −54 cutoff in both
RANK and RREF. The flag is fixed at its default.

RANK uses one-sided Jacobi rotations at 512-bit precision to find singular
values. SVL and SVD share this calculation. RREF uses exact rational elimination
with partial pivoting and column-relative cleanup. COND uses the induced
1-norm and the Phase 5 inverse solve. The Phase 5 solvers retain their
exact rank decisions. Program work charges are the same as DET for RANK
and RREF, generalized to rectangular matrices, and INV for COND.

#### 7B. LU, LQ and QR decompositions

Implemented [LU, LQ and QR](../manual/matrices.md#lu-lq-and-qr-decompositions)
with the stack order and permutations in the
[HP 48G User’s Guide, 14-21](https://www.hp.com/ctg/Manual/c00442262.pdf#page=185).
Crout elimination uses partial row pivoting and a unit diagonal in U.
OmaRPN rejects a zero pivot that would require division by zero.
Householder QR chooses the remaining column with the largest trailing
norm. LQ applies the same operation to the transpose. Both return full
orthogonal factors. The 1,024-cell limit applies to each result.

#### 7C. Singular values and SVD

Implemented [SVL and SVD](../manual/matrices.md#singular-values-and-svd) using
the one-sided Jacobi rotations shared with RANK. Following the
[HP 48G User’s Guide, 14-22](https://www.hp.com/ctg/Manual/c00442262.pdf#page=186),
SVD returns full U (m × m), Vᵀ (n × n) and a descending vector of
min(m, n) singular values. SVL returns just the vector. Both retain small
singular values below the RANK cutoff. The calculation treats cancellation
residuals below 2⁻⁴⁴⁸ of the weighted input column norms as zero.
Tests compare reconstruction, orthogonality and repeated-value subspaces.

#### 7D. Schur decomposition and real eigenpairs

Implemented [SCHUR, EGV and EGVL](../manual/matrices.md#schur-decomposition-and-eigenpairs)
for square real matrices. See the HP 48G User’s Guide on
[eigenvectors](https://www.hp.com/ctg/Manual/c00442262.pdf#page=185) and
[Schur form](https://www.hp.com/ctg/Manual/c00442262.pdf#page=186).
SCHUR returns Q then T with A = Q T Qᵀ. Hessenberg reduction and implicit
double shifts preserve real 2 × 2 blocks for complex conjugate pairs.
The Schur iteration uses 2,048-bit GMP floats. If a block fails to split
within 512 sweeps the command reports `Undefined result` and rolls back.
EGV returns right eigenvectors in columns then the EGVL vector. A largest
component is scaled to +1. Defective matrices may repeat columns.
Phase 8 extends both eigenvalue commands to complex pairs.

### 8. Complex vectors and matrices

All [six milestones](../../ROADMAP.md#vectors-and-matrices) are implemented.
The [manual](../manual/matrices.md) covers entry, calculations and interchange.
The keypad and three-column F7 layout remain unchanged. The compatibility
checks follow the [command verification guide](../development/DEVELOPMENT.md#command-verification).

#### HP 48GX checks

The x48ng GX emulator returned the following results. The regression
cases in [tests/cli.sh](../../tests/cli.sh) use the same operands.

| Input | Result |
| --- | --- |
| `[(1,2)] [(3,4)] DOT` | `(-5,10)` (neither operand conjugated) |
| `[3 (0,4)] ABS` | `5` |
| `[[(1,2) 3]] TRN` | `[[(1,-2)][(3,0)]]` |
| `[[(1,2) 3]] CONJ` | `[[(1,-2) (3,0)]]` |
| `[[(1,2) 3][4 5]] DET` | `(-7,10)` |
| `[[0 -1][1 0]] EGVL` | the pair ±i |
| `[[1 2]] CONJ` | `[[1 2]]` |
| `[[(1,2) 3]] [1 2] * 1 GET` | `(7,2)` |
| `[(0,1) 2] [[1][1]] LSQ 1 GET` | `(1,0.5)` |
| `[[(1,1) 2][3 4]] SVL` | approximately `[5.508250365 0.8118977278]` |

Use TRN followed by CONJ for ordinary transpose of a complex matrix.
No extra key or command is necessary. For `[(5,1) (11,-2)] [[(1,1) 2][3 (4,-1)]] /`,
the GX confirmed a solution within `1E-9` of `[1 2]`. Rational elimination
gives `[(1,0) (2,0)]` exactly. Check decompositions by reconstruction
because valid bases and eigenvalue order can differ.

#### 8A. Entry, storage and display

Reuse the [scalar complex syntax](../manual/complex.md#complex-numbers) in vectors
such as `[1 (3,4)]` and matrices such as `[[(0,1) 2][3 (4,-1)]]`.
Promote real entries to complex values with zero imaginary part when any
entry is complex. Preserve complex type through element access, storage,
undo and session restore. Keep ΣDAT real.

Honor RECT/POLAR for display. Preserve full rectangular pairs for copy,
serialization and typed JSON. Test CLI highlighting, malformed cells,
raw history and compatibility with existing real arrays and sessions.

#### 8B. Complex vector arithmetic

Extend vector arithmetic, ABS, DOT and CROSS to mixed real and complex
operands. Use the Euclidean norm, so `[3 (0,4)] abs` returns the real value 5.
For `[(0,1)]` paired with itself, a bilinear product gives −1 and a Hermitian
product gives 1. Use distinct operands to check which argument is conjugated.
Preserve complex type when a complex arithmetic result has zero imaginary part.

#### 8C. Complex matrix arithmetic and transpose

Extend elementwise arithmetic, scalar operations and matrix products to
mixed operands. Test plain and conjugate transpose separately with a
nonsymmetric rectangular matrix. Document the verified TRN convention
and identify any OmaRPN extensions.

#### 8D. Determinants, inverses and linear systems

Determinants retain the complex phase by eliminating complex rows directly.
Solves and inverses use the real block matrix `[[Re A, −Im A], [Im A, Re A]]`.
This preserves the Euclidean norm for least squares, including rank-deficient
systems. Elimination and projections use exact rationals until each result
coordinate is stored. Rank, condition number and RREF remain real-only.

#### 8E. Complex decompositions and eigenpairs

Complex factors use 512-bit MPC arithmetic. QR applies column pivoting and
unitary rotations. LQ uses the adjoint. SVD uses one-sided Jacobi rotations.
The shifted QR iteration for complex Schur form also supplies eigenvectors
by back substitution. Real SCHUR keeps its 2 × 2 blocks. EGV and EGVL
support complex conjugate pairs for real input. The [reference tests](../../tests/complex_arrays.py)
check reconstruction, unitarity and eigenpair residuals.

#### 8F. Matrix Writer and compatibility audit

Extend Matrix Writer and Stack Inspector to show both components. Edit
full-precision rectangular pairs even in POLAR mode. Test editing, paste,
copy and session restore across desktop and CLI. Audit HP 48GX behavior,
program interchange, CLI highlighting, completion, help and examples.
Document intentional differences and run the numerical and release checks.

#### MCP compatibility

The [MCP array tools](../manual/mcp.md#vectors) keep their real decimal
cell schemas and bounded operation lists. The scalar complex tool takes
separate real and imaginary strings. Extending array access to agents
would need a [separate review](MCP-MATH.md#complex-arrays-after-phase-8) of input and output shapes, operation
discovery, component precision, work limits and cancellation. In particular,
the CLI can return complex eigenpairs of real matrices while the MCP
`calculate_matrix` tool restricts EGVL to a real domain.

## Shared presentation and interchange

See [Phase 3F of the TUI proposal](TUI.md#phase-3f-structured-array-inspection) for the planned read-only grid, interactive CLI tables and clipboard formats.

- Align small arrays by column. Show a shape summary for large objects and
  expand with `/full` or the desktop inspector. Copy full-precision bracket
  syntax so pasted values round-trip.
- Preserve existing formatted JSON fields. Add typed array data with shape
  and decimal strings, for example
  `{"type":"matrix","shape":[2,2],"values":[["1","2"],["3","4"]]}`.
  Use the existing `typed` maps and zero-based stack row keys. Reuse scalar
  complex records for complex entries. Exact rational cells use reduced
  fraction strings such as `"1/3"`.
- Coordinate multiline bracket input with the [terminal editing work](../../ROADMAP.md#terminal-experience).
  Continuation prompts should recognize incomplete input and allow cancellation.
  Single-line arrays must already work in scripts and at the prompt.
- Share one CSV/TSV reader and writer between matrices and statistics.
  Require rectangular numeric data and report the offending row and column.
  Reject missing cells rather than silently inserting zeros. Treat these
  file and terminal features as OmaRPN extensions.

## Numerical and release checks

Follow the existing [precision contract](../manual/numbers.md#precision). Use at
least 512-bit MPFR working precision and retain 64 significant decimal digits
for stored real results and each complex component. Accumulate dot products before rounding. Use GMP
rationals for supported exact operations. Keep math out of QML.

Test cancellation, nearly dependent rows, singular matrices, invalid
indices, incompatible dimensions, oversized input and old-session restore.
Check results against independent references at stored precision. On failure
preserve the stack, entry, memory and undo history. Include CLI, headless,
coverage and desktop interaction checks as applicable.
