# Statistics

[← Real vectors and matrices](matrices.md) · [Manual](README.md) · [Variables, lists and strings →](objects.md)

[Editing data in the TUI](#editing-data-in-the-tui) · [Desktop statistics menu](#desktop-statistics-menu) · [Correlation and covariance](#correlation-and-covariance) · [Linear regression and prediction](#linear-regression-and-prediction) · [Nonlinear fitting and model selection](#nonlinear-fitting-and-model-selection) · [Upper-tail probabilities](#upper-tail-probabilities)

## Editing data in the TUI

Open **F8**, type `edit` and press Enter. The [TUI Matrix Writer](matrices.md#tui-matrix-writer)
opens a copy of ΣDAT. An empty dataset starts with a single zero cell.
Each row represents one observation. Use Tab in the F8 menu to browse
observations without editing.

For example, start with an empty dataset and paste the following rows
into the grid.

```text
1,3
2,5
```

Ctrl+O saves the dataset and returns to the prompt. Open F8, type `lr`
and press Enter. With X column 1, Y column 2 and a linear model, the
intercept is 1 in Y and the slope is 2 in X.

Saving changes the dataset in one undo step. The stack, pending command,
fit model and column choices stay intact. If you remove a selected
column, choose a valid one with `xcol` or `ycol` before fitting. Esc
cancels the current cell edit. Esc in the grid discards the draft.
Use `clsig` to remove every observation.

## Desktop statistics menu

Press **F8** or choose **☰ → Statistics** to open the statistics menu.
The active dataset (ΣDAT) is a real matrix with one observation per row
and one variable per column. It is independent of the stack, named variables
and A–F registers.
The header shows the number of observations × columns. The menu opens
on **Data** with entry commands and descriptive statistics.

| In F8 | Action |
| --- | --- |
| E or **Edit data** | Open ΣDAT in the [Matrix Writer](matrices.md#matrix-writer) |
| R or **Regression** | Choose columns and a model, fit a curve or predict a value |
| D or **Data** | Return to data entry and descriptive statistics |

**Edit data** starts a one-cell draft when ΣDAT is empty. Edit cells or
paste a spreadsheet block in TSV or CSV format. **Apply** or Ctrl+Enter
replaces ΣDAT in one undo step, leaving the stack, unfinished entry,
selected columns and model intact. **Cancel** discards the draft. Esc or Ctrl+G first reverts an unfinished cell edit. Press again to discard the draft.
Both paths return to the same F8 tab so you can run a calculation immediately.
Use **CLΣ** to remove all observations.

On **Regression**, use − and + to select the independent and dependent
columns. Each model shows its equation. Choose one or use **BESTFIT**.
A check mark identifies the active model. These settings take effect immediately.
Choose an operation under **Calculate** to run it.
For **PREDY** or **PREDX**, enter the prediction input before opening F8.
Calculations close the menu and put the result on the stack.

## Statistics commands

| CLI and TUI | GUI | Effect |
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

## Correlation and covariance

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

## Linear regression and prediction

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

## Nonlinear fitting and model selection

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

## Upper-tail probabilities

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

---

[← Real vectors and matrices](matrices.md) · [Manual](README.md) · [Variables, lists and strings →](objects.md)
