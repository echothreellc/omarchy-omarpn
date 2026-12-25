# Graphical display

**Proposed.** Build a reusable plotting view inside the existing desktop
window. Start with regression so users can see how closely a fitted curve
follows their observations. Reuse the same axes, navigation and tracing
for functions and probability distributions. The [roadmap](../../ROADMAP.md#graphics)
tracks this project separately from statistics.

## Display modes

| Mode | What the user sees |
| --- | --- |
| Stack | The existing stack and keypad. Keep this as the default. |
| Graphics | A plot fills the window, with compact controls and a trace readout. |
| Split | A plot replaces the stack above the working keypad. |

Let users enlarge a plot by switching from Split to Graphics or resizing
the window. Preserve the current bounds and trace position across mode
changes. Back or Esc returns to the originating view. Opening, navigating
and closing a plot must preserve the stack, unfinished entry, LAST X and
calculator undo history.

## First use case

From F5 → Regression, choose the X and Y columns and open the plot.
Show observations as cyan points and the fit as a lavender line using
the active Omarchy theme. Distinguish points from lines by shape as well
as colour. Label the axes with the selected columns.

Show the active model and fitted equation. Let users switch between
LINFIT, LOGFIT, EXPFIT and PWRFIT or run BESTFIT without leaving the plot.
Keep the same bounds while comparing models. If BESTFIT selects LINFIT,
show LINFIT as the active model. If a fit fails, keep the points visible,
remove the stale curve and explain the error.

Hover over or tap a point to inspect its original coordinates. Provide
keyboard navigation between observations. Back returns to Regression
with the chosen columns and model. Explicit model changes use the existing
calculator commands and their undo behaviour.

## Terminal plotting

Share the data and sampling code across all three frontends. A plot request
selects the source, bounds and sampling budget. The engine returns labelled
series, original observation indices, breaks between curve segments and any
fit error. Keep the engine independent of Qt Quick, curses and terminal size.
The shared terminal library maps those series to a grid of character cells.

### CLI

Offer a one-shot text report at the interactive prompt. A proposed
`:plot` action would draw the current regression once in scrollback and
return to the prompt. Keep it a frontend action so existing RPN programs
and variable names retain their meaning. The following syntax is illustrative.

```text
omarpn> [[1 65][2 70][3 75][4 85][5 90]] stosig linfit
omarpn> :plot
Y2 vs X1    LINFIT    y = 57.5 + 6.5x
90 |                   .o
85 |               o...
80 |           ....
75 |       ...o
70 |   ..o.
65 |o..
   +---------------------
    1    2    3    4    5
o observation    . fit
```

Size the report to the terminal, with a fixed fallback for redirected
output. Use printable ASCII for plain text and distinguish series without
colour. Print observations over curves when they share a cell. If the
terminal is too narrow for labelled axes, offer a table of values.

For scripts, propose a separate opt-in tabular export with series identifier,
x and y columns, and a segment identifier to preserve gaps. Use stored
precision for observations and label sampled curve points separately.
Keep ordinary pipes, `--json` and `--keys` unchanged. Never insert plots,
terminal control sequences or prompts into machine output. Reserve final
syntax until command and option compatibility checks are complete.

### TUI

Open **Plot** from [F5 Statistics](TUI.md#statistics-f5). Use the available
ncursesw pane for the graph with a compact model header and trace row.
In a wide tile, show the observation table beside the graph. In a narrow
tile, switch between them while keeping the same selected observation.
Use the existing minimum-size screen when the terminal is too small.

- Move the trace through original rows, including points that share a
  cell. Show the row number, x, y and fitted value at x when available.
- Offer pan, zoom, automatic bounds and model comparison through the
  action menu. Keep navigation local to the plot while it has focus.
- Preview model changes on an isolated calculator. Enter applies a selected
  model once. Esc cancels a preview or backs out one view, eventually
  restoring the pending command and cursor.
- Repaint after resize from the same snapshot. Preserve manual bounds,
  trace selection and focus. Never resubmit input or rerun BESTFIT on resize.

Start with the CLI report and shared cell renderer when graphics phase 3
is ready. Add the interactive pane after TUI phase 4 provides F5 Statistics.
Later plotting phases can use the same report and pane for other series.

## Desktop implementation

Use native Qt Quick rendering in the existing window without an external
plotting dependency. Keep mathematical evaluation in the shared C++ engine.
Pass plot data through the desktop view layer and keep Qt Quick responsible
for presentation and input.

- Share the mapping between mathematical coordinates and screen pixels
  across axes, grid lines, points, curves, shaded regions and the cursor.
  Use the inverse mapping for pointer and touch input.
- Preserve source values at calculator precision. Convert to display
  coordinates only for drawing. Trace observations from the original data
  and evaluate traced functions at the selected argument.
- Evaluate plots against an isolated snapshot. Sampling a stored function
  must leave live calculator state unchanged. Bound the work per redraw
  and discard obsolete results after a pan, zoom or model change.
- Sample curves more densely where screen-space curvature is high.
  Break lines at undefined values and discontinuities. Clip drawing to
  the plot area.

## Delivery phases

1. **Display infrastructure.** Introduce Stack, Graphics and Split modes,
   a shared plot surface, resize handling and return navigation.
2. **Axes and interaction.** Add readable ticks, grid lines, automatic
   scaling, manual bounds and a trace cursor. Support wheel zoom, drag
   to pan, pinch gestures and keyboard equivalents. Pad constant ranges
   so a single point or horizontal line remains visible.
3. **Scatter plots and regression.** Deliver the
   [statistics phase 11](ADVANCED_STATISTICS.md#11-scatter-plots-and-fitted-regression-curves)
   workflow above. Draw predictions on the original data scales even
   when fitting uses transformed values.
4. **Function plotting.** Plot algebraic expressions and stored functions
   of one real variable. Respect the calculator’s angle mode.
5. **Probability distributions.** Draw density curves and shade the
   selected tail. Report the probability from the distribution command
   independently of the visible range or sampling density.
6. **Curve analysis.** Overlay multiple functions and locate intersections,
   roots and extrema within a selected interval. Report when a search
   cannot establish a result.
7. **Parametric and polar plots.** Support paired coordinate functions
   and radius as a function of angle, with explicit parameter ranges.

Other candidates include histograms, box plots, Argand diagrams for
complex values and two-dimensional vector diagrams.

## Verification

Test coordinate round trips, automatic bounds, clipping and discontinuities.
Use a function such as 1/x to check that no segment crosses the pole.
Compare traced predictions with PREDY and shaded probabilities with the
corresponding upper-tail commands. Verify that changing zoom leaves the
reported probability unchanged.

Exercise keyboard, mouse and touch navigation in light and dark themes
at 292 × 440, 416 × 620 and a taller size. Check that labels remain
readable, Split preserves keypad access and returning from Graphics
restores the originating panel and focus.

Check the CLI report under a pseudo-terminal and with colour disabled.
Compare exported observations with the source matrix and verify that
existing JSON and key snapshots remain byte-for-byte unchanged. Exercise
the TUI at 100 × 24 and 60 × 16, resize below its minimum and back, and
verify that an unfinished command survives tracing and cancelling a fit.
