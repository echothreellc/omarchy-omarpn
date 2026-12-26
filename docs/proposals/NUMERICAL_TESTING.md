# Randomized numerical differential testing

**Design proposal · Implemented in the development branch.** See the
[roadmap](../../ROADMAP.md#v070) and
[developer instructions](../development/DEVELOPMENT.md#numerical-differential-testing).

OmaRPN stores up to 64 significant decimal digits. A calculation can look
correct at the default 10-digit display precision and still change the
answer to a later calculation. Compare the full stored result of each
generated expression with an independently computed answer. Make every
discrepancy reproducible, down to the input and the rounding step.

## A defect the first run exposed

The first million-case run with seed `4829107` found 79 differences of
one unit in the last stored place. All occurred when adding a decimal to
a previously rounded quotient. Reproduce case 15186 with either command.

```sh
bin/numeric-test --seed 4829107 --case 15186
build/omarpn-cli --full '0.00057552834894403780 0.00882631488004017365 / 0.0696161789156812705 +'
```

The second command requires a current CLI build. The division stores a
64-digit quotient. Adding the final operand gives this exact decimal sum.

```text
Exact sum    0.13482214049377287814063385648062307172884333092526612342189339415
Old result   0.1348221404937728781406338564806230717288433309252661234218933941
Corrected    0.1348221404937728781406338564806230717288433309252661234218933942
```

The sum lies exactly halfway between the two possible stored values.
Round-to-nearest with ties to even selects the one ending in 2. The binary
approximation fell just below the midpoint, so decimal conversion chose 1.
Increasing binary precision alone cannot reliably resolve an exact decimal tie.

The [decimal engine](../../src/decimal.cpp) now checks the first discarded digit
for addition, subtraction, multiplication and division. If that digit could
be 5, it reconstructs the exact rational result from the stored operands
and compares its magnitude with the decimal midpoint. Below the midpoint
it rounds toward zero, above it away from zero, and at equality it chooses
the even final digit. Other cases retain the ordinary MPFR rounding path.

The permanent `decimalMidpointsRoundToEven` regression in the
[Qt suite](../../tests/omarpn_tests.cpp) covers the original calculation,
positive and negative ties, all four operations and values on either side
of a midpoint. Replaying the 79 failures reproduced every discrepancy on
the original build and matched every reference on the corrected build.
The correction preserves the existing [storage precision](../manual/numbers.md#precision)
and session format.

## Design and independence

Line coverage tells us which code ran. Differential testing checks the
answers for a much larger set of inputs than hand-written examples can
practically cover. Keep both checks, along with targeted regression tests.

1. [The launcher](../../bin/numeric-test) builds the test-only
   `omarpn_numeric` target. It requests the pure-Python mpmath backend.
   The runner checks the backend and stops if the selection failed.
2. [The Python runner](../../tests/numeric.py) generates RPN expressions
   and independent expected answers from decimal strings and integers.
   It avoids native binary floating-point conversions for test operands.
3. [The C++ driver](../../tests/numeric_driver.cpp) receives up to 1,000
   expressions per process. Each line starts with a fresh backend and
   passes through the shared tokenizer, instruction decoder and engine.
   The driver returns the full copy value or an error prefixed with `!`.
   It never opens a saved session or runs a startup script.
4. The runner compares each response with its corresponding reference.
   Batching keeps process startup costs low. Flushing each response lets
   the runner locate the first missing result if the driver stops.

The driver is excluded from normal builds and installation. Python and
mpmath are development dependencies only.

| Calculation | Reference |
| --- | --- |
| Decimal arithmetic, roots, logs and exponentials | Python `decimal` for basic operations, square roots, logs and exponentials. Pure-Python mpmath for nth roots and powers. |
| Trigonometry and hyperbolic functions | Pure-Python mpmath with independent angle conversion |
| Fractions and factorials | Exact Python fractions and integer factorials |
| Statistics | Decimal mean and a two-pass variance centered on that mean, with separate sample and population denominators |
| Domain and range failures | Explicit expected calculator errors |

### Precision and comparison rules

OmaRPN uses at least 512 bits of MPFR working precision. The reference
uses 250 decimal digits for inexact work. It rounds each decimal stack
result to 64 significant digits, including intermediate results in chains.
For example, `1e63 1 + 1e63 -` returns 1, while `1e64 1 + 1e64 -` returns 0.
The latter addition loses the unit when the result goes onto the stack.

Compare decimals by numerical value so equivalent exponent spellings
agree. Compare reduced fraction labels and expected errors exactly.
A difference of one last-place unit fails the run. Recompute discrepancies
at 500 digits and flag a changed reference for investigation. An unstable
reference also fails the run. Never use a blanket tolerance to conceal
disagreement. A driver crash, missing response or 30-second batch timeout
also fails the run.

## Case selection

Each run begins with fixed checks for division by zero, invalid logarithms
and roots, inverse-function boundaries, tangent poles in all three angle
modes, exponent limits and cancellation. The remaining cases cycle through
16 groups. Each case has its own generator derived from the seed and
one-based case number, so a single replay can skip all preceding cases.

| Group | Inputs worth exercising |
| --- | --- |
| Arithmetic and extreme exponents | Both signs, widely separated scales, overflow and underflow |
| Cancellation and chains | Nearly equal operands and a stored quotient followed by addition |
| Exact fractions | Signed rational operands and reduction under the four basic operations |
| Statistics | Small datasets with large common offsets and small differences |
| Roots, powers, logs and exponentials | Odd roots of negative numbers, noninteger powers, inputs close to 1 and large exponents |
| Trigonometry, poles and inverse functions | DEG, RAD and GRAD, both sides of tangent poles, values just inside and outside the inverse sine and cosine domains |
| Hyperbolic functions, factorials and domain errors | Signed inputs, exact integer products and square roots of negative values |

## Running and investigating a test

Install `python-mpmath` on Arch or follow the
[local installation instructions](../development/DEVELOPMENT.md#numerical-differential-testing).
Run the launcher from the repository root.

| Command | Cases | Intended use |
| --- | ---: | --- |
| `bin/numeric-test` | 10,000 | Routine development with a new seed |
| `bin/numeric-test --extended --seed 4829107` | 100,000 | Repeatable CI check |
| `bin/numeric-test --stress --seed 4829107` | 1,000,000 | Extended validation before a release |
| `bin/numeric-test --count 2000 --seed 73` | 2,000 | Custom run |
| `bin/numeric-test --seed 4829107 --case 15186` | 1 | Reproduce a discrepancy |

The [CI workflow](https://github.com/echothreellc/omarchy-omarpn/blob/main/.github/workflows/test.yml) schedules the extended
check on x86-64 and ARM64 and uploads failure reports by architecture.
A fixed CI seed makes changes comparable across architectures. Use fresh
seeds locally to explore other inputs.

1. Inspect the first five failures printed in the terminal. The complete
   report is `build/numeric-<seed>-failures.jsonl`. Each line records the
   seed, case number, RPN input, expected answer, actual answer and issue.
2. Save the report and revision before rerunning the same seed. A single
   `--case` replay writes a separate report. Keep the original expression
   because changes to the generator can change case numbering.
3. Inspect each intermediate result with `/full`. Check operand order,
   angle mode, storage rounding and the reference formula. A disagreement
   can originate in the calculator, the reference or the test driver.
4. Reduce confirmed defects to permanent regression tests. Recheck the
   original seed, the standard suite and core coverage after the fix.

### Initial validation

| Local run | Seed | Outcome |
| --- | ---: | --- |
| Original stress run | 4829107 | 999,921 passed, 79 failed |
| Corrected stress run | 4829107 | 1,000,000 passed |
| Extended run with mpmath 1.4.1 | 73517 | 100,000 passed |
| Standard run with mpmath 1.3.0 | 2911 | 10,000 passed |

These figures describe specific local runs. The stress run took about
99 seconds on the development machine after the fix. Runtime depends on
hardware and the mix of operations.

## Limits and follow-ups

The driver checks the final x value or error. The regular suites still
cover stack effects, rollback, saved precision across launches, terminal
editing and the desktop interface. Agreement on sampled cases cannot prove
correct rounding for all inputs.

- Add randomized save and restore cycles and unit conversion chains.
- Extend the reference to [complex values](COMPLEX_NUMBERS.md), including
  both sides of branch cuts and angle conventions.
- For [vectors and matrices](VECTORS_AND_MATRICES.md), check dimensions,
  operand order, reconstruction and solver residuals on well-conditioned
  and nearly singular examples.
- For [advanced statistics](ADVANCED_STATISTICS.md), compare fitted
  coefficients, predictions, correlations and distribution tails against
  independent references.
