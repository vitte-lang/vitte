# Advanced Math lesson 1 — technical audit

Audit date: 2027-01-01. Compiler commands use the checked-out toolchain at
`./.bin/vitte`; the unqualified `vitte` found first on this host's `PATH` is a
different installation (`1.0_12.2026_3`). The checked-out compiler reports
`vittec 2.1_01.2026`.

## Project workflow and registry result

`vitte init` was run in `project/vitte-advanced-math/`. It generated the
manifest, `src/main.vit`, README, and ignore file. The generated manifest says:

- package name `vitte-advanced-math`
- version `2.1_01.2026`
- binary package type
- entry point `src/main.vit`
- output `build/debug/bin/vitte-advanced-math`

The requested `vitte install math` command was run in a separate initialized
temporary project. The installed compiler returned:

```text
vitte install: dependency resolution failed: no compatible release of math for Vitte 2.1_01.2026; registry versions: 0.1.0
```

`vitte info math` reports registry Math `0.1.0`, compatibility
`1.0_12.2026`, Core `^1.0.0`, and archive SHA-256
`38d13396e936ff1b9724e0547dd97c01e678e91fe421bf3eece5b2c05e70fa6a`. The
tracked source archive `package/math/dist/math-0.1.0.tar.gz` has the same
digest. It is therefore accurate to show registry discovery and archive
integrity, but not a successful install or lockfile change for Vitte 2.1.

The supported `VITTE_PACKAGE_PATH` variable was set to the repository's
`package/` source root. This is explicitly a local source import path, not an
installed dependency. With that path, `vitte package test` in `package/math`
checked all 53 `.vitl` modules and passed `tests/math.vit` on macOS ARM64.
The lesson project does not claim that registry installation succeeded.

## Verified Math API subset

The signatures below are taken directly from the indicated `.vitl` sources.
Numerical examples in the course call these names and inspect their result
statuses; there is no `math.sqrt`, `math.sin`, or other invented shorthand.

| API | Signature and result | Contract inspected in source |
| --- | --- | --- |
| checked multiply | `math_arithmetic_checked_mul_i32(left: i32, right: i32) -> MathArithmeticI32Result` | `value:i32`, `status:i32`; returns `MATH_ARITHMETIC_OVERFLOW` or `UNDERFLOW` instead of returning the overflowing product. `arithmetic.vitl`. |
| square root | `math_root_sqrt(value: f64) -> MathRootResult` | `value`, estimated absolute error, iteration count, and status. Negative/nonfinite input is rejected; this is a scaled Newton method. `root.vitl`. |
| degree sine | `math_trig_sind(angle: f64) -> MathTrigResult` | Degrees are normalized and converted to radians; result includes status. `trigonometry.vitl`. |
| exponential | `math_exp_exponential(value: f64) -> MathExponentialResult` | Range checked; returns value, estimated error, iterations, and status. `exp(1)` returns the `MATH_WARNING_APPROXIMATION` status in the verified run. `exponential.vitl`. |
| natural logarithm | `math_log_ln(value: f64) -> MathLogResult` | Requires a finite value greater than zero. Zero returns `MATH_LOG_ZERO_ARGUMENT`; negative values return `MATH_LOG_DOMAIN_ERROR`. Result includes estimated error and iterations. `logarithm.vitl`. |
| factorial | `math_factorial_u64(value: i32) -> MathFactorialU64` | Negative input is invalid; exact unsigned factorials stop at 20, and 21 returns overflow. Result has value and status. `factorial.vitl`. |
| GCD | `math_nt_gcd(a: u64, b: u64) -> u64` | Euclidean integer GCD. `number_theory.vitl`. |
| LCM | `math_nt_lcm(a: u64, b: u64) -> NumberTheoryResult` | Returns value and status; zero input returns zero. Multiplication is checked. `number_theory.vitl`. |
| relative comparison | `math_power_relative_near(a: f64, b: f64, tolerance: f64) -> Bool` | Rejects nonfinite values and negative/nonfinite tolerance; compares scaled difference to tolerance. `power.vitl`. |
| finite input guard | `math_conversion_is_finite(value: f64) -> Bool` | Rejects NaN and values outside the finite binary64 range. Used at both public Kepler solver boundaries. `conversion.vitl`. |

## Mathematical definitions and numerical behavior

- `math_arithmetic_checked_mul_i32(a, b)` computes the exact integer product
  when it fits signed 32-bit range. It checks the bounds before multiplying;
  overflow and underflow are represented by status values. No floating-point
  approximation is involved.
- `math_root_sqrt(x)` returns the principal square root for finite `x >= 0`.
  Its default options use relative iterate tolerance `1e-14`, up to 256
  iterations. The `error` field is an estimate based on the change between
  successive Newton iterates, not a proof of correctly rounded output.
- `math_trig_sind(d)` computes sine after reducing a finite degree angle and
  converting degrees by the package constant `pi / 180`. The ordinary values
  in this lesson (30, 45, 90, 180 degrees) were tested. The package does not
  document a correctly rounded or large-angle accuracy guarantee; high-precision
  argument reduction is not claimed.
- `math_exp_exponential(x)` approximates `e^x` using range reduction, a reduced
  exponential approximation, and binary scaling. Its defaults use tolerance
  `1e-14` and 128 iterations. Inputs above `709.782712893384` return overflow;
  values below `-745.1332191019411` return an underflow warning. A positive
  status such as 4 is a warning, so callers should distinguish warnings from
  negative error statuses.
- `math_log_ln(x)` computes the natural logarithm for finite `x > 0`, using
  binary decomposition and an atanh series. Defaults use tolerance `1e-15` and
  128 iterations. The result carries an error estimate and iteration count;
  zero and negative arguments return distinct status codes.
- `math_factorial_u64(n)` computes `n!` exactly for integer `0 <= n <= 20`.
  Negative values return `MATH_FACTORIAL_INVALID`; larger values return
  `MATH_FACTORIAL_OVERFLOW` with zero as the result payload.
- `math_nt_gcd(a, b)` computes the greatest common divisor for unsigned
  integers through the package's Euclidean GCD helper. `math_nt_lcm(a, b)`
  computes `(a / gcd(a,b)) * b` with checked multiplication; either zero input
  returns zero with success.
- `math_power_relative_near(a, b, tol)` tests the scaled relative difference
  `abs(a/scale - b/scale) <= tol`, where `scale = max(abs(a), abs(b))`. It
  returns false for nonfinite inputs or an invalid tolerance. It is not a
  replacement for domain validation of the calculation being compared.

The public Math package is source code, not a binary with a separate ABI. The
examples compile imported modules as part of the consuming Vitte program.
Printed floating-point values in the terminal are abbreviated by the current
formatter; numerical assertions use tolerances against the in-memory values.

## Verified numeric observations

The current compiler and local source modules produced these values:

- `math_root_sqrt(25.0)`: `5`, status `0`.
- `math_root_sqrt(-1.0)`: status `-2` (`MATH_ROOT_DOMAIN`).
- `math_trig_sind(30.0)`: `0.5`, status `0`.
- `math_exp_exponential(1.0)`: `2.71828` at printed precision, status `4` (approximation warning).
- `math_log_ln(10.0)`: `2.30259` at printed precision, status `0`.
- `math_factorial_u64(20)`: `2432902008176640000`, status `0`.
- `math_factorial_u64(21)`: overflow status.
- checked `i32` multiplication of `50000 * 50000`: overflow status `-2`.

The Kepler example solves `E - e sin(E) = M` for `e = 0.8`, `M = 2` radians,
and `a = 7000 km`. The Vitte bisection result was `E = 2.48704` with residual
`7.82929e-13` in 42 iterations; Newton returned the same displayed value and
residual `-2.22045e-16` in 5 iterations. The independently computed Python
reference (100 bisection steps using Python's `math.sin`) is
`E = 2.487042160818272`, orbital radius `11442.601348949502 km`, and residual
`-4.441e-16`. The lesson uses these as reference values and still checks the
Vitte solver's own residual and convergence status.

The capstone also rejects a non-finite eccentricity or mean anomaly before
the range checks. This matters because NaN is unordered and can pass both
ordinary `<` and `>=` comparisons. A verified run with eccentricity exactly
one returns the invalid-input status with zero iterations.

## Capture tool audit

This host has VHS `2.0.1`, FFmpeg, ffprobe, ImageMagick `magick`, and the local
macOS Samantha English `say` voice. `asciinema`, `agg`, and `tmux` are not
installed. VHS is selected because it can type into and record a real terminal
while executing actual shell commands; its typing speed will be set near
12 characters per second and playback speed will remain 1. The existing
beginner lesson renderer uses cloned terminal frames to fill chapter duration;
that technique is not used for this lesson because this brief prohibits still
footage as padding.

The local FFmpeg build does not expose libass subtitle filters. A selectable
subtitle stream can be muxed, but the burned-in caption MP4 needs a separate
renderer or FFmpeg build with subtitle rendering support. No final video or
captioned video is claimed until both files pass ffprobe and full decode.
