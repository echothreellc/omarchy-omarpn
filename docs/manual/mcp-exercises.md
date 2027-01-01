# Seven complex calculation challenges

[Local MCP calculator](mcp.md#complex-arrays) · [Manual](README.md)

Copy the instruction below and one problem into a fresh agent conversation.
Replace `omarpn_preview` with your server name if needed. Keep the answer
key out of the conversation. The exercises use idealized mathematical models.

> Use only omarpn_preview for numerical calculations. Show the tools and
> operand order, retain full precision between calls and give a numerical
> check of the result. Treat vectors as columns and H as conjugate transpose.
> Report any unsupported step.

## 1. AC mesh currents

> Two clockwise mesh currents share a 1 Ω resistor. The RMS phasor equations
> are ZI = V with Z = [[3+2i, −1], [−1, 2−i]] Ω and V = [7, 1+2i] V.
> Solve for both currents and the shared current I₁ − I₂. Compute the
> complex power supplied, IᴴV. Check the result by summing the powers of
> the two private impedances and the shared resistor, counting it once.

## 2. Three-phase load imbalance

> An ideal four-wire source has phase-to-neutral RMS voltages of 120 V
> at 0°, −120° and +120°. Each phase feeds an 8+6i Ω load. Find the three
> currents and total complex power using V times conjugate current per phase.
> Now open the third load, keeping the neutral connected. Recalculate the
> power and the magnitude of the neutral current. Explain which quantities
> change and why.

## 3. Signal reconstruction

> Fit three complex amplitudes to four samples by least squares.
> A = [[1,1,1], [1,i,−1], [1,−1,1], [1,−i,−1]]
> and b = [5+i, −4, 4−i, 2+4i].
> Recover x twice, first with lsq and then with (AᴴA)⁻¹Aᴴb.
> Compare the results. Compute r = b − Ax, verify Aᴴr = 0 and report
> the percentage of energy captured, 100 ‖Ax‖²/‖b‖².

## 4. Quantum interference

> A two-state system starts in ψ = [0.6, 0.8i].
> Apply U = [[0.5+0.5i, 0.5−0.5i], [0.5−0.5i, 0.5+0.5i]].
> Verify UᴴU = I. Find the output amplitudes and the measurement
> probabilities in the original basis. Apply Uᴴ before measurement
> to check reversibility. Repeat with the initial state [0.6, −0.8i].
> Why do identical initial probabilities yield different outcomes?

## 5. Antenna interference rejection

> A three-element receiver has desired steering vector a = [1,1,1]
> and interference vector d = [1,i,−1]. Find the minimum-norm complex
> weights w satisfying wᴴa = 1 and wᴴd = 0. Verify both responses.
> For snapshot y = [5+i, 2i, −1−3i], calculate wᴴy. Compare that with
> the ordinary average of the three samples. Recover the amplitudes
> independently by fitting y to the two columns [a,d].

## 6. Sensor fusion and fault isolation

> Four sensors observe two complex quantities through the rows of
> A = [[1,0], [0,1], [1,i], [1,−i]]. The readings are
> b = [i, 1−i, 4+2i, 2]. Find the least-squares estimate and b − Ax.
> Assume exactly one faulty reading and otherwise exact data.
> Omit each sensor in turn and refit. Which omission gives a perfect fit?
> Predict the faulty reading and quantify its error.

## 7. Sensitivity to tiny perturbations

> Solve Ax = b with A = [[1,i], [1,0.000000000001+i]] and
> b = [1+i, 1.000000000001+i]. Change only the second observation to
> 1.00000000000101+i and solve again. Compute det(A), both residuals
> and the absolute amplification ‖Δx‖₂/‖Δb‖₂. Explain how two exact
> fits can lead to substantially different solutions. What happens
> if the real part of A₂₂ is set to zero?

## Answer key

1. **Mesh currents.** I = [2−i, 1+i] A and the shared current is
   1−2i A. The private impedances are 2+2i and 1−i Ω. Their powers
   are 10+10i and 2−2i VA. Adding 5 W gives 17+8i VA.
2. **Load imbalance.** The first current is 9.6−7.2i A. Rotate it by
   −120° and +120° for the other two. The balanced neutral current is
   zero. Opening phase three leaves the other currents unchanged and
   raises the neutral magnitude to 12 A. Total power falls from
   3456+2592i to 2304+1728i VA.
3. **Signal.** AᴴA = 4I. Both methods give [2+i, −1+2i, 3−i].
   The residual [1−i, −1−i, −1+i, 1+i] is orthogonal to every column.
   The fitted energy is 80 of 88, or about 90.9091%.
4. **Interference.** UᴴU = I. The first output is [0.7+0.7i, −0.1+0.1i],
   giving probabilities 0.98 and 0.02. The sign change swaps the
   probabilities through constructive and destructive interference.
   Applying Uᴴ recovers each input.
5. **Beamforming.** Solve the two-row system with rows aᴴ and dᴴ using
   `lsq`. The minimum-norm weights are [3+i, 2, 3−i]/8. The responses
   are 1 and 0. The output is 2−i, while the average is 4/3.
   The independent fit gives desired amplitude 2−i and interference 3+2i.
6. **Sensors.** The initial fit is [2+i, 1−i] with residual [−2,0,1,1].
   Only dropping sensor one gives zero remaining residual. The corrected
   estimate is [3+i, 1−i]. Sensor one reads 3 units too low in its real part.
7. **Sensitivity.** The determinant is 10⁻¹². The solutions [1,1] and
   [1−0.01i, 1.01] both have zero residual. The absolute amplification
   is √2 × 10¹². Subtracting the rows divides the observation difference
   by 10⁻¹². Removing that term makes the rows identical and the unequal
   observations inconsistent.
