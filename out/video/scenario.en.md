# Vitte Math — one-hour numerical methods workshop

## One chapter — Vitte Math: From checked arithmetic to an orbital calculator

### Opening question

Welcome. Today we are going to write numerical software in Vitte, inspect the
mathematics behind it, and solve a real orbital calculation instead of stopping
at a list of calculator buttons. Our main equation is Kepler's equation for an
ellipse. Given eccentricity e and mean anomaly M, we need to find eccentric
anomaly E such that E minus e times sine of E equals M. Then we can turn that
solution into a distance from the central body. It is a useful problem because
it connects arithmetic, trigonometry, nonlinear equations, convergence, and
error checks in one small executable program.

The goal is not to pretend that one output proves a numerical method correct.
We will state the domain, inspect the iteration count, check the equation's
residual, compare bisection with Newton's method, and compare the result with
an independently calculated reference. When a function reports a status, we
will read it. When a floating-point value looks right on screen, we will still
test it with a tolerance instead of treating the rounded display as the full
value.

The Math package contains many modules. We will use a small verified subset:
checked integer arithmetic, roots, trigonometry, exponentials, logarithms,
factorials, and number theory. The functions have long explicit names, and
several return structures that contain both a value and a status. Those names
and structures are part of the teaching point. The package does not provide a
single magical function named math dot square root; the imported source has to
be inspected and the exact exported procedure has to compile.

There is a package compatibility issue in this environment, and we will show
it directly. The compiler checked into this repository is version
2.1_01.2026. The published Math archive is version 0.1.0 and its registry
metadata currently declares compatibility with 1.0_12.2026. Therefore the
real install command refuses it. I will not hide that result or claim that a
registry install succeeded. We can still study and compile the repository's
Math source through Vitte's supported module search path, and we will label
that workflow as a local source import.

### Compiler setup

First I want to make the executable choice explicit. On this machine the
global command named vitte points to an older installation. The compiler
binary built in this checkout reports 2.1_01.2026. If I typed only vitte and
trusted the first match on PATH, I could record one compiler version and
silently test with another. So I will ask the repository toolchain directly
for its version and help text.

Before typing init, I will show the current directory and its contents. A
temporary directory created by the operating system often includes random
punctuation in its name. Vitte derives a project name from the current
directory when no name is supplied, so that generated path can fail the
project-name rule. I hit exactly that case during this audit. The compiler
returned a real message saying that the name must begin with a letter or digit
and then contain only letters, digits, underscores, or hyphens. I created a
valid child folder called vitte-advanced-math and ran init there. That is a
real setup correction, and it keeps random scratch directory names out of the
project manifest.

The command has created vitte.toml, src/main.vit, a README, and an ignore
file. Let us inspect those exact generated files now. The manifest identifies
the package as a binary project, records its project version, points to
src/main.vit as the entry point, and names the default output path. We did not
add fields for runtime libraries, extra targets, or a Math dependency. The
compiler did not generate those fields, so I will not invent them in the
lesson.

Now I am typing the first command into the terminal: `./.bin/vitte
--version`. Notice the explicit path. I am choosing the binary inside this
checkout rather than asking the shell to search every directory in `PATH`.
That distinction is not a trick for the video; it is a reproducibility
choice. If your own shell prints a different version, stop here and inspect
`command -v vitte`, then compare it with the path you intend to use. Do not
silently continue with one compiler while recording the version of another.

[[PAUSE 120|Open the clean project, record the compiler version, then check and run its starter file.]]

### The Math API

Now I will search the configured registry for Math. The registry returns
Math version 0.1.0 and describes it as a source package for arithmetic,
numerical analysis, algebra, geometry, statistics, and transforms. The info
command provides more detail: the package depends on Core, it is published as
source, and the registry lists its compiler compatibility as 1.0_12.2026.
That compatibility field is not the same as the current local compiler
version, which is 2.1_01.2026.

I will run the exact install command in the initialized project. The command
fails with a dependency-resolution diagnostic saying there is no compatible
release of Math for Vitte 2.1_01.2026. This is an important limitation in the
current release chain. The registry has a package, the archive exists, and
the package manager can discover it; nevertheless the resolver blocks
installation because of the version constraint. Search success is not
installation success. We will leave the manifest and lockfile unchanged and
show the failure in the video exactly as it appears.

The repository also contains the Math source tree. We can inspect its
manifest and its package archive. The tracked archive's checksum matches the
digest shown by the registry. That confirms these archive bytes match the
published digest; it does not turn the source tree into a registry install.
For the examples, we will set VITTE_PACKAGE_PATH to the repository's package
directory. This is a supported module lookup setting. It lets the compiler
resolve imports such as math slash root to local source. No lock entry is
created, no installed package directory is claimed, and the course README
will retain that distinction.

For example, the root module defines math_root_sqrt with one f64 input and a
MathRootResult output. That result has a value, an estimated error, an
iteration count, and a status. The function checks for a finite nonnegative
input, then calls its scaled Newton implementation. It is not a direct call
to a platform libm routine. A negative argument returns a domain status.

The trigonometry module exposes math_trig_sind for degrees and math_trig_sin
for radians. Both return a MathTrigResult structure rather than a bare
floating-point value. The exponential module exposes math_exp_exponential,
and the logarithm module exposes math_log_ln. Factorial and number-theory
functions also return value-status structures where overflow is possible.
Before typing a call, I will keep the source file open and compare its
signature with the argument types in our program.

[[PAUSE 120|Trace one Math API from its exact import through result fields, accepted inputs, and status.]]

### Arithmetic and representation

All right, let's do arithmetic before we get hypnotized by the big orbit
program. I want a few plain values on screen first. Open the first example and
read it with me. There is an `i32`, an `i64`, and an `f64`. Those suffixes are
not decoration. They tell the compiler what sort of value we are asking it to
represent. The first integer is small. The second one is deliberately larger
than a signed 32-bit value can hold, so the example gives it the wider type.
That is a useful habit: choose the representation because the problem needs
it, not because a number happened to compile once.

Let's inspect checked arithmetic. The Math package has a checked multiply for
`i32`, and this example also checks addition and division. The call returns a
record with a value and a status. We print both for the safe sum and then the
status for overflow and division by zero. The first time I wrote this example,
I used a sum that overflowed and described it as the safe case. The result
made me stop: I had mixed up the boundary I meant to demonstrate. I changed
the safe operands to one billion and one billion, and kept two billion plus
one billion as the overflow case. Watch the two statuses instead of trusting
my label.

The multiply example uses fifty thousand times fifty thousand. That product
is two and a half billion, larger than the maximum positive signed `i32` value
of 2,147,483,647. So the checked function returns overflow. The division call
passes zero as the denominator, and it reports division by zero. We did not
ask the hardware to divide by zero and hope for a friendly result. We asked a
library function with a documented error result to validate the operation.

Now we can move from integers to floating point. Run the third example. It
adds one tenth and two tenths, prints the result, tests exact equality with
three tenths, and then compares with a tolerance. On this formatter, both
values print as `0.3`. But exact equality says false. That is not the compiler
being capricious. Most decimal fractions do not have a finite binary
representation, so the stored values are nearby binary numbers. The display
rounds them to the same short text.

The package function `math_power_relative_near` compares a scaled difference
to a tolerance. It rejects non-finite inputs and invalid tolerance values.
That is better than scattering an unexplained literal comparison through a
program, but it still does not choose the tolerance for us. A tolerance of
one times ten to the minus fourteen is a lesson example. A measurement tool,
orbit prediction, and a financial balance may need different tolerances and
different error models.

Relative tolerance also needs care near zero. If both values are close to
zero, a relative test alone can be misleading. A practical comparison often
combines an absolute tolerance and a relative tolerance. Our package helper
uses the scale of the two operands; we are going to inspect that exact code
before leaning on it. If the problem's contract needs a separate absolute
floor, write that condition explicitly. Do not copy a familiar epsilon and
call the result scientific rigor.

### Precision

Let's spend a few minutes on constants and precision, because this is where
code can look more confident than the math really is. The trigonometry module
exports `MATH_TRIG_PI` and `MATH_TRIG_TAU`. Tau is two pi. In this lesson I
will use the package's constants rather than typing a decimal approximation
into every formula. The literal is still finite precision; the named
constant just gives the number one consistent source and tells the reader
what it means.

Pi is irrational, so no finite `f64` can store it exactly. The value we see
in source is a rounded binary64 approximation written in decimal notation.
That is perfectly useful for ordinary engineering calculations, but it is
not the same thing as exact symbolic mathematics. A `const` means the binding
does not change during execution. It does not mean the value is mathematically
exact.

Take a look at the epsilon constant in `math/power`. Epsilon is a scale that
helps us reason about the spacing of nearby representable numbers around one.
It is a clue about floating-point resolution. It is not a universal error
bound for every function. Operations can magnify errors, cancel significant
digits, or accumulate roundoff. We should talk about conditioning and the
algorithm as well as the storage format.

Now run the factorial and number-theory example. Factorial twenty fits in an
unsigned 64-bit integer and gives the exact value 2,432,902,008,176,640,000.
Factorial twenty-one exceeds that type, and the package reports overflow.
This is a nice contrast with floating point: the integer answer is exact in
its supported range, and outside that range the status gives us a clear
boundary. We should not switch to a float and quietly claim that a large
factorial remains exact. Binary64 has only 53 bits of integer precision.

The same file computes the greatest common divisor of 84 and 30. Euclid's
algorithm gives 6. The least common multiple of 21 and 6 is 42. The package
computes the LCM through a checked product after dividing by the gcd, which
avoids needlessly multiplying the original pair first. Zero has a special
case: the least common multiple is zero, with success. These are small
examples, but they show how the library encodes a mathematical definition and
its edge cases.

There is a second kind of precision: uncertainty in the inputs. If an orbit's
semi-major axis is known only to a few kilometres, printing the computed
radius to twelve decimal places would not create twelve useful digits. The
numerical method has its own error, the input has measurement uncertainty,
and the model may omit physical effects. We can reduce solver residual while
the final physical answer is still limited by the input data.

Here is the distinction I want you to carry forward. Representation error is
about what the type can encode. Algorithmic error is about what our method
does. Input uncertainty is about the information we start with. Model error
is about whether the equations describe the real situation. They are related,
but they are not interchangeable. In the Kepler example, we can make the
equation residual tiny. That proves only that our computed value nearly
satisfies the simplified equation for the chosen inputs. It does not prove
that the orbit prediction is physically exact.

### Root finding

Now we can look at powers and roots. Open the example and read the imports at
the top. It asks for `math/power` and `math/root`. That is deliberately
specific. The Vitte source file does not magically see every procedure in
every package module. If I forget an import, the compiler will say the name
is unknown. We will make that mistake in a minute and fix it.

The first calculation is three to the fourth power. The result is a structure
with a value and a status. Then we ask for two to the negative third power.
That should be one over eight, or 0.125. A negative integer exponent means
reciprocal power. But there is a domain issue: zero to a negative exponent
would require division by zero. The library checks for that instead of
quietly handing back an infinite value. Look at the status for both calls.

Next is the square root of eighty-one. The output is nine, with a small error
estimate and an iteration count. The package uses a scaled Newton method for
the default square root. We can inspect `root.vitl` and follow how the
starting estimate is chosen, how the next estimate is formed, and what the
stopping rule checks. The reported error is based on the change between
iterations. It is an estimate, not a certificate that the result is
correctly rounded.

That wording matters. If I say “the error is zero,” I am making a strong
claim. Here, the package reports an estimate that gets small as the method
converges. It is useful for understanding the iteration, but we can also
independently square the answer and check the residual. For square root of x,
one simple residual is result times result minus x. If that residual is near
zero, the computed answer satisfies the equation to that scale. It still
does not prove how many correct bits were delivered for every possible input.

Let me work through three bisection steps on paper. Start with the interval
from one to two. The midpoint is 1.5. Squaring 1.5 gives 2.25, so the
function `x*x - 2` is positive there. The root must be between one and 1.5,
so that becomes the next interval. Its midpoint is 1.25, whose square is
1.5625. The function is negative, so now the interval is 1.25 to 1.5. The
next midpoint is 1.375, whose square is 1.890625. We keep the upper half.
After only three steps the interval is 1.375 to 1.5, width 0.125. Notice
what the algorithm knows: it has a bracket, not just a plausible-looking
number. Each sign test preserves that bracket.

For Newton, the same function has derivative `2*x`. Start at 1.5. The
function value is 0.25, and the derivative is 3, so the next estimate is
`1.5 - 0.25/3`, about 1.4166667. The next step moves closer again. This is
why a tangent method can win on iteration count. But the derivative is part
of the contract. If it is zero, not finite, or too small for the scale of
the problem, dividing by it is not a valid update. The caller needs a
stopping and failure policy instead of an unbounded loop.

This is a good place for a real debugging moment. I am going to remove the
root import in a scratch copy and ask the compiler to check it. Here the
function name should become unknown. I used the API in the body before
including the module. That is my mistake; the diagnostic is accurate. Add
`#import <math/root>`, run the check again, and the unknown name goes away.
If the editor shows another message, read the first error before reacting to
later messages. A parser or type checker can report follow-on problems caused
by one missing name.

[[PAUSE 180|Compare Newton and bisection on the square root example. Predict iteration counts, then check residuals.]]

### Angle units

Trigonometry is where a lot of ordinary code bugs begin with something very small: the angle is in the wrong unit. In this package, `math_trig_sin` accepts radians. `math_trig_sind` accepts degrees. The extra letter is easy to miss when you are typing, so let's make the convention visible in the source and on screen.

The unit circle gives us a picture even though this course is being recorded in a terminal. At zero radians, the point is at one on the x axis and zero on the y axis. Sine is the y coordinate. At pi over two, the point is at the top of the circle, so sine is one. At pi, the point is on the left and sine returns to zero. At three pi over two, sine is negative one. A full turn is two pi, which is tau, and we are back where we started.

That is why the package exports both pi and tau. When I want to describe a half-turn, pi is natural. When I want a full cycle, tau makes the expression `frequency * tau * time` easier to recognize. A formula should communicate the relationship, not just produce a number.

Let me show the mistake I keep making if I move too fast. I see a value of ninety and call the radian sine function, because I have ninety degrees in my head. The program does not know what I meant. Ninety radians is more than fourteen complete turns. The result is not sine of ninety degrees. This code can compile perfectly and still be wrong. The type `f64` does not carry a unit tag here. The names and a clear variable name are doing some of that documentation work, but they cannot fully protect us.

Now look at the result structure again. A successful sine call gives a value and status. If the input is not finite, the function can report that. We should not throw the status away just because the typical example succeeds. For a sequence of values, one bad input should have a defined path. That might be a diagnostic, a rejected data row, or an explicit failure result.

There are some helpful identities we can test without implementing a large table. Sine squared plus cosine squared should be close to one. Sine of negative angle should be the negative of sine of angle. Cosine is even. For our test values, we can check those properties using a tolerance. These are property checks, not just memorized single outputs. If the test fails, we have a clue about a wider range of behavior.

### Exponential and logarithmic functions

Exponential growth and logarithms show up in finance, physics, signal processing, and lots of places where values change by a factor. The Math package exposes `math_exp_exponential` for e to the power x, and `math_log_ln` for the natural logarithm. Both return result structures. We will inspect the value and the status each time.

Run the example with exponential of one. The displayed value begins 2.71828, which is a useful check against e. This implementation uses range reduction and binary scaling. Its result has an estimated error and an iteration count. In this verified run, it returns a positive status named `MATH_WARNING_APPROXIMATION`. Positive means warning here, not the same thing as a negative error status. Read the constants in the module; do not assume that zero is the only success-like code unless the API says that.

The code uses a binary decomposition and an atanh series. The default iteration limit is finite. That means there is a clear way to avoid an unbounded loop, but it does not mean every input will converge to the same quality. Inspect the returned status and error estimate. For values near the ends of the supported range, test the function separately rather than assuming the nice middle-range example tells the whole story.

Here is an application example. If a balance grows by five percent once each year for ten years, the factor is `(1 + 0.05)` to the tenth power. Multiply that factor by the starting principal. For one thousand dollars, the result is around 1,628 dollars and 89 cents before display rounding. Our small Vitte example calls the package's real-power API and prints the factor and balance. It uses fixed teaching inputs; it is not an interactive financial calculator and it does not model fees, taxes, deposits, or monthly compounding.

That distinction is useful. A formula can be correct and still answer only a narrow question. Name your assumptions. State whether the rate is nominal or effective, how often it compounds, and whether the period count is an integer. The sample is annual compounding because that is the formula we actually wrote.

Now I will type the status branch first and the value calculation second.
If the exponential status is an error, we print a short label and stop the
example. If the status is the approximation warning we observed for one,
we keep going but preserve the warning in the output. After the logarithm,
we print its status too. This is a small example of error propagation:
later computations should not erase the context of earlier warnings.

### Diagnostics and numerical errors

Let's collect the error cases instead of treating them as one generic failure. A compile-time type error, a package domain error, floating-point roundoff, and failure to converge are different events. They happen at different stages, and the repair is different for each one.

First, the type error. The compiler sees a string where `math_root_sqrt` expects an `f64`. It can reject that before producing a native program. This is a good failure. We correct the argument to `4.0`, run `vitte check` again, and the source is valid. We did not have to wait for the executable to crash and we did not have to guess what memory the bad value might touch.

Third, bad indentation. Vitte requires indentation in four-space steps in this code style. The malformed example uses two spaces. The compiler points to the line and reports that indentation must use multiples of four spaces. I correct the indentation; the body now sits one level under the procedure. That is a syntax error, separate from the type system and the math package.

Fifth, an approximation warning. `exp(1)` in this package returns a positive warning status in our test. The result is useful, but the library is telling us how it classifies that result. The program can accept a warning, display it, or reject it according to its contract. Do not write a single `if status != 0` unless all nonzero codes truly mean failure. Here they do not all mean the same thing.

Seventh, convergence. An iterative method needs a stop rule and a limit. The root APIs return an iteration count and a status. Our own Kepler methods use a maximum number of steps. If the limit is reached before the required test succeeds, we return not-converged. We do not print the last estimate as if it were a successful answer. We can still show it for debugging, but the status must make the uncertainty visible.

For Kepler's equation, `f(E) = E - e sin(E) - M`. The residual is f evaluated at our candidate. Its derivative is `1 - e cos(E)`. For an elliptical orbit with eccentricity less than one, the derivative is at least `1 - e`, which remains positive. That gives us a unique root over the interval from zero to one full turn for a mean anomaly in that range. When eccentricity approaches one, the lower derivative bound gets small, so the problem can be more sensitive. We will not hide that by choosing only a gentle input.

This also tells us why Newton's method can behave well here. The derivative does not cross zero for valid elliptic eccentricity, but it can become small near high eccentricity and anomaly near zero. We cap iterations, check the derivative, and recompute the residual after each correction. Bisection is our safer comparison method because it keeps a bracket. Neither method gets a free correctness certificate just because it returned a number.

One more category is a finite but invalid model input. The Kepler eccentricity
must be in the range from zero inclusive to one exclusive. A value of 1.2 is
finite, but it describes a hyperbolic case rather than the elliptical model
implemented here. We return the invalid-input status before starting either
iteration. That message is an application decision, not a claim that the
number 1.2 is invalid in all orbital mechanics.

### Kepler solver

We have enough pieces now to assemble a small scientific calculation. First, the compound-growth example is deliberately small. It has a rate, a year count, and a call to the real-power API. It prints a factor and a balance. That is a reusable calculation, but it is not an interactive calculator: the input values are constants, and the current lesson does not assume a terminal input API that we have not verified.

Now for the real project. We are going to solve an orbit problem. Kepler's equation for an ellipse is `E - e sin(E) = M`. The known values are eccentricity e and mean anomaly M. We want eccentric anomaly E. There is no algebraic rearrangement that gives E directly with elementary functions, so we use numerical methods.

The first decision is the domain. For an ellipse, eccentricity must be at least zero and less than one. The mean anomaly is in radians and we keep it between zero and tau. That gives a convenient bracket for the solution. If the input is outside that region, our function returns an invalid-input status before calling sine. This is better than letting a later calculation fail in a less obvious way.

I am going to type this file in layers so each compiler run has one job.
First come the imports. The conversion import is for the finite check; the
trigonometry import supplies sine, cosine, and tau; the root import is used
later for the true-anomaly component. Then I type four status constants and
the tolerance and maximum-iteration settings. Those names keep a raw integer
such as negative three from appearing without context in the solver body.

Next I type the `KeplerSolution` structure. It has four fields: eccentric
anomaly, residual, iteration count, and status. That lets both algorithms
return the same shape. A caller can print or check the outcome without
guessing whether a bare floating value means success. The small constructor
function below it fills each field explicitly. I like this because the
success and failure paths now return a complete record, even when there is
no valid anomaly to report.

Now the residual function is intentionally short. I type `E - e * sin(E) -
M` in terms of the Vitte variable names. Before we move on, check the sign:
we want the expression to be zero when Kepler's equation is satisfied. If I
had written plus `M`, my solver could still iterate and eventually return a
number, but it would be solving the wrong equation. A one-line unit test of
the residual at a known point is a good way to catch that kind of mistake.

At the top of each solver I type the finite checks before the range checks.
Then the ordinary domain comparisons follow. This ordering makes the
contract easy to read: first reject NaN and infinity, then reject finite
values outside the model's range. I am not trying to convert every invalid
input into a compiler error; the values arrive at runtime, so the solver
returns a status that the caller can inspect.

When you follow along, pause after each layer and run `vitte check`. If the
import fails, fix the import path before adding a function body. If the
structure fails, fix the declaration before creating the constructor. This
small cadence makes diagnostics easier to read. A single missing import can
make several later names unknown, and editing all of them at once obscures
the original cause.

The residual function is one line: E minus e times sine of E minus M. Keep the units consistent. E and M are both radians. The trig call takes radians. If I slip and call the degree version, the program might still compile but the equation changes. The compiler cannot infer the unit from an `f64`, so variable names and tests matter.

Let's look at bisection. We begin with lower zero and upper tau. At each step, the midpoint is halfway between them. Compute the residual. If it is small enough, return the midpoint, the residual, the number of iterations, and success. If the residual is negative, the root lies to the right, so move the lower boundary. Otherwise move the upper boundary. Then repeat, up to the maximum count.

Why does that bracket contain a root? At E equal to zero, the residual is minus M, which is not positive for M in our domain. At E equal to tau, sine is zero and the residual is tau minus M, which is not negative. The function is continuous, so it crosses zero somewhere between. And because the derivative is positive for eccentricity less than one, there is only one root in that interval. Those statements justify the bisection setup.

Now Newton's method. Start from M. Evaluate sine and cosine at the current estimate. The residual is f(E), and the derivative is `1 - e cos(E)`. Newton subtracts residual divided by derivative. We check the trig statuses, check that the derivative is positive, cap the loop at thirty-two iterations, and stop when the correction is small. Then we recompute the residual at the new estimate. That last recomputation catches a common reporting mistake: printing the residual from the old iterate next to the new value.

The correction and the residual have different units, even though both are angles here. A small correction is one convergence signal. A small residual is another. We report the residual because it directly tells us how well the returned value satisfies the equation. We use both while solving. For a production numerical library, we would analyze the stopping rule and range of inputs more deeply than this lesson project does.

The example uses eccentricity 0.8, mean anomaly 2 radians, and semi-major axis 7000 kilometres. Bisection takes about forty-two iterations for our tolerance. Newton takes about five. The displayed E is around 2.48704 radians. The residuals are about 7.8 times ten to the minus thirteen for bisection and around negative 2.2 times ten to the minus sixteen for Newton in this verified run.

Now I type Newton's derivative next to the residual. Deriving it by hand is
worth a pause: the derivative of E is one, and the derivative of negative e
times sine E is negative e times cosine E. Mean anomaly is a constant with
respect to E, so its derivative is zero. That gives `1 - e cos(E)`. The
update is `estimate -= residual / derivative`. If I accidentally use a plus
sign there, I move away from the root for this formulation. The sign in the
equation, the sign in the derivative, and the subtraction in Newton's update
all have to agree.

After the update I compute the residual again at the new estimate before
returning. That is a tiny line with a big effect on the honesty of the
output. Without it, the displayed E would refer to one iterate and the
displayed residual to the previous one. Those numbers would not describe
the same candidate. A good result structure should contain measurements of
the returned value, not stale measurements from an earlier step.

The radius formula is typed only after the solver output has a successful
status. In this fixed demonstration, both methods report success. In an
interactive application, the caller should branch on each result status
before calculating the radius. If the bisection result succeeds but Newton
does not, the program may still display the bisection answer while clearly
reporting the Newton failure. Do not silently substitute one method's value
for the other's; that would erase which algorithm actually produced it.

The orbital formula also gives us a convenient unit check. The factor in
parentheses is dimensionless, and the semi-major axis is in kilometres, so
the radius remains in kilometres. If the semi-major axis were entered in
metres, the output would be metres. The floating type does not encode those
units. We print the unit alongside the field and keep it consistent in the
variable name `semi_major_axis_km`.

As a consistency check, square the computed sine and cosine and add them.
The result should be close to one within the chosen tolerance. If it is far
away, inspect the denominator and the square-root term first. Also print
the original eccentric anomaly and both derived values on the same run so
the output is traceable. This identity check cannot certify every orbital
case, but it can catch a sign typo in one of these two formulas quickly.

There is a modeling boundary here. The equations describe the idealized
two-body ellipse. A real spacecraft trajectory may need perturbations,
forces, coordinate frames, time standards, and uncertainty estimates. Our
code is a numerical-method teaching project. The geometry is useful and
the calculation is real, but this executable does not claim to plan a
mission or predict a flight path to operational standards.

[[PAUSE 240|Change eccentricity and mean anomaly in the Kepler program. Predict both methods, then run and compare statuses and residuals.]]

### Practice

Let's finish with a few exercises. Pause the video if you need more time. The exercise folder has fifteen prompts and the solutions are separate. I will not rush through all fifteen on screen; the goal is for you to work them, not watch me read an answer key.

First exercise: extend the checked-arithmetic test with the largest signed `i32` value you can construct safely, and test the boundary just above it with a checked addition. Before you code, write down what status you expect. Then run the program and compare the actual status. The solution notes explain the selected inputs and why the test avoids overflowing while it creates the input values.

Second exercise: add sine at ninety degrees and one hundred eighty degrees. Use the degree-specific function and compare the values against one and zero with a tolerance. Then make a deliberate unit mistake by passing ninety to the radians function. What changes? The answer should remind you that a type checker cannot detect every semantic unit mismatch when both inputs are `f64`.

Third exercise: change the orbit inputs to eccentricity 0.2 and mean anomaly 1.0 radian. Predict whether Newton will need more or fewer iterations than it did for eccentricity 0.8. Run both methods. Check that both report success, inspect both residuals, and compare the two E values. Do not compare only the iteration count. Record the input values next to your output so you can reproduce the result later.

Here are short solution checks. The safe checked multiply of 125 by 8 should return 1000 and the success status. The overflow case should return the overflow status. Sine of ninety degrees should be near one. The two orbit methods should return close values, while bisection may use more iterations. The compound factor for five percent over ten annual periods should be near 1.6288946268. The tolerances are in the test file; the printed output is not the assertion.

[[PAUSE 120|Run one boundary test and one angle-unit test. Write down the expected results before compiling.]]

### Recap

Let's wrap up. We used explicit integer and floating-point types, checked arithmetic, and status values. We saw why decimal-looking values can compare differently in binary floating point. We inspected constants, roots, powers, trig functions, exponentials, logarithms, factorials, and number theory from the actual Math source.

Then we solved Kepler's equation two ways. Bisection gave us a reliable bracket. Newton converged faster on this input. We checked status, iterations, residual, units, and an independent reference before trusting the printed radius. That is a much stronger habit than asking whether the program merely compiled.

The code and exercise files are in the lesson directory. The registry cannot currently install the published Math release into this compiler version, so the working examples use the repository's local source path. That limitation is documented and visible in the actual install attempt.
