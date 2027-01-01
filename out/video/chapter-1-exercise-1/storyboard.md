# Storyboard — RK4 solution of a hyperbolic ODE

## Production setup

- Runtime: 23:00, one chapter, 30 fps, 1920 × 1080, 16:9.
- Structure: 7:00 mathematical setup (30.4%), then 16:00 Vitte implementation and verification (69.6%).
- The video begins directly on the equation. No intro card, animated logo, or permanent title banner.
- Code and compiler output are taken from `source/exercise-1.vit` and `evidence/`. The command output was produced by the local `vittec 2.1_01.2026` binary.
- The code presentation is rendered from the real Vitte source with syntax coloring and progressive focus. It is not a screen recording of the VS Code application.
- The terminal panel shows captured output from real `vitte check` and `vitte run` commands; no output values are fabricated.
- Audio is English narration generated locally with XTTS-v2 from `~/voice-clone/voix-vincent.wav`. Captions are exported as SRT and WebVTT.
- No background music is used. There are no sound effects that could compete with the explanation.

## Timeline

| Time | Picture and motion | Narration focus |
| --- | --- | --- |
| 00:00–01:00 | The equation and initial conditions appear on a clean dark canvas; a point starts moving from the initial state. | State the IVP and the verification goal. |
| 01:00–02:00 | A second-order equation splits into the paired state equations; vector and matrix form appear beside it. | Define velocity and form the first-order system. |
| 02:00–03:00 | Exponential modes combine into sinh; the derivative curve is labelled cosh. | Derive the independent exact solution and derivative. |
| 03:00–04:00 | Four RK4 slope samples appear in sequence at start, midpoint, midpoint, and endpoint. | Explain the RK4 tableau and weighted update. |
| 04:00–05:00 | A log-style error plot shows a fourth-order slope; halving h maps to an expected factor of sixteen. | Explain local/global error and refinement ratios. |
| 05:00–06:00 | The phase-plane invariant v² − y² = 1 is drawn and its derivative cancellation is written out. | Derive the conserved quantity and explain drift monitoring. |
| 06:00–07:00 | Short architecture map: state → RHS → stage → RK4 step → integration → checks. | Preview the implementation and acceptance checks. |
| 07:00–08:00 | Actual import and `OdeState` lines are revealed in a large code pane. | Explain types, names, and the mapping to the mathematics. |
| 08:00–09:00 | `ode_rhs` is typed and its two assignments are highlighted in turn. | Encode y′ = v and v′ = y. |
| 09:00–10:00 | `ode_stage` is added; arrows show component-wise base plus scaled derivative. | Build a reusable intermediate state. |
| 10:00–11:00 | k1 and k2 lines appear with a visual midpoint marker. | Compute the initial and first midpoint slopes. |
| 11:00–12:00 | k3 and k4 appear; midpoint and endpoint locations are highlighted. | Complete the four-stage tableau. |
| 12:00–13:00 | Weighted sums for y and velocity are emphasized; the 1-2-2-1 weights appear beside the code. | Implement the classical fourth-order update. |
| 13:00–14:00 | The fixed-step loop appears with the initial state and explicit integer-to-f64 conversion. | Integrate from zero to the endpoint with a controlled step count. |
| 14:00–15:00 | The absolute error helper and online maximum residual accumulator are shown. | Compare the endpoint and monitor the invariant without storing a trajectory. |
| 15:00–16:00 | Experiment constants and assertions are revealed; thresholds are called out. | Define the convergence experiment and executable checks. |
| 16:00–17:00 | A compiler pane displays the real E0501 for the temporary `k_1` typo, then transitions to the corrected source. | Read and correct a genuine unknown-name diagnostic. |
| 17:00–18:00 | Terminal panel shows the actual compact `vitte run` report. | Run the compiled program and read endpoint values and errors. |
| 18:00–19:00 | Error bars and ratios animate across 24, 48, 96, and 192 steps. | Interpret the ratios approaching sixteen. |
| 19:00–20:00 | The invariant residual is plotted across the interval; endpoint residual is marked. | Explain the maximum drift and why it complements endpoint error. |
| 20:00–21:00 | Source-to-equation mapping: fields, RHS, stages, solver, exact reference. | Review mathematical correctness and independence of the reference. |
| 21:00–22:00 | A small “fixed-step baseline” diagram lists adaptive control, error statuses, and stiffness as future extensions. | State limitations and realistic next steps. |
| 22:00–23:00 | The final equation, verified numerical values, and three checks remain on screen; fade to black. | Summarize and show exact reproduction commands. |

## Terminal evidence used on screen

`evidence/check.log` is empty because successful `vitte check` emits no diagnostics. `evidence/run.log` contains the exact numerical report rendered in the terminal scene. `evidence/diagnostic-E0501.log` is generated from a separate source copy with only `k1` changed to the undeclared name `k_1`.

## Visual accuracy notes

- The state portrait uses the exact invariant curve `v² − y² = 1`.
- The convergence graphic uses measured errors from the Vitte run, not hand-entered illustrative values.
- The x=3 exact reference uses the checked Vitte Math functions `math_hyperbolic_sinh_checked` and `math_hyperbolic_cosh_checked`.
- No screenshots containing desktop notifications, account names, or personal paths are included.
