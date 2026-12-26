# Advanced statistics

**Phases 1–7 are implemented, including upper-tail probabilities.**
OmaRPN supports [matrix datasets, column-wise statistics, correlation, covariance and curve fitting](../manual/statistics.md#statistics).
This proposal extends that dataset using the shared
[vector and matrix design](VECTORS_AND_MATRICES.md). See the
[statistics roadmap](../../ROADMAP.md#statistics).

## A statistics-class example

Suppose five students report how many hours they studied and their exam
scores. Each row represents one student. Each column represents one variable.

| Hours | Score |
| ---: | ---: |
| 1 | 65 |
| 2 | 70 |
| 3 | 75 |
| 4 | 85 |
| 5 | 90 |

Save the matrix as a named variable, then make a copy the active dataset.

```text
omarpn> [[1 65][2 70][3 75][4 85][5 90]] exams sto
omarpn> exams rcl stosig
omarpn> mean
X 1  [3 77]
omarpn> clear 1 2 colsig linfit lr
Y 2  57.5
X 1  6.5
omarpn> clear 6 predy
X 1  96.5
```

The fitted line is **score = 57.5 + 6.5 × hours**. Six hours lies outside
the observed range of one to five hours, so 96.5 is an extrapolation.
`clear` empties the calculator stack and keeps the data. `clsig` clears the
active data, leaving the named backup available.

To enter the same observations individually, start with `clsig` and run
`[1 65] sig+`, `[2 70] sig+`, `[3 75] sig+`, `[4 85] sig+` and
`[5 90] sig+`. Both routes must produce the same matrix.

## Dataset and command conventions

Follow the command names, operand order and stack behavior of the HP 48G
series where applicable. See [Quick Start Guide, Lesson 31](https://www.hp.com/ctg/Manual/bpia5212.pdf#page=91). Use lowercase CLI commands with `sig` for Σ
and uppercase legends on the desktop.

**ΣDAT** represents OmaRPN’s active dataset. Keep one copy of the data.
Save the selected columns and fitting model alongside it in the session,
following the ΣPAR convention. The initial interface uses commands.
Direct editing of ΣDAT and ΣPAR remains open.

## Seven implementation phases

### 1. Statistical matrix and observations

Use the real array representation and row operations from the matrix
proposal. One column preserves the current scalar workflow. The first
observation establishes the width. Check all incoming rows before changing
the dataset or consuming operands.

| CLI | Calculator legend | Proposed behavior |
| --- | --- | --- |
| `sig+` | Σ+ | Append one observation or all rows of a matrix. |
| `sig-` | Σ− | Remove the last row and return a scalar for one column or a vector otherwise. |
| `nsig` | NΣ | Push the number of rows. |
| `clsig` | CLΣ | Clear the current dataset. |
| `stosig` | STOΣ | Consume a matrix and replace the dataset. |
| `rclsig` | RCLΣ | Push an independent matrix copy and keep the dataset. |

The [Σ+ and Σ− stack diagrams](https://www.hp.com/ctg/Manual/c00442262.pdf#page=577)
cover entry and removal. Initially require an explicit vector for a single
multicolumn row. Whether `sig+` can consume several scalar levels when the
width is known remains open. Use
[STOΣ](https://www.hp.com/ctg/Manual/c00442262.pdf#page=526)
to replace the dataset. Exercise a repeated import to distinguish appending from
replacement. With the example loaded, `[6 95] sig+` followed by `sig-`
must return `[6 95]` and restore the original five rows.

Migrate older observations to an n × 1 matrix. Preserve existing fractions,
undo, redo, saved results, session switching and copy behavior. The active
dataset is independent of registers A–F and any named backup. Include
column and model settings in snapshots. Define how clearing or replacing the
dataset affects column selections, including when the dataset becomes empty.

### 2. Descriptive statistics and median

Extend `mean`, `tot`, `minsig`, `maxsig`, `var`, `pvar`, `sdev` and
`psdev` across columns. A single column returns a scalar. Multiple columns
return a vector in column order. The selected regression pair does not
restrict these commands. See the [MEAN diagram](https://www.hp.com/ctg/Manual/c00442262.pdf#page=551).

| Command | Expected result for the five rows |
| --- | --- |
| `nsig` | `5` |
| `mean` | `[3 77]` |
| `tot` | `[15 385]` |
| `minsig` | `[1 65]` |
| `maxsig` | `[5 90]` |
| `var` | `[2.5 107.5]` |
| `pvar` | `[2 86]` |
| `sdev` | `[√2.5 √107.5]` before decimal evaluation |
| `median` | `[3 75]` |

Keep sample denominators at n − 1 and population denominators at n.
Implement `median` as an **OmaRPN extension**. Sort a working copy of
each column independently, average the two central elements for even
counts and preserve the original row pairings. Consider quartiles,
percentiles and frequency summaries after selecting and documenting
their conventions.

### 3. Correlation and covariance

Use `1 2 colsig` to choose the independent column first and the dependent
column second. Include XCOL and YCOL for individual selection using
one-based column numbers. For the initial
linear case, `corr` returns Pearson’s correlation coefficient and `cov`
returns **sample covariance**. See the
[COLΣ, CORR and COV diagrams](https://www.hp.com/ctg/Manual/c00442262.pdf#page=542).

For the example, the centered sums are Sxx = 10, Syy = 430 and Sxy = 65.
Check `cov` against 65 / 4 = 16.25 and `corr` against 65 / √4300,
approximately 0.9912407072. Test negative correlation, constant columns,
invalid indices, insufficient rows and columns with large common offsets.
A constant column makes correlation undefined even when covariance is zero.

### 4. Linear regression and prediction

Use `linfit` to select the linear model. The
[LR stack diagram](https://www.hp.com/ctg/Manual/c00442262.pdf#page=550)
puts the intercept on level 2 and the slope on level 1. Check room for both
results before pushing either. For the worked example the slope is 65 / 10
and the intercept is 77 − 6.5 × 3. Check `6 predy` against 96.5 and
`77 predx` against 3. Report a singular fit for zero predictor variance
and reject inverse prediction with zero slope. Recompute from the current
data and selected columns after edits.

### 5. Nonlinear curve fitting and model selection

| CLI | Calculator legend | Model family |
| --- | --- | --- |
| `linfit` | LINFIT | Linear |
| `expfit` | EXPFIT | Exponential |
| `logfit` | LOGFIT | Logarithmic |
| `pwrfit` | PWRFIT | Power |
| `bestfit` | BESTFIT | Select a model |

The [fitting reference](../manual/statistics.md#nonlinear-fitting-and-model-selection)
documents the equations, domains, coefficients, predictions and tie order.
See the HP 48G Advanced User’s Reference, pages 3-37 and 3-177.
`bestfit` compares absolute correlations using all rows and keeps the
chosen model until the next selection.

### 6. Desktop statistics interface

[F8 Statistics](../manual/statistics.md#statistics) shows the dataset dimensions
and opens on Data. Edit data uses the shared Matrix Writer, including
spreadsheet copy and paste in TSV and CSV. Applying a draft is one undo
step. Cancelling leaves the original data and settings intact.

Regression provides column selectors, model selection, correlation,
covariance, regression coefficients and prediction. Histograms and scatter
plots remain possible follow-ups for a dedicated plot view.

### 7. Distributions and inference

The shared engine and CLI implement UTPN, UTPT, UTPC and UTPF
(HP 48G Advanced User’s Reference 3-363–366). The
[normal upper-tail command](https://www.hp.com/ctg/Manual/c00442262.pdf#page=147)
takes mean, **variance** and threshold. See the
[examples and parameter limits](../manual/statistics.md#upper-tail-probabilities).

## Proposed follow-ups

Phases 1–7 are complete. Further work is on hold. Start with phase 11
when work resumes so users can inspect the model chosen by BESTFIT.
Plotting can use the existing regression engine independently of phases 8–10.

### 8. Hypothesis testing and p-values

Start with a one-sample t test on independent observations from a normal
population with unknown variance. Require at least two observations and
positive sample variance. Report t, n − 1 degrees of freedom and p.
For greater, less and two-sided alternatives use the upper tail at t,
the upper tail at −t and twice the upper tail at |t| respectively.

### 9. Inverse distributions and confidence intervals

Add inverse upper tails for normal, Student’s t, chi-square and F distributions.
Check each quantile against its forward probability, including small tails.
Use Student’s t quantiles for mean confidence intervals under the assumptions
of phase 8. For confidence 1 − α, use α/2 in each tail for two endpoints
or α for a single lower or upper bound. Report the estimate and requested
bounds. Require 0 < α < 1.

### 10. Multiple regression

Reuse the existing `lsq` solver for multiple regression.
Require a full-rank design with an explicit intercept convention.
Report coefficients in input order, residual sum of squares and residual
degrees of freedom. Coefficient tests additionally require independent
normal errors with common variance and positive residual degrees of freedom.

### 11. Scatter plots and fitted regression curves

Implement this phase through phase 3 of the [graphical display project](GRAPHICS.md#delivery-phases).
Plot the selected X and Y columns of ΣDAT on their original scales.
Overlay the active model and identify it by name and equation so users
can compare BESTFIT with a manual selection. Keep the observations visible
if a fit fails and explain why the curve is unavailable. Give the plot its
own view and return to Regression with the column and model choices intact.

### 12. Desktop controls for distributions and inference

Expose the four upper-tail commands in F8 Statistics. Label variance and
the two F degrees of freedom explicitly. Add quantiles, tests and intervals
as the shared engine gains support. Show the chosen alternative or confidence
level alongside the result and support keyboard and touch at the minimum
window size.

## Dependencies and acceptance

Start after array storage, element access and row/column operations are
available. Descriptive statistics and simple regression can ship before
decompositions. The desktop editor depends on the Matrix Writer. The
[shared interchange plan](VECTORS_AND_MATRICES.md#shared-presentation-and-interchange)
covers multiline entry, CSV/TSV, JSON and full-precision inspection once.

Keep calculations in the shared engine at [OmaRPN precision](../manual/numbers.md#precision).
Use exact rational accumulation where feasible, stable centered sums and
high-precision evaluation of roots and transforms. Test components before
display rounding against independent reference values. Exercise scalar
session migration, whole-matrix replacement, append/remove, rollback,
full-stack failures, history, session copying, and edits through both
frontends. Failed operations must preserve operands, dataset, settings
and undo history.
