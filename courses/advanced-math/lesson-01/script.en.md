# Full English narration — Lesson 1

This is the spoken script. Section titles are production notes and are not
spoken. The video timeline is generated from the finished recording, not from
these provisional minute labels. The spoken wording is kept plain so the
recording script can generate subtitles from the same words.

## 00:00–08:00 — Introduction to Vitte Math

### Narration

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

This is a live terminal workshop. I will type at a readable pace, inspect
files, run the actual compiler, and leave the commands visible when the
mathematics needs a moment of explanation. If I make a mistake, the program
will produce its real diagnostic. I will read the message, correct the source,
and run the command again. The terminal theme is simple and high contrast so
the source remains readable on a smaller screen.

By the end, we will have a project that finds the orbit's eccentric anomaly,
reports both numerical methods, calculates the radius, and checks its own
results. Along the way, we will solve a set of smaller exact and approximate
problems. You can pause before each exercise and compare your answer with the
separate solution notes after you have tried it.

Before we touch the first file, I want to make the standard of evidence for
this session concrete. A command returning zero tells us that one particular
operation completed. A type check tells us that the compiler accepted the
source under the rules it implemented. A run tells us that the program
produced the output we saw on this machine. A numerical assertion tells us
that a particular value met a particular comparison rule. Those are useful
facts, but they are not interchangeable. I will say which one I am showing
instead of turning every green line into a broad claim about correctness.

Keep a small notebook beside the terminal. For each experiment, write down
the input, expected result, observed result, status, and units. When a result
does not match, also write down the compiler version and the command. That
little record often saves more time than immediately changing three pieces
of code. If you are following along on a different operating system, your
formatting may differ, and the published package compatibility problem may
appear at a different command. The source and test are the same; the local
environment is not.

## 08:00–20:00 — Terminal setup and compiler verification

### Narration

First I want to make the executable choice explicit. On this machine the
global command named vitte points to an older installation. The compiler
binary built in this checkout reports 2.1_01.2026. If I typed only vitte and
trusted the first match on PATH, I could record one compiler version and
silently test with another. So I will ask the repository toolchain directly
for its version and help text.

The help command is useful for discovering the real command family. It lists
project creation, package installation, checking, building, running, and
diagnostic tools. In this CLI, a subcommand followed by the global help flag
prints the common usage page rather than a unique detailed page. That is a
small interface detail worth seeing rather than assuming. The displayed
signatures tell us that init can initialize the current folder, new can create
a named folder, and install accepts a package name with an optional version.
We will use init here because I have already entered a fresh folder with a
valid project name.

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

I will also show the initial source file. It is a small program that prints a
greeting. That gives us a clean baseline before the Math imports arrive. The
project is real and is the same directory used by the final capstone. We can
run the version command, inspect the manifest, check the starter program, and
run it before changing the project. Each of those operations gives us a
known-good point to return to if a later edit breaks the build.

Now I am typing the first command into the terminal: `./.bin/vitte
--version`. Notice the explicit path. I am choosing the binary inside this
checkout rather than asking the shell to search every directory in `PATH`.
That distinction is not a trick for the video; it is a reproducibility
choice. If your own shell prints a different version, stop here and inspect
`command -v vitte`, then compare it with the path you intend to use. Do not
silently continue with one compiler while recording the version of another.

Next I type the check command for the starter file. The program is tiny, but
the result tells us that the project can pass through the compiler before a
Math import is involved. Then I run it. We have separated “the project can
be analyzed” from “the executable can be launched”. On a development
machine those are both normal commands, but they answer slightly different
questions. If the check succeeds and the run fails, the new evidence points
us toward linking or execution rather than a syntax error in the starter.

I also want to show the environment variable in full when we reach package
source. It is scoped to one command in the examples: `VITTE_PACKAGE_PATH="$PWD/package"
./.bin/vitte run ...`. The shell expands the current repository directory,
and the compiler uses that directory as an additional source lookup root.
This does not modify the registry, rewrite the package manifest, or make the
dependency globally available. It is a transparent local development input.

Seven-minute hands-on check: create a fresh child directory with a valid
project name, initialize it, inspect every generated file, and run the
starter program. Then deliberately run the global `vitte --version` and the
repository-local version command side by side. Record both. If they differ,
write down which one the lesson will use and why. Do not edit the manifest
until you understand what the initializer actually generated.

[[PAUSE 300| Initialize a clean project, inspect its generated manifest, and compare the global and checkout compiler versions.]]

## 20:00–32:00 — Math module architecture and imports

### Narration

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

Let's inspect the folder before calling anything. Find shows the module files
for arithmetic, power, roots, trigonometry, exponentials, logarithms,
factorials, and number theory. The package includes many more modules than
we have time to explore in one lesson. I will use grep to locate exact
procedure signatures and then open the implementation around the functions
we plan to call. The module names and procedure names are not guessed from a
different language.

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

An occasional implementation detail matters here: imported modules can
depend on Core and on other Math modules. The compiler resolves and compiles
those source imports as part of the consuming Vitte program. The local package
test reports that all 53 Math .vitl modules check, and its executable package
test passes with this compiler on this host. That evidence is stronger than
checking a single file, but it still does not override the registry's
compatibility declaration or prove behavior on other platforms.

I will type one import now, slowly enough to read it: `#import
<math/root>`. The angle brackets tell the compiler that this is a module
path. The module path and exported procedure name are related, but they are
not the same token. Next I type `math_root_sqrt`, with the complete prefix
visible. When I want to know what the call accepts, I open `root.vitl` and
read the procedure declaration. I do not infer an API signature from the
file name or from another language's standard library.

Let us trace one call through the source. The public procedure accepts one
`f64` and returns `MathRootResult`. The result structure is defined in that
module and includes the numeric value, an error estimate, an iteration
count, and a status. Inside the implementation, the input is checked before
the iteration begins. The iteration updates an estimate, measures a change,
and has an explicit iteration limit. We can point to those lines in source.
We cannot infer from them that every hardware and compiler combination has
the same last bit, because the package does not publish that guarantee.

This source-reading habit works for every module in today's tour. Find the
exported name, find the result type, find the status constants, and read the
branches for exceptional inputs. Then inspect the call site in the example.
If the example ignores a status, ask whether that is safe for the example's
input. In the orbit calculator I will keep the statuses visible and fix a
validation gap I noticed while preparing the recording: a NaN comparison can
slip past ordinary less-than and greater-than checks. The conversion module
already provides a finite-value predicate, so the input boundary should use
it before either solver starts.

Seven-minute source-reading exercise: choose one API from root, logarithm,
or exponential. Write its exact signature, result fields, accepted domain,
error statuses, warning statuses, default iteration limit, and stopping
condition. Then point to the source lines that support each item. If the
source does not document a precision guarantee, write “not documented” rather
than filling the gap with a guess. Compare your notes with the technical
audit after the timer.

[[PAUSE 300| Trace one Math function from its public signature through result structure, domain checks, and stopping rule.]]

## 32:00–47:00 — Integer and floating-point arithmetic

### Narration

All right, let's do arithmetic before we get hypnotized by the big orbit
program. I want a few plain values on screen first. Open the first example and
read it with me. There is an `i32`, an `i64`, and an `f64`. Those suffixes are
not decoration. They tell the compiler what sort of value we are asking it to
represent. The first integer is small. The second one is deliberately larger
than a signed 32-bit value can hold, so the example gives it the wider type.
That is a useful habit: choose the representation because the problem needs
it, not because a number happened to compile once.

Run the file. The output shows integer division, remainder, and a floating
division separately. Seventeen divided by five gives three when both operands
are integers, and the remainder is two. That is not rounding to the nearest
integer. The fractional part is represented by the remainder. If I want a
fractional quotient, I need floating operands, which is why the ratio is
written with decimal points. I am pausing here because this is one of those
details that can quietly change a financial or scientific calculation.

Now look at precedence. `2 + 3 * 4` evaluates to fourteen because multiplication
happens before addition. Parentheses make the other intent explicit and give
twenty. I still use parentheses around formulas when they help a reader. The
compiler knows the precedence table; the next person opening the file should
not have to keep the whole table in their head.

Let's inspect checked arithmetic. The Math package has a checked multiply for
`i32`, and this example also checks addition and division. The call returns a
record with a value and a status. We print both for the safe sum and then the
status for overflow and division by zero. The first time I wrote this example,
I used a sum that overflowed and described it as the safe case. The result
made me stop: I had mixed up the boundary I meant to demonstrate. I changed
the safe operands to one billion and one billion, and kept two billion plus
one billion as the overflow case. Watch the two statuses instead of trusting
my label.

That is a tiny correction, but it is the kind I want us to practice. A name
like `safe_sum` is only a claim in the source. The returned status and an
assertion are evidence. The checked arithmetic routines test bounds before
forming the overflowing result. If the operation is outside the type's range,
the result status tells us so. The value field on an error path is not a
substitute for checking status. In a real program, branch on status first.

The multiply example uses fifty thousand times fifty thousand. That product
is two and a half billion, larger than the maximum positive signed `i32` value
of 2,147,483,647. So the checked function returns overflow. The division call
passes zero as the denominator, and it reports division by zero. We did not
ask the hardware to divide by zero and hope for a friendly result. We asked a
library function with a documented error result to validate the operation.

Here is a practical rule. Before a calculation, ask whether the type can hold
the inputs and the result. For addition, the danger is not always obvious from
each operand alone. For multiplication, the product can grow much faster. For
division, zero is a domain condition. For signed values, the most negative
number has no positive counterpart in the same type. The Math API has more
checked helpers than we need today; the API table in the audit names the ones
we actually verified.

I am going to type a tiny boundary table before I run another program. The
columns are operation, input types, expected mathematical result, and
expected status. For `1_000_000_000 + 1_000_000_000`, the exact answer is two
billion and it fits in signed `i32`. For `2_000_000_000 + 1_000_000_000`,
the mathematical result is three billion and does not fit. For `50_000 *
50_000`, the product is 2.5 billion and also does not fit. For `12 / 0`,
there is no ordinary integer quotient. Writing the table first prevents us
from reverse-engineering the expected status from the output after the run.

There is a subtle point about signed integer limits. The positive maximum is
2,147,483,647, while the negative minimum is -2,147,483,648. The ranges are
not symmetric because the representation uses one bit for the sign and the
negative side includes one extra value. If we want to test the maximum, we
should construct it with an expression that is itself representable. We
must not write `max + 1` as an ordinary operation just to see what happens;
that would rely on the very overflow behavior we are trying to validate.
Use the checked API and assert the returned status.

Now I type a few result-field reads into the example. I print `value` and
`status` on separate lines, because a single compact display can hide which
field we are looking at. For the overflow call, I do not print the value as
if it were the product. It is an error payload, and the status is the
contractual signal. The API happens to initialize that payload in a
particular way, but the caller should branch on status before using it.

Here is another useful distinction: range checking is not the same thing as
input validation. A valid `i32` can still represent a semantically invalid
count, distance, index, or duration. If the domain says a count must be
nonnegative, the caller needs that domain check even though the integer
value fits perfectly in the type. The checked arithmetic helpers protect
operations; they do not decide what the application considers meaningful.

For floating-point calculations, the analogous question is not just “does
the type hold it?” but also “does the model accept it?” The expression may
produce infinity or NaN, or may be finite but outside the function's domain.
Later, our `math_conversion_is_finite` call will make that distinction
explicit. The status structure is not an excuse to leave unvalidated input
at the edge of a solver.

Now we can move from integers to floating point. Run the third example. It
adds one tenth and two tenths, prints the result, tests exact equality with
three tenths, and then compares with a tolerance. On this formatter, both
values print as `0.3`. But exact equality says false. That is not the compiler
being capricious. Most decimal fractions do not have a finite binary
representation, so the stored values are nearby binary numbers. The display
rounds them to the same short text.

Let me say that another way. Printed digits are a view of the value. They are
not the value itself. If I print six digits, I learn what those six digits
look like. I have not proved that two underlying `f64` values are identical,
and I have not proved that either is accurate for the model. For exact counts,
use integer types. For a numerical comparison, define what amount of error is
acceptable for the problem.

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

Quick check: if the output says two values match, ask what the comparison
means. Did we compare exact integers? Did we compare floating values with a
relative threshold? Did we check a residual? Each is evidence for a different
claim. We will use all three kinds by the time the orbit solver is done.

Take four minutes here. Add a boundary case to the checked-add example, write
down the status you expect, then run it. Do not copy the answer yet; make a
prediction first.

[[PAUSE 240| Check a signed i32 arithmetic boundary and write a status assertion.]]

There is one more short practice round after that first boundary check. Pick
two values near the signed limit and write down the exact sum on paper. Then
decide whether the checked function should return success or overflow. Run
the program and compare the status before looking at the value field. If the
result surprises you, check the literal types and the overload you imported.
Keep the test small enough that you can explain every input without a
calculator.

[[PAUSE 300| Add two checked addition boundary cases and explain the expected status before running them.]]

## 47:00–59:00 — Mathematical constants and precision

### Narration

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

For example, subtracting two nearly equal values can lose useful digits.
Suppose I take two large numbers that differ only by a small amount. Each
number may be represented with a small relative error, while their difference
has a much larger relative error. The subtraction is legal, and the output
may look ordinary, but the operation is sensitive to small perturbations.
That is a conditioning issue. Changing the tolerance after the fact does not
fix a poorly conditioned calculation.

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

Let's look at display precision. The terminal prints floating values in a
short form. It may show `2.71828` for a more detailed stored value. That does
not mean the function only calculated five digits; it means the formatter
chose a compact representation. For tests, compare against a reference with
an explicitly selected tolerance. For reports, format enough digits for the
reader and include units and conditions. For a scientific result, keep the
raw value in the program and round only when presenting it.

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

Before moving on, inspect the package source for the precision constants and
the comparison helper. Read the actual formulas; the API names alone do not
tell the whole story. We have already seen why. The display, the type, and
the returned status each tell us only part of what happened.

Take three minutes and change the tolerance in the floating-point example.
Try a tolerance that is too tight and one that is comfortably above the
observed difference. Keep the exact-equality result beside both results.

Now I want to add a second floating-point experiment, because a tolerance
comparison is only useful when we know what it is comparing. The first pair
is two alternative ways to form the same decimal-looking quantity: `0.1 +
0.2` and `0.3`. The second pair should be two values whose difference is
small relative to their scale. The third pair should be near zero, where a
relative comparison alone needs special thought. Write all three pairs down
before choosing a tolerance.

Suppose the values are about one million and differ by one ten-thousandth.
That absolute difference is 0.0001, and its relative scale is about one
times ten to the minus ten. A relative threshold of one times ten to the
minus nine would treat that difference as close; one times ten to the minus
twelve would not. That is not a universal recommendation. It is a worked
example showing that the tolerance has units relative to the scale of the
compared quantities.

Near zero, the scale of both operands can also be tiny. If one value is zero
and another is a measurement noise floor, a pure relative error may not
match the application's intent. A combined rule often looks like an
absolute tolerance plus a relative tolerance multiplied by a scale. This
package helper implements a scaled comparison, so inspect its exact formula
before reusing it for data near zero. If you need a separate absolute floor,
write it explicitly and test it.

I am now typing three named constants: one for a generous tolerance, one for
a tight tolerance, and one for the absolute floor used in the near-zero
case. The names tell us which experiment is which. I print the raw
difference as well as the boolean result. That is more useful than just
seeing `true` or `false`, because it shows how far we are from the boundary.
When we build automated tests, we assert a rule and keep the raw values in
the failure message or the debug output.

Take seven minutes to edit the precision example. Add the three pairs, write
your expected comparison beside each, and run once with the tight threshold
and once with the loose threshold. Record the observed differences. Then
add an absolute check for the near-zero pair and explain why it changes the
interpretation.

[[PAUSE 180| Compare 0.1 plus 0.2 with 0.3 using exact equality and a tolerance.]]

[[PAUSE 300| Compare scaled and near-zero floating values, print raw differences, and justify the selected tolerance.]]

## 59:00–75:00 — Powers, roots and verified Math APIs

### Narration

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

I want to slow down on the return type because it can feel repetitive when
you first use this library. Why not just return a float? Because the function
can fail or report an exceptional condition, and a bare number does not leave
room for that status. The result structure makes the possibility visible in
the type. In our own code, we should read status before treating the value as
a successful answer.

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

The cube root of twenty-seven is three. Negative values are meaningful for
odd roots, unlike square root, so domain rules differ by function. The
negative square root in the example gives a domain status. It does not
attempt to return a complex number, because this API is a real-valued root
API. If the problem requires complex arithmetic, we need a complex type and
an API that says so.

Let's compare two square-root methods for the value two. The root example
calls the default Newton method and a bisection method with the package's
default options. Newton usually gets close in fewer iterations once its
starting estimate is reasonable. Bisection is slower, but it maintains an
interval with the answer inside, provided the initial interval brackets a
root and the function behaves continuously there. Those are different kinds
of evidence and different tradeoffs.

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

The root API's default method is not identical to this handwritten Newton
iteration; we are comparing general ideas and then inspecting the exact
package implementation. Keep those claims separate. A library may scale its
initial estimate and use a particular tolerance. Our capstone's Newton
iteration solves a different equation and evaluates a different derivative.
The shared lesson is the structure: choose a starting point, compute a
residual and derivative, update, and verify a stopping condition.

One common test-design trap is to choose only perfect squares. If the input
is 81, the result 9 is easy to recognize, but we have learned little about
the approximation near an irrational answer. Add `sqrt(2)` and `sqrt(10)` to
the experiment. Compare the returned values against trusted reference
digits only within a stated tolerance, then also compute `root * root - x`.
The reference difference and equation residual answer different questions.
The first compares two implementations; the second measures how well the
candidate satisfies the equation it was meant to solve.

For `x*x - 2`, the root is square root of two. At the endpoints one and two,
the function is negative and positive respectively. So the root lies in
that interval. Bisection halves the interval each step. After n iterations,
the interval is roughly its starting width divided by two to the n. That is
why the iteration count gives an easy worst-case bound. Newton uses a tangent
line and can converge much faster, but a poor starting point or a bad
derivative can make it leave the safe region. For this simple function near
two, it behaves well.

This is a good place for a real debugging moment. I am going to remove the
root import in a scratch copy and ask the compiler to check it. Here the
function name should become unknown. I used the API in the body before
including the module. That is my mistake; the diagnostic is accurate. Add
`#import <math/root>`, run the check again, and the unknown name goes away.
If the editor shows another message, read the first error before reacting to
later messages. A parser or type checker can report follow-on problems caused
by one missing name.

Now let's make a different mistake on purpose and let the type checker catch
it. The square-root function expects an `f64`. I will type the word `four` as
a string argument. This is not a floating-point precision problem; it is a
type mismatch before the program runs. The compiler points to the argument
and says that `str` is not assignable to `f64`. I replace it with `4.0`, rerun
the check, and inspect the value. That is the useful rhythm: look at the
location, understand the expected type, change one thing, run again.

Here is a mistake I made while writing the example. I initially added a call
that the package did not expose under the name I expected. I had guessed the
shape from another language. The compiler said the object was unknown. I
stopped guessing, searched the module, read the exact procedure signature,
and then used the exported name. That is why the examples have long names.
They are less pretty than `sqrt`, but they make the module boundary and
contract easier to check.

Before we leave roots, run the example and look at the iterations and
residual. Do not compare only the number of loops. A fast method that returns
the wrong root is not better. Do not compare only the displayed digits
either. Use the equation residual, status, and a reference value. In a real
system, you might also impose a maximum iteration count and a failure path.
The Kepler solver will do both.

You have four minutes for this one. Predict the bisection interval after
eight halvings of the interval from one to two. Then run the methods, square
each returned value, and compare the residuals.

[[PAUSE 240| Compare Newton and bisection on sqrt(2), then check both equation residuals.]]

## 75:00–90:00 — Trigonometric functions

### Narration

Trigonometry is where a lot of ordinary code bugs begin with something very small: the angle is in the wrong unit. In this package, `math_trig_sin` accepts radians. `math_trig_sind` accepts degrees. The extra letter is easy to miss when you are typing, so let's make the convention visible in the source and on screen.

Run the trigonometry example. Sine of thirty degrees is one half. Sine of pi over six radians is also one half. Same angle, two units, two functions. The example also asks for tangent of forty-five degrees, which is one. Those are useful checkpoint values because we can reason about them without looking up a numerical table.

The unit circle gives us a picture even though this course is being recorded in a terminal. At zero radians, the point is at one on the x axis and zero on the y axis. Sine is the y coordinate. At pi over two, the point is at the top of the circle, so sine is one. At pi, the point is on the left and sine returns to zero. At three pi over two, sine is negative one. A full turn is two pi, which is tau, and we are back where we started.

That is why the package exports both pi and tau. When I want to describe a half-turn, pi is natural. When I want a full cycle, tau makes the expression `frequency * tau * time` easier to recognize. A formula should communicate the relationship, not just produce a number.

Let me show the mistake I keep making if I move too fast. I see a value of ninety and call the radian sine function, because I have ninety degrees in my head. The program does not know what I meant. Ninety radians is more than fourteen complete turns. The result is not sine of ninety degrees. This code can compile perfectly and still be wrong. The type `f64` does not carry a unit tag here. The names and a clear variable name are doing some of that documentation work, but they cannot fully protect us.

So I change the call to `math_trig_sind(90.0)` and run it again. Now the answer is one within the package's numerical behavior. We can make the mistake more obvious by naming the variable `angle_degrees`, then passing it to the radians function. A reviewer can spot the mismatch. Better yet, wrap degrees and radians in distinct types in an application that needs stronger unit safety. This Math module accepts `f64`, so that stronger distinction is not enforced by the function signature itself.

We are not claiming correctly rounded trig values for every possible input. The package source includes argument reduction and finite checks, but its public comments do not promise a precision bound for enormous angles. Our examples use ordinary values around zero and a few standard angles. If your input is a huge accumulated phase, test the actual range and error you need. Do not extrapolate the simple thirty-degree example to one trillion radians.

Now look at the result structure again. A successful sine call gives a value and status. If the input is not finite, the function can report that. We should not throw the status away just because the typical example succeeds. For a sequence of values, one bad input should have a defined path. That might be a diagnostic, a rejected data row, or an explicit failure result.

Sine and cosine appear in the Kepler project. The equation uses sine of the eccentric anomaly. The radius uses cosine of that anomaly. Both procedures take radians, and our mean anomaly is stored in radians too. We need to keep that consistent from input to output. This is a nice example of why unit labels belong in variable names and printed headings. `mean_anomaly` alone does not tell a reader its unit. The program prints “in radians” next to it.

There are some helpful identities we can test without implementing a large table. Sine squared plus cosine squared should be close to one. Sine of negative angle should be the negative of sine of angle. Cosine is even. For our test values, we can check those properties using a tolerance. These are property checks, not just memorized single outputs. If the test fails, we have a clue about a wider range of behavior.

Pause for a moment and calculate sine of forty-five degrees in your head as `sqrt(2)/2`. When you resume, compare it with the package call and compare the difference with a tolerance. The point is not to demand an exact decimal. The point is to make a prediction, measure the output, and state what difference you are willing to accept.

One more detail. Degrees-to-radians conversion multiplies by pi over 180. Radians-to-degrees multiplies by 180 over pi. These are approximate because pi is approximate in the machine. On normal values, that is entirely useful. On repeated conversions, avoid converting back and forth unnecessarily; keep one unit internally and convert at a clear input or output boundary.

The safe habit is simple. Put units in the names, put units in the output, read the exact function signature, and test a known checkpoint. If a number looks wrong, check units before blaming the trig implementation. That is often the bug, and it is usually cheaper to fix than a sophisticated numerical issue.

I am adding a small identity check to the test now. Take an angle in
radians, call both sine and cosine, square each value, and add the squares.
The result should be close to one for an ordinary finite angle. Then test
the odd symmetry of sine: the value at negative x should be close to the
negative of the value at x. Finally test cosine's even symmetry. These
properties cover more than one exact checkpoint because they relate pairs
of computations. They still do not prove the implementation over every
possible input; they give us a useful set of regression checks.

Please notice that this property test can accidentally become a test of our
comparison helper instead of a test of sine. If the helper has a bug, the
property might pass or fail for the wrong reason. That is why the package's
existing test suite also has explicit reference points, and why we inspect
the helper separately. Good tests use more than one kind of evidence.

I will type the names `angle_radians` and `angle_degrees` into the scratch
example, even though both variables have the same machine type. That costs a
few extra characters and prevents me from forgetting the unit while I read
the formula aloud. If this were an application with many conversions, I
would consider small wrapper types to make the distinction part of the type
system. Here we are being honest about the current API: both functions take
`f64`, so the compiler cannot enforce degrees versus radians.

Stop for three minutes and write down what `math_trig_sin(90.0)` means. Then
run the deliberate unit-mismatch example and compare it with the degree API.
The compiler accepts both calls. Your job is to notice that the units differ.

[[PAUSE 180| Predict the difference between sine of 90 radians and sine of 90 degrees.]]

## 90:00–102:00 — Exponentials and logarithms

### Narration

Exponential growth and logarithms show up in finance, physics, signal processing, and lots of places where values change by a factor. The Math package exposes `math_exp_exponential` for e to the power x, and `math_log_ln` for the natural logarithm. Both return result structures. We will inspect the value and the status each time.

Run the example with exponential of one. The displayed value begins 2.71828, which is a useful check against e. This implementation uses range reduction and binary scaling. Its result has an estimated error and an iteration count. In this verified run, it returns a positive status named `MATH_WARNING_APPROXIMATION`. Positive means warning here, not the same thing as a negative error status. Read the constants in the module; do not assume that zero is the only success-like code unless the API says that.

For the logarithm, `ln(10)` is about 2.302585. The log function is the inverse of the exponential over the positive real numbers: if y is ln(x), then e to y is x, within the numerical error. We can test that relationship with the package functions and a tolerance. The logarithm has a domain restriction. Zero does not have a finite natural logarithm, and negative real inputs are outside the real-valued API's domain.

The code uses a binary decomposition and an atanh series. The default iteration limit is finite. That means there is a clear way to avoid an unbounded loop, but it does not mean every input will converge to the same quality. Inspect the returned status and error estimate. For values near the ends of the supported range, test the function separately rather than assuming the nice middle-range example tells the whole story.

Here is an application example. If a balance grows by five percent once each year for ten years, the factor is `(1 + 0.05)` to the tenth power. Multiply that factor by the starting principal. For one thousand dollars, the result is around 1,628 dollars and 89 cents before display rounding. Our small Vitte example calls the package's real-power API and prints the factor and balance. It uses fixed teaching inputs; it is not an interactive financial calculator and it does not model fees, taxes, deposits, or monthly compounding.

That distinction is useful. A formula can be correct and still answer only a narrow question. Name your assumptions. State whether the rate is nominal or effective, how often it compounds, and whether the period count is an integer. The sample is annual compounding because that is the formula we actually wrote.

Let us verify the inverse relationship with two test inputs rather than one.
Choose a moderate negative x, such as negative 0.5, and a moderate positive
x, such as 0.5. Compute the exponential, pass that positive result into the
natural logarithm, and compare the recovered value with the original x.
That test exercises both functions and the connection between them. It is
not enough to compare the displayed digits by eye, so print the difference
and assert that its magnitude is within your selected tolerance.

Check the domain before drawing a conclusion. The exponential of a finite
real value is positive in exact mathematics, but a floating result may
underflow toward zero for a very negative input or overflow for a very
positive one. If the exponential call reports an overflow or underflow
warning, do not immediately feed its payload to `ln` and call the inverse
test a failure of logarithm. The earlier status changed the meaning of that
value. Treat the pair as a sequence of operations with two possible failure
points.

Now I will type the status branch first and the value calculation second.
If the exponential status is an error, we print a short label and stop the
example. If the status is the approximation warning we observed for one,
we keep going but preserve the warning in the output. After the logarithm,
we print its status too. This is a small example of error propagation:
later computations should not erase the context of earlier warnings.

For compound growth, compute the factor once and print it separately from
the balance. That makes it possible to review the financial formula without
confusing it with the starting principal. Change the annual rate and number
of years independently. Doubling the rate is not the same experiment as
doubling the time horizon, because the exponent amplifies repeated growth.
The lesson's sample assumes one compounding step per year. Monthly or
continuous compounding would require a different expression and a clear
definition of what the quoted rate means.

## 102:00–114:00 — Numerical errors and domain restrictions

### Narration

Let's collect the error cases instead of treating them as one generic failure. A compile-time type error, a package domain error, floating-point roundoff, and failure to converge are different events. They happen at different stages, and the repair is different for each one.

First, the type error. The compiler sees a string where `math_root_sqrt` expects an `f64`. It can reject that before producing a native program. This is a good failure. We correct the argument to `4.0`, run `vitte check` again, and the source is valid. We did not have to wait for the executable to crash and we did not have to guess what memory the bad value might touch.

Second, a missing import. The code names `math_root_sqrt`, but it does not import `math/root`. The compiler reports an unknown object. Add the import, rerun the check. If another diagnostic follows from the unknown result type, look at the first one and see whether the second disappears after the import. This compiler can produce a follow-on message when it cannot infer a result. We should fix the cause before trying to silence every symptom.

Third, bad indentation. Vitte requires indentation in four-space steps in this code style. The malformed example uses two spaces. The compiler points to the line and reports that indentation must use multiples of four spaces. I correct the indentation; the body now sits one level under the procedure. That is a syntax error, separate from the type system and the math package.

Fourth, a mathematical domain error. Square root of a negative real value has no real result. The function can report `MATH_ROOT_DOMAIN`. Natural logarithm of zero returns the zero-argument status; a negative input returns a domain status. Those are not compiler failures, because the program is well-typed and can ask the question at runtime. The caller needs to handle the result.

Fifth, an approximation warning. `exp(1)` in this package returns a positive warning status in our test. The result is useful, but the library is telling us how it classifies that result. The program can accept a warning, display it, or reject it according to its contract. Do not write a single `if status != 0` unless all nonzero codes truly mean failure. Here they do not all mean the same thing.

Sixth, overflow. Checked integer operations return a status rather than claiming the mathematical answer fits. The maximum representable value and the mathematical result are different ideas. For the factorial example, twenty fits in `u64` and twenty-one does not. We can test that boundary directly. For floating exponential, large inputs can overflow and very small inputs can underflow. Those are range conditions, and the API defines statuses for them.

Seventh, convergence. An iterative method needs a stop rule and a limit. The root APIs return an iteration count and a status. Our own Kepler methods use a maximum number of steps. If the limit is reached before the required test succeeds, we return not-converged. We do not print the last estimate as if it were a successful answer. We can still show it for debugging, but the status must make the uncertainty visible.

Now, the phrase “numerical error” is overloaded. Roundoff comes from finite representation. Truncation comes from stopping an approximation after finitely many terms or iterations. Residual is the amount by which a candidate fails to satisfy the equation. Forward error compares the candidate with the true answer. A small residual does not always imply small forward error when the problem is ill-conditioned. That is why we use a stable algorithm and understand the function around the root.

For Kepler's equation, `f(E) = E - e sin(E) - M`. The residual is f evaluated at our candidate. Its derivative is `1 - e cos(E)`. For an elliptical orbit with eccentricity less than one, the derivative is at least `1 - e`, which remains positive. That gives us a unique root over the interval from zero to one full turn for a mean anomaly in that range. When eccentricity approaches one, the lower derivative bound gets small, so the problem can be more sensitive. We will not hide that by choosing only a gentle input.

This also tells us why Newton's method can behave well here. The derivative does not cross zero for valid elliptic eccentricity, but it can become small near high eccentricity and anomaly near zero. We cap iterations, check the derivative, and recompute the residual after each correction. Bisection is our safer comparison method because it keeps a bracket. Neither method gets a free correctness certificate just because it returned a number.

When reading a result, check the status first, then the domain, then the error estimate or residual, and then the printed value. That order is not ceremonial. It avoids spending ten minutes polishing a number that the routine already marked as invalid. If the status says domain error, fix the input or choose a model with a different domain. If it says overflow, choose a wider representation or redesign the calculation. If it says not converged, investigate the method and stopping condition.

Here is a three-minute pause. In the terminal, classify the three examples
we just ran: the string passed to square root, the logarithm of zero, and
the positive exponential warning. Write the stage and the caller's next
action for each one.

One more category is a finite but invalid model input. The Kepler eccentricity
must be in the range from zero inclusive to one exclusive. A value of 1.2 is
finite, but it describes a hyperbolic case rather than the elliptical model
implemented here. We return the invalid-input status before starting either
iteration. That message is an application decision, not a claim that the
number 1.2 is invalid in all orbital mechanics.

The other input is an angle in radians. The code accepts values from zero
through tau for this teaching path, including the endpoints. Some libraries
would normalize an angle outside that interval. This program chooses to
reject it so our bracket and printed assumptions stay simple. Either policy
can be reasonable if it is documented and tested. A silent mixture of both
policies is where callers get surprised.

While reviewing this function, I found a case that ordinary comparisons do
not catch. NaN is unordered: checks like `value < 0` and `value >= 1` both
return false for NaN. That means “the bound comparisons did not reject it”
does not mean “the value is finite and valid.” I am adding the package's
actual `math_conversion_is_finite` call to both solver entry points. This is
not hypothetical polish. It closes the exact gap between the intended input
contract and the code we were about to record.

After the change, we check the file, run the program, and inspect the
ordinary results again. We also pass an eccentricity of exactly one and
confirm the visible invalid-input status. We do not synthesize a NaN using
an operation whose own behavior may be unclear in this language. The source
review identifies why the guard is needed, and the finite predicate is
tested elsewhere in the package. That keeps the regression example within
the language's defined operations.

[[PAUSE 180| Classify the type error, logarithm domain error, and exponential warning.]]

## 114:00–137:00 — Scientific calculator implementation

### Narration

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

Watch what I type around the bisection loop. The lower and upper bounds are
mutable because every successful iteration narrows the interval. The
midpoint is computed as lower plus half of the width. That spelling avoids
forming lower plus upper first, which can overflow for very large endpoints
even when the midpoint itself would be representable. Our current endpoints
are small, but the form is a useful habit in numerical code.

I calculate the residual at the midpoint and test its absolute size against
the tolerance. If it is small enough, I return the midpoint with the number
of completed iterations and the success code. Otherwise the sign tells us
which endpoint to move. I increment the counter exactly once per attempted
midpoint. When the loop limit is reached, I return the last estimate with
not-converged. We can inspect that estimate for debugging, but the status
prevents the caller from treating it as a guaranteed solution.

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

Before we finish the terminal pass, I want to make one small, real type
mistake on purpose. In the debugging example, the square-root call receives
the string `four`. I run the check and read E0401: the function expects an
`f64`, while this argument is a string. The compiler points to the exact
call. I switch to the corrected copy, where that argument is `4.0`, run the
check again, and the diagnostic disappears. Nothing about the numerical
algorithm changed. This is a type error caught before execution, and the
compiler's message gives us the expected type we need to fix it.

I am also typing the finite-input guard that we added during the review.
Before this correction, a NaN could pass both ordinary interval comparisons.
The status checks in the trigonometry call might eventually stop the method,
but that is a much later and less precise report. The conversion helper
lets us reject non-finite eccentricity and anomaly directly at the public
solver boundary. I run the check now; if it fails, I read the first compiler
message and correct that one issue before changing anything else.

The first attempt at a numerical program does not have to be perfect. What
matters is that we notice the assumption and can revise it. I started with
range comparisons because the ellipse domain is clear. During review, I
asked what happens to unordered values and checked the language's NaN
comparison behavior against the package source. Then I added the finite
predicate already present in Math. That is the kind of small, explainable
correction we want in a real code review: identify a concrete input, explain
why the old check misses it, and add a guard with a tested contract.

I found one more issue while checking the final source against the status
contract. The residual helper originally returned only an `f64`. It called
the package sine function but discarded the accompanying status. The
validated orbit range makes ordinary sine calls succeed in our sample, so
the printed answer did not change; still, the helper erased information it
was supposed to preserve. I changed the return type to `MathTrigResult`,
kept the sine status, and made both solvers stop with the math-error status
if the residual calculation fails. Newton also recomputes and checks the
final residual before reporting success. This is a review correction, not a
failure hidden in the output, and it keeps the source honest for future
inputs.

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

Let us connect that radius expression to the geometry instead of treating it
as a memorized formula. In the ellipse's plane, the eccentric anomaly gives
the coordinates `x = a * (cos(E) - e)` and `y = a * sqrt(1 - e*e) * sin(E)`.
The radius is the distance from the focus, so we can derive it from the
distance relation and simplify to `a * (1 - e*cos(E))`. The result is
positive for a valid ellipse: because cosine is at most one, the factor is
at least `1 - e`, and our domain requires e to stay below one. This is a
useful guard against a hidden zero denominator in the later angle formulas.

The true anomaly is the geometric angle at the focus. We do not have to
call an inverse tangent to inspect it. The sine and cosine identities can
be written directly in terms of E and e. Sine is `sqrt(1 - e*e) * sin(E)`
divided by `1 - e*cos(E)`. Cosine is `cos(E) - e` divided by that same
positive denominator. Those are the two expressions in the program. I am
keeping both values because they preserve quadrant information that a
single ratio could lose. The package source currently gives us the pieces
we verified, so this is a concrete derivation with no unverified arctangent
shortcut.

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

Then the orbital radius follows from `r = a * (1 - e cos(E))`. The program also derives sine and cosine of true anomaly from E and e. We print sine and cosine rather than pretending to have an arctangent API in the project. Every trig call has a status. We print those statuses too. The result is around 11,442.6 kilometres for these inputs.

Let's compare the values with the independent reference in the audit. It was computed with Python's standard-library math and a separate bisection calculation. The references agree to the digits justified by the residual and display. This is not a formal proof, and Python's math library is not an exact oracle. It is an independent cross-check that gives us more confidence than running the same function twice.

The recorded run uses eccentricity 0.8 and mean anomaly 2.0. The source keeps
those values visible near the bottom of the file so that changing an input
does not require changing either solver. On your copy, first set eccentricity
to 0.2 and mean anomaly to 1.0, then run the program and read both statuses.
Note the iteration counts, residuals, and difference between the two returned
anomalies. Restore the original values and try eccentricity 0.95 with mean
anomaly 0.1. That second case is closer to the edge of the ellipse model.
Watch whether Newton's correction remains well behaved and whether the
bracket still protects bisection. We are observing this implementation on
these inputs; we are not proving every high-eccentricity case by sampling two
values.

Next change eccentricity to exactly 1.0. The domain guard should return the
invalid-input status immediately, and the iteration count should remain
zero. This is a useful check of where the failure occurred. If the solver
had entered its loop and failed later, the count and status would tell a
different story. Keep both outputs on screen long enough to compare them.

After those experiments, return to the default inputs and compile and run
again. That final run belongs in your numerical test record. It ensures that
the interesting experiments did not leave the source in a modified state.
In the recorded terminal pass I show the exact compiler version, the default
input run, and the real diagnostic example. The result is reproducible only
with the same source, same compiler, package source path, and host behavior;
the command line records the first three of those conditions.

A quick honest limitation: this project is a teaching calculator with fixed input values. It is not a mission-planning tool. It omits perturbations, uncertainty propagation, time systems, coordinate transformations, and validation against flight dynamics software. What it does show is the complete path from a mathematical equation to a typed Vitte program with domain checks, two solvers, statuses, residuals, and an independent comparison.

We're going to spend six minutes changing one orbit input and checking what
actually changed. Try eccentricity 0.2 and mean anomaly 1.0, then try
eccentricity 0.95 and mean anomaly 0.1. Record E, iterations, residual, and
status for each solver. Do not just say that one method is faster; compare
the cases and say what the evidence supports.

[[PAUSE 360| Change Kepler inputs and record both solutions, iteration counts, residuals, and statuses.]]

## 137:00–147:00 — Practical exercises and solutions

### Narration

Let's finish with a few exercises. Pause the video if you need more time. The exercise folder has fifteen prompts and the solutions are separate. I will not rush through all fifteen on screen; the goal is for you to work them, not watch me read an answer key.

First exercise: extend the checked-arithmetic test with the largest signed `i32` value you can construct safely, and test the boundary just above it with a checked addition. Before you code, write down what status you expect. Then run the program and compare the actual status. The solution notes explain the selected inputs and why the test avoids overflowing while it creates the input values.

Pause here for about a minute. Try it now. If the test fails, check whether you are asserting the returned status or accidentally using the result payload after failure.

Second exercise: add sine at ninety degrees and one hundred eighty degrees. Use the degree-specific function and compare the values against one and zero with a tolerance. Then make a deliberate unit mistake by passing ninety to the radians function. What changes? The answer should remind you that a type checker cannot detect every semantic unit mismatch when both inputs are `f64`.

Pause again. Write the test before looking at the solution. A short property test can catch a unit mistake earlier than a long code review.

Third exercise: change the orbit inputs to eccentricity 0.2 and mean anomaly 1.0 radian. Predict whether Newton will need more or fewer iterations than it did for eccentricity 0.8. Run both methods. Check that both report success, inspect both residuals, and compare the two E values. Do not compare only the iteration count. Record the input values next to your output so you can reproduce the result later.

Pause for another minute. If your Newton result is not converged, inspect the correction threshold, derivative, and maximum iteration count. Do not just raise the limit until the status disappears. First ask why the current method stopped.

Here are short solution checks. The safe checked multiply of 125 by 8 should return 1000 and the success status. The overflow case should return the overflow status. Sine of ninety degrees should be near one. The two orbit methods should return close values, while bisection may use more iterations. The compound factor for five percent over ten annual periods should be near 1.6288946268. The tolerances are in the test file; the printed output is not the assertion.

The remaining exercises ask you to add a negative factorial input, test a logarithm just above zero, compare the square-root methods over several inputs, change the integration interval count, and add an invalid orbit input. There are also API-reading tasks: find the exact result structures, record which statuses are warnings, and explain which guarantees the package does not document. These are not busywork. Reading a contract is part of using a library safely.

When you have worked through the set, run the entire validation script. It checks the valid examples, runs the assertion program and capstone, and confirms that selected invalid examples still produce their intended diagnostics. A test that passes only because the invalid case was silently removed is not a useful regression test. Keep the negative examples in the course.

Use the next six minutes for the three guided tasks in your own checkout.
First, add a checked integer boundary assertion. Second, add both degree and
radian sine checks. Third, run the two Kepler solvers on a new valid input.
When the timer ends, compare your output with the solution notes. The terminal
will stay on the task list while you work; there is no sped-up footage.

[[PAUSE 360| Complete the guided arithmetic, unit, and Kepler regression exercises before checking the solutions.]]

## 147:00–150:00 — Recap and next lesson

### Narration

Let's wrap up. We used explicit integer and floating-point types, checked arithmetic, and status values. We saw why decimal-looking values can compare differently in binary floating point. We inspected constants, roots, powers, trig functions, exponentials, logarithms, factorials, and number theory from the actual Math source.

Then we solved Kepler's equation two ways. Bisection gave us a reliable bracket. Newton converged faster on this input. We checked status, iterations, residual, units, and an independent reference before trusting the printed radius. That is a much stronger habit than asking whether the program merely compiled.

The code and exercise files are in the lesson directory. The registry cannot currently install the published Math release into this compiler version, so the working examples use the repository's local source path. That limitation is documented and visible in the actual install attempt.

For the next lesson, we can build on this with numerical integration, interpolation, and error propagation after verifying the exact APIs available in the package. Until then, change the inputs, break one assumption at a time, and make the program tell you what it knows. Thanks for working through the details with me.
