# Worked solutions

The first fourteen answers use the verified examples in `../examples/`. Values
below are checked on macOS ARM64 with the repository compiler `2.1_01.2026` and
Math source at `package/`. Floating-point displays are shortened by the
terminal; assertions compare in-memory values with explicit tolerances.

1. `i32` cannot represent three billion; `i64` can. Choose the type from the
   full value range, not from the first input alone.
2. The results are 14 and 20, respectively.
3. The checked sum is 2,000,000,000 with status `MATH_ARITHMETIC_OK` (0).
4. The checked `i32` sum returns status `MATH_ARITHMETIC_OVERFLOW` (-2) and
   value payload 0. The payload is not the mathematical result.
5. Quotient 3, remainder 1; `22 = 7 * 3 + 1`.
6. Exact equality is false. `math_power_relative_near(a,b,1e-14)` is true for
   this pair. The tolerance is a chosen comparison criterion, not a claim that
   the binary64 values become mathematically identical.
7. The square root is 9. The Math API's default Newton method reports four
   iterations for this input; the separate bisection call reports its own
   estimated error and iteration count.
8. The result status is `MATH_ROOT_DOMAIN` (-2). The caller handles the status
   before treating the value as a valid root.
9. Both values are 0.5 at the tested inputs. `math_trig_sind` takes degrees;
   `math_trig_sin` takes radians.
10. The displayed value is about 2.71828 and the status is
    `MATH_WARNING_APPROXIMATION` (4). A positive status is a warning in this
    API family; check its documented semantics rather than treating every
    nonzero value as failure.
11. `ln(10)` is about 2.302585. `ln(0)` returns
    `MATH_LOG_ZERO_ARGUMENT` (-3); negative inputs use the domain-error code.
12. `3^4 = 81`; `2^-3 = 0.125`. Both are valid finite results for the tested
    arguments.
13. `20! = 2432902008176640000` with status 0. `21!` returns
    `MATH_FACTORIAL_OVERFLOW` (-2) because the exact result exceeds `u64`.
14. GCD is 6. LCM is 42 with status `MATH_NT_OK` (0); the result structure can
    also report checked multiplication overflow.
15. The trapezoid estimates are 0.335 for 10 intervals and about 0.3333335
    for 1,000 intervals. The exact integral is `1/3`; the measured fine-grid
    absolute error is about `1.66667e-7`.

## Capstone reference

For `e = 0.8`, mean anomaly `M = 2` radians, and semimajor axis `a = 7000 km`,
the independent reference is `E = 2.487042160818272` radians and orbital
radius `11442.601348949502 km`. The Vitte bisection and Newton results and
residuals are recorded in [the audit](../technical-audit.md). On a changed
valid input, recompute a separate Python reference instead of reusing these
numbers.
