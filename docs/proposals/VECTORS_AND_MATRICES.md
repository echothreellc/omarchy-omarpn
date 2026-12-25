# Vectors and matrices

**Design proposal · Not implemented.** Track progress in the [roadmap](../../ROADMAP.md#vectors-and-matrices).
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

Start with real, rectangular arrays. Use a distinct vector or matrix tag,
dimensions and a row-major sequence of numeric elements. Share immutable
data between snapshots and detach before editing. Keep shape information
even when a dimension equals one.

Parse balanced brackets as one operand in the shared tokenizer, including
inside RPN programs and lists. Preserve existing strings, quoted expressions,
list delimiters and complex pair syntax. Accept adjacent rows and spaces between rows. Reject
ragged rows, mixed scalar and row syntax, unexpected nesting and unfinished
literals as a single error. Never evaluate arbitrary commands inside an array.
Start with decimal and scientific notation. Preserve exact rational elements
when supported, and reject unsupported element types explicitly. Add complex elements in
Phase 8. Unit-bearing arrays remain outside this proposal.

Support `enter`, `pick`, `roll`, `swap`, A–F, named variables, `same`,
RPN parameters, results, LAST X, LASTARG, undo/redo and both session copy
modes. New serialized tags must preserve existing sessions. Validate shape,
element count and element types before allocating or restoring. Define
tested size and work limits for arrays, history and expensive operations
before release. Check dimension products for overflow. Measure serialized
history size and restore time with repeated edits, including arrays nested in
lists. Verify that every permitted session can be reopened.

### 2. Vector calculations

Implement the real Cartesian subset of VECTR first. These examples are
acceptance cases, with each line starting from an empty stack.

| CLI input | Expected x |
| --- | --- |
| `[1 2 3] [4 5 6] +` | `[5 7 9]` |
| `[4 5 6] [1 2 3] -` | `[3 3 3]` |
| `[1 2 3] 2 *` | `[2 4 6]` |
| `[2 4 6] 2 /` | `[1 2 3]` |
| `[3 4] abs` | `5` |
| `[1 2 3] [4 5 6] dot` | `32` |
| `[1 0 0] [0 1 0] cross` | `[0 0 1]` |

Leave two-dimensional CROSS, coordinate modes and the conversions
→V2, →V3 and V→ for a later phase. Use DOT explicitly in
examples. Expose validated pure functions to the algebraic parser with their
proper arities. For example, `'magnitude(v)=sqrt(dot(v,v))' define` followed by
`[3 4] magnitude` should return 5.

### 3. Basic matrix operations and access

Follow [matrix arithmetic](https://www.hp.com/ctg/Manual/c00442262.pdf#page=175)
and [special matrix construction](https://www.hp.com/ctg/Manual/c00442262.pdf#page=166).
Support equal-shape addition and subtraction, negation with `neg`, scalar
multiplication and division, matrix multiplication and matrix-vector products.
For multiplication, check inner dimensions before consuming either operand.

| CLI input | Expected x |
| --- | --- |
| `[[1 2 3][4 5 6]] [1 0 -1] *` | `[-2 -2]` |
| `[[1 2 3][4 5 6]] trn` | `[[1 4][2 5][3 6]]` |
| `3 idn` | `[[1 0 0][0 1 0][0 0 1]]` |
| `[[10 20][30 40]] {2 1} get` | `30` |
| `[[10 20][30 40]] {2 1} 99 put` | `[[10 20][99 40]]` |

Reuse [existing lists](../../README.md#lists) for dimensions and coordinates.
Validate their length, integer entries and bounds when used for indexing.
Extend `size`, `get` and `put` without changing list or string behavior.
Test both indexing forms on rectangular matrices. Verify named array access
separately from stack access before enabling it. Preserve the existing
named list `put` behavior, which updates the variable and returns no value.

Cover IDN, CON, RDM and RANM. Specify dimension forms,
resize order, padding and random-element range before enabling each command.

### 4. Rows, columns and submatrices

Group operations under ROW, COL and MAKE. Cover extraction, insertion, deletion,
swaps, row scaling and addition, conversion between rows or columns and
matrices, and submatrix extraction and replacement. Start with the internal
row and column access needed by [advanced statistics](ADVANCED_STATISTICS.md).
Once these are ready, work on real ΣDAT can begin. Check GETI, PUTI, SUB, REPL,
→ROW, ROW→, →COL and COL→ individually for stack order and index updates.
Keep conversion commands distinct from row and column insertion. Test
rectangular arrays and insufficient stack space for multiple outputs.

### 5. Determinants, inverses and systems

Add DET, TRACE, INV and linear solves. For `[[1 2][3 4]]`, expect a
determinant of −2, trace of 5 and inverse `[[-2 1][1.5 -0.5]]`.
Use a pivoted solve for a system and check its residual. For the
[LSQ command](https://www.hp.com/ctg/Manual/c00442262.pdf#page=505),
the coefficient matrix is y and the right-hand vector is x.
`[[1 0][1 1][1 2]] [1 2 3] lsq` should return `[1 1]`.
For underdetermined systems, LSQ must return a minimum-norm solution.
For [square matrix division](https://www.hp.com/ctg/Manual/c00442262.pdf#page=176),
the right-hand side is y and the coefficient matrix is x, reversing the
LSQ input order. Verify the solve direction with a nonsymmetric matrix
and check the residual before enabling division. Leave rectangular division
open pending verification.

### 6. Desktop Matrix Writer

Keep the main keypad compact. Offer a Matrix menu and a dedicated editor
accessible by keyboard and touch. Keep F5 Statistics, F6 Units,
F7 Complex and F8 Stack Inspector. Review any new shortcut and keypad
legends before assigning a key.

```text
Matrix Writer                              2 × 3
            1          2          3
    1       1          2          3
    2       4         [5]         6

Selected cell (2, 2)                       5
+ Row    − Row    + Col    − Col    OK    Cancel
```

Use arrows for navigation, Enter to confirm and advance, Tab to move across
columns and Escape to cancel. Display the full stored value when editing.
Support row and column changes and rectangular spreadsheet paste. Work on a
draft. OK commits one undoable edit and Cancel leaves state untouched.
Reuse the editor for ΣDAT. Test minimum, default and tall windows, both
theme variants, scrolling and translated labels.

### 7. Advanced linear algebra

Review RANK, COND, RREF, LU, LQ, QR, SCHUR, SVD, SVL, EGV and EGVL. For each decomposition specify output order,
permutations, normalization and singular cases. Test reconstruction and
residuals. Equivalent signs or eigenvector scales can describe the same
answer. Start with real results. Defer complex eigenpairs, including those
of real matrices, to Phase 8. Reject unsupported results without losing inputs.

### 8. Complex vectors and matrices

Reuse the [scalar complex syntax](../../README.md#complex-numbers) in vectors
such as `[1 (3,4)]` and matrices such as `[[(0,1) 2][3 (4,-1)]]`.
Promote real entries to complex values with zero imaginary part when any
entry is complex. Preserve complex type through zero imaginary results,
element access, storage, undo and session restore. Keep ΣDAT real.

Extend arithmetic, matrix products, determinants, inverses and solves to
mixed real and complex operands. Use the Euclidean norm, so `[3 (0,4)] abs`
returns the real value 5. Verify HP behavior for DOT and TRN before assigning
semantics. Test plain and conjugate transpose separately. For `[(0,1)]`
paired with itself, a bilinear product gives −1 and a Hermitian product
gives 1. Use distinct operands to check which argument is conjugated.
Document any extensions using the [command verification guide](../../DEVELOPMENT.md#command-verification).

Test complex eigenpairs of `[[0 -1][1 0]]` against eigenvalues ±i and
check each residual A v − λ v. Extend Matrix Writer and Stack Inspector
to show both components. Honor RECT/POLAR for display and preserve full
rectangular pairs for editing, copy and serialization.

## Shared presentation and interchange

- Align small arrays by column. Show a shape summary for large objects and
  expand with `:full` or the desktop inspector. Copy full-precision bracket
  syntax so pasted values round-trip.
- Preserve existing formatted JSON fields. Add typed array data with shape
  and decimal strings, for example
  `{"type":"matrix","shape":[2,2],"values":[["1","2"],["3","4"]]}`.
  Use the existing `typed` maps and zero-based stack row keys. Reuse scalar
  complex records for complex entries. Specify an exact fraction representation
  before enabling rational arrays.
- Coordinate multiline bracket input with the [terminal editing work](../../ROADMAP.md#terminal-experience).
  Continuation prompts should recognize incomplete input and allow cancellation.
  Single-line arrays must already work in scripts and at the prompt.
- Share one CSV/TSV reader and writer between matrices and statistics.
  Require rectangular numeric data and report the offending row and column.
  Reject missing cells rather than silently inserting zeros. Treat these
  file and terminal features as OmaRPN extensions.

## Numerical and release checks

Follow the existing [precision contract](../../README.md#precision). Use at
least 512-bit MPFR working precision and retain 64 significant decimal digits
for stored real results and each complex component. Accumulate dot products before rounding. Use GMP
rationals for supported exact operations. Keep math out of QML.

Test cancellation, nearly dependent rows, singular matrices, invalid
indices, incompatible dimensions, oversized input and old-session restore.
Check results against independent references at stored precision. On failure
preserve the stack, entry, memory and undo history. Include CLI, headless,
coverage and desktop interaction checks as applicable.
