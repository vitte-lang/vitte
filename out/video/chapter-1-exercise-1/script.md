# Narration script — Solving an ODE with Vitte Math

Production note: spoken narration is in English. This is a university-level numerical methods exercise. The presentation begins directly with the differential equation, with no title card or permanent video header. We implement a classical fourth-order Runge–Kutta solver in Vitte, compare it with the exact hyperbolic-sine solution, inspect convergence, and monitor a conserved quantity. The terminal prints only a compact summary.

## 00:00–07:00 — Mathematical setup

### 00:00–01:00 — The initial-value problem

We want to solve the initial-value problem y double-prime equals y, with y of zero equal to zero and y-prime of zero equal to one. The point of this exercise is not to call a library routine that already knows the answer. We will implement a numerical integrator in Vitte, then use an independent analytical solution to test it. The exact solution is the hyperbolic sine of x, but our numerical method will only see the differential equation and the initial values.

This gives us a practical way to study several important questions at once. How do we turn a second-order equation into code? What does one Runge–Kutta step actually compute? How should we compare a numerical result with an exact one? And how can we tell that the error is shrinking at the rate predicted by the method?

### 01:00–02:00 — Convert to a first-order system

Most ordinary differential equation solvers are written for first-order systems. Define a new variable v to be y-prime. Then y-prime equals v, while v-prime equals y-double-prime, which is y. Our state is therefore the pair z equals the vector containing y and v. Its derivative is the vector containing v and y.

In matrix notation, z-prime equals A times z, where A is the two-by-two matrix with zeros on the diagonal and ones off the diagonal. The initial state is the vector zero, one. That vector formulation is what the Vitte `OdeState` structure will represent. The names matter: the first field is the function value and the second field is its velocity, or first derivative.

### 02:00–03:00 — Derive the exact answer independently

The eigenvalues of A are plus one and minus one. The corresponding modes are exponential growth and exponential decay. Solving for coefficients with y of zero equal to zero and v of zero equal to one leaves one half times e to the x minus e to the negative x. That is exactly sinh of x. Its derivative is cosh of x.

This gives us two reference values at any endpoint: y exact equals sinh x, and v exact equals cosh x. Our program imports Vitte Math’s checked hyperbolic functions to obtain these references. The numerical integrator itself will only call the differential equation. Keeping those paths separate makes this a meaningful verification rather than a routine comparing its own answer with itself.

### 03:00–04:00 — The Runge–Kutta method

For a step size h, classical Runge–Kutta of order four samples the derivative four times. First, k one is the slope at the beginning. K two estimates the slope at a midpoint using k one. K three evaluates another midpoint, now using k two. K four evaluates the slope at the far endpoint using k three. The new state is the old state plus h over six times k one plus twice k two plus twice k three plus k four.

The same formula applies to both components of our state vector. The intermediate values are not four unrelated guesses. Together, their weights cancel low-order truncation terms. For a sufficiently smooth problem, one step has local truncation error proportional to h to the fifth power. Over a fixed interval, the accumulated global error is proportional to h to the fourth power.

### 04:00–05:00 — Predict the convergence ratio

That fourth-order claim gives us a test. If we halve h while keeping the endpoint fixed, the leading global error should be divided by approximately two to the fourth power, which is sixteen. Coarse steps still contain higher-order terms, so early ratios need not equal sixteen exactly. As the mesh is refined, the ratios should move toward sixteen before floating-point roundoff dominates.

We will solve to x equals three with twenty-four, forty-eight, ninety-six, and one hundred ninety-two equal steps. That range is small enough to run instantly, but fine enough to show the expected trend. We will report endpoint errors and three refinement ratios. Printing every integration step would add noise without adding evidence, so the program will print only this compact convergence summary.

### 05:00–06:00 — A conserved quantity

There is a second check that does not require the exact solution at every integration step. For the continuous system, consider v squared minus y squared. Its derivative is two times v times v-prime minus two times y times y-prime. Substitute v-prime equals y and y-prime equals v, and the two terms cancel. The quantity is constant. At the initial state it equals one, so it should remain one.

Numerical Runge–Kutta does not preserve every invariant exactly. We therefore track the maximum absolute drift from one across all steps. This is a structural diagnostic: endpoint agreement alone could hide errors that grew and later cancelled. Combining reference error, convergence rate, and invariant drift gives us three independent views of the numerical result.

### 06:00–07:00 — What the code will do

The implementation has five small pieces. A state structure holds y and v. A right-hand-side function returns v and y. A helper constructs an intermediate Runge–Kutta stage. One RK4 function performs a single step. A solver repeats that step and starts from the given initial condition. Finally, small measurement functions calculate endpoint error and maximum invariant drift.

The final program checks status values, accuracy, monotone error reduction, fourth-order refinement ratios, and the invariant. Assertions make a failed expectation stop the run with a clear failure instead of printing a success label. We are ready to build the actual Vitte implementation.

## 07:00–23:00 — Implement and verify in Vitte

### 07:00–08:00 — Begin with the state type

The source file already has its required license header. I am starting at the imports and the state declaration; I will not add another title or header. The program imports `core/assert` for executable checks and `math/hyperbolic` for the analytical reference. Then `OdeState` contains two `f64` fields: `y` and `velocity`.

Both values use the same floating-point type, but they have different mathematical meanings. The state is not an array with mysterious indices. A named structure makes the mapping from the derivation to the implementation visible, and it helps us catch swapped components while reviewing the equations.

### 08:00–09:00 — Encode the differential equation

The `ode_rhs` function is the mathematical system in code. The derivative of y is the current velocity. The derivative of velocity is the current y. We construct a new `OdeState` and return it, leaving the input unchanged. At the initial state zero, one, this right-hand side returns one, zero: y starts increasing with unit slope, while the slope itself initially has zero derivative.

This small function is the only place where the model equation is encoded. That separation is valuable. The Runge–Kutta implementation below is generic in structure: to solve another system, we would replace this right-hand side while preserving the stepping formula.

### 09:00–10:00 — Construct intermediate stages

`ode_stage` takes a base state, a derivative state, and a scale. It returns base plus scale times derivative component by component. In the RK4 calculation, the scale is either half a step or a full step. Vitte passes structures by value here, so each stage is a new state. We are not mutating a hidden global and we do not need a heap allocation for a two-number temporary.

The helper is deliberately short. If this arithmetic were duplicated four times in the integrator, it would be easier to apply a factor to one component and forget the other. Naming the operation also gives us a clean point to inspect during code review.

### 10:00–11:00 — Compute k one and k two

Inside `ode_rk4_step`, k one is the right-hand side evaluated at the current state. K two is evaluated after advancing half a step along k one. Notice that k two is a full vector derivative, not just a scalar slope. Each intermediate state contains both an approximation to y and an approximation to v.

This detail is easy to miss when a second-order equation is written in shorthand. Applying RK4 only to y while treating its derivative as fixed would not be a fourth-order solution of the original system. Both components must advance together through every stage.

### 11:00–12:00 — Compute k three and k four

K three advances another half step, this time along k two. K four advances one full step along k three. We now have the derivative samples required by the classical RK4 tableau. The second and third evaluations both occur at the midpoint in time, but they use different estimated states.

For this linear system, the implementation stays compact. In a nonlinear model, the right-hand-side function could contain much more work, while the structure of the step remains unchanged. That is why a precise state interface is worth establishing before adding the solver loop.

### 12:00–13:00 — Combine the stages

The final state uses weights one, two, two, and one. We apply the weighted sum separately to y and velocity, then multiply by the step divided by six. This is the fourth-order Butcher method written directly from its formula. There is no adaptive step controller hidden here: the user supplies a fixed number of equal steps, which makes the convergence experiment reproducible and easy to explain.

We should also keep the precondition in view. The number of steps must be positive. The internal solver has a defensive return for a nonpositive count so it avoids dividing by zero, but a general-purpose public numerical API should return an explicit invalid-argument status instead of treating that as a valid solve. Here, all counts are controlled constants in the experiment.

### 13:00–14:00 — Integrate over the interval

`ode_solve_rk4` initializes y to zero and velocity to one, exactly matching the initial conditions. It calculates h as the endpoint divided by the step count. Then a `while` loop applies one RK4 step at a time until the requested count is reached. Finally, it returns the last state.

The loop count is intentionally an integer, and the division uses an explicit conversion to `f64`. That conversion makes the arithmetic type clear. There is no table of samples because the lesson needs only endpoint values and one online invariant statistic. For an interactive solver, we could add an output buffer or callback without changing the state equations.

### 14:00–15:00 — Measure error and invariant drift

The endpoint-error helper solves the equation, calls checked `sinh` at the endpoint, and returns the absolute difference in y. The exact function’s status is checked in `main`; the helper keeps its job focused on the numerical metric. A second pass advances through the trajectory and tracks the maximum absolute value of velocity squared minus y squared minus one.

This maximum is updated only when a larger residual appears. We use a scalar accumulator, not a print inside the loop. The cost is linear in the step count, and memory use is constant. That is a useful pattern for diagnostics on a long trajectory: summarize a property while stepping instead of saving every intermediate state.

### 15:00–16:00 — Set up the experiment

At x equals three, the exact y value is sinh of three and the exact derivative is cosh of three. The main routine requests solutions at four successively refined grids. It then computes three error ratios, each comparing one grid with the next. The final state is taken from the finest grid of one hundred ninety-two steps.

The assertions are the acceptance criteria. Both checked reference calls must report the OK status. The finest solution must be within one times ten to the minus seven of both exact components. Errors must decrease at every refinement, each ratio must fall between fourteen and eighteen, and the invariant drift must stay below one times ten to the minus six.

### 16:00–17:00 — Compile and inspect a real diagnostic

Before running the valid source, I will demonstrate one ordinary typing mistake in a separate copy. I will change the first stage variable from `k1` to `k_1`, which is not declared. Now I ask the actual Vitte compiler to check that file. This is a name-resolution error; the program should be rejected before native execution.

The diagnostic points to the unknown name. I correct that one token and check the intended source. The error is useful because it identifies a source-level defect at the place where it occurs. We do not add defensive runtime printing to compensate for a compile-time mistake.

### 17:00–18:00 — Run the complete numerical experiment

Now the real source passes `vitte check`, and we run it with Vitte 2.1_01.2026 and the repository Math module. The terminal prints a single compact report. The exact endpoint is three, and sinh of three is approximately 10.0179. The numerical y and velocity are approximately 10.0179 and 10.0677.

Those rounded values are not enough on their own, so read the error lines below them. With twenty-four steps the absolute endpoint error is about 5.54 times ten to the minus five. At forty-eight steps it is about 3.65 times ten to the minus six. The values continue to fall as the grid is refined.

### 18:00–19:00 — Read the fourth-order evidence

The next two errors are about 2.34 times ten to the minus seven and 1.48 times ten to the minus eight. Each grid is twice as fine as the preceding grid. The corresponding ratios are about 15.19, 15.59, and 15.79. They move toward the theoretical value sixteen, which is the expected signature of fourth-order global convergence in this range.

If the ratio had settled near eight, we would suspect a third-order method or a coding error. If it were erratic, we would inspect the step construction, interval conversion, and the exact reference status. Here, the trend is consistent with RK4 and the chosen smooth problem.

### 19:00–20:00 — Interpret the invariant check

The largest drift in velocity squared minus y squared minus one is about 3.87 times ten to the minus eleven over the one hundred ninety-two-step run. It is not exactly zero because the numerical method accumulates rounding and truncation error. It is, however, far below the selected tolerance.

This check complements endpoint error. The reference comparison asks whether the final state matches the known solution. The invariant monitor asks whether the trajectory respects a structural property at every step. We would keep both in a serious scientific computation because they can expose different failure modes.

### 20:00–21:00 — Review the mathematical mapping

Let us map the implementation back to the equation. `state.y` is y, `state.velocity` is y-prime, and `ode_rhs` returns y-prime and y. The four `k` values are the standard RK4 slope samples. `ode_solve_rk4` applies them over a fixed interval. The hyperbolic module supplies the independent exact values, while assertions verify both accuracy and order.

For this initial condition, the exact solution is sinh x because its second derivative is itself, its value at zero is zero, and its derivative at zero is one. Those three facts verify the candidate solution directly. The numerical computation then tests whether the implementation approaches it as the step size shrinks.

### 21:00–22:00 — Limits and next improvements

This is a fixed-step demonstration, not a production adaptive integrator. It does not estimate local error to choose a step size, detect stiffness, or report a structured failure status for invalid input. It also integrates in ordinary binary64 arithmetic. Those are clear next engineering steps, but adding them now would obscure the RK4 formula we want to understand.

For a more general solver, we would return a result containing the final state, status, accepted step count, and error estimate. We would validate the interval and step count, consider overflow and non-finite states, and compare the integrator with more than one test equation. A clear baseline like this makes those extensions measurable.

### 22:00–23:00 — Synthesis

We transformed a second-order initial-value problem into a two-component first-order system, implemented one RK4 step in Vitte, and integrated it over a fixed interval. We compared the endpoint with the exact hyperbolic-sine solution, observed refinement ratios approaching sixteen, and monitored the invariant velocity squared minus y squared equals one.

The reproduction commands are `VITTE_PACKAGE_PATH="$PWD/package" ./.bin/vitte check out/video/chapter-1-exercise-1/source/exercise-1.vit` and the same command with `run`. Keep the mathematical derivation, exact reference, numerical errors, and compiler version together. That turns a plausible curve into a numerical result with evidence behind it.
