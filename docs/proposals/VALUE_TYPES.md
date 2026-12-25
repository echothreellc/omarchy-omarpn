# Value types before complex numbers and arrays

**Shared engine refactor implemented.** The review used revision `afb417e`
as its compatibility baseline. Complex numbers and arrays remain future
work. The refactor leaves the GUI, commands and session format unchanged.

## What already works

The stack, registers, variables, LAST X and LASTARG, program locals and saved
results carry a complete `Backend::Value`. Undo and redo snapshot calculator
state. Restore builds temporary state and validates history and results before
replacing the live session. Preserve those paths. Keep scalar arithmetic in
`decimal.cpp` and continue using full-precision decimal strings for storage.

## Risks identified at the baseline

| Location | Baseline assumption | Consequence for new types |
| --- | --- | --- |
| [Value](../../src/backend.h) | The `real` flag distinguishes words from other objects. Lists use the sentinel `{`. Quotes and program delimiters identify other kinds. | A new numeric object can accidentally enter scalar arithmetic. A display or source spelling can determine its type. |
| [State and operations](../../src/backend.cpp), [algebra](../../src/algebra.cpp) | Empty `text` identifies absent operands and unresolved variables. Even the session header selection depends on it. | A payload-only array could disappear from LASTARG or fail variable lookup. |
| [Program execution](../../src/program.cpp) and backend | Loops, conditions, statistics, waits and indices each check different combinations of flags, units and decimal text. | A blanket numeric predicate would admit invalid inputs or break existing behavior. |
| [Formatting and copy](../../src/backend.cpp) | `numbers()` handles lists recursively. Copy has a separate scalar path. | New kinds need a common full-precision representation independent of display rounding. |
| [History serialization](../../src/backend.cpp) | Each snapshot is encoded independently. The list reader starts a fresh element budget for each top-level value. | Sharing large arrays in memory still leaves potentially expensive session writes and restores. |

## Implemented design

- `Backend::Value` has a private `Kind` with Missing, Real, Word, String,
  Algebraic, Program and List. Equations remain a property of algebraic
  source. Exact and approximate fraction labels and units stay on reals.
- Default construction represents absence. Named factories create all
  other values. A list holds its items with no text payload. The session
  writer emits the original `{` marker only when encoding a list.
- Variable lookup and previous operand checks use `isMissing()`.
  `isScalar()` accepts reals and words. `isUnitlessReal()` handles conditions,
  loop counters, statistics and waits. Stack depths retain word support.
  List and string concatenation still take precedence over numeric addition.
- Copy of a committed operand uses the same full-precision formatter as
  result recall. Entry in progress keeps its original text.
- Wire tags are independent of the enum. Tags 0–4 represent scalar
  encodings, 5–7 load legacy programs and expressions, and 8–11 represent
  current programs, algebraics, strings and lists. Restore validates the
  decoded objects before replacing live state.

### Characterization cases

These observations were checked with the batch CLI at the reviewed revision.
They describe compatibility decisions for the refactor.

| Input | Expected | Why |
| --- | --- | --- |
| `1 1/1 same` | `0` | An exact fraction retains its identity. |
| `1 #1d same` | `0` | A word retains its type. |
| `42 #1d pick stack` | Two levels containing 42 | A word currently works as a stack depth. |
| `1/3 2_m #15d 3 ->list enter same` | `1` | Mixed lists compare structurally. |
| `1_m 1_m ==` | `1` | Numeric comparison accepts matching units. |

The [engine tests](../../tests/omarpn_tests.cpp) distinguish an empty
string, an empty list, zero and a missing variable. `valueSessionCompatibility`
requires byte-identical reserialization of a pre-refactor session with a
mixed list, both previous operands, redo history and a saved result.
`listsAsPreviousOperands` checks that values without text survive LAST X
and LASTARG through save and restore.

## Decisions for the next features

- **[Complex numbers](COMPLEX_NUMBERS.md)** — Add a Complex kind with two
  decimal components. Keep `(2,0)` distinct from 2 for `same`. Promote real
  operands for numerical equality and arithmetic only where supported.
  Pass exact fractions to the math layer before rounding. Reject ordered
  comparisons and real-only control flow. Save original operands before
  promotion. Test division by zero with a populated redo stack.
- **[Arrays](VECTORS_AND_MATRICES.md)** — Use explicit vector and matrix
  kinds with shared row-major storage and validated dimensions. Keep
  `[1 2]`, `[[1 2]]` and `{1 2}` distinct. Detach on edit and test that a
  stored original, previous operands and undo snapshots remain unchanged.
  Check dimension products before allocation. Measure serialized size and
  restore time with repeated edits and copies before choosing aggregate
  limits. Test that every permitted session can be reopened.
- **[Statistics](ADVANCED_STATISTICS.md)** — Reuse the matrix representation
  for the active dataset once row operations exist. Migrate existing
  observations as a single column and keep one source of truth.
- **Parsing and output** — Extend the shared tokenizer for balanced literals
  while preserving quoted function commas, strings, nested lists and the
  raw-token mode used by scripts and HP transfers. Test portable literals
  through paste, programs and full-precision copy. Keep JSON display fields
  stable and test rejection of unsupported HP transfer objects.
