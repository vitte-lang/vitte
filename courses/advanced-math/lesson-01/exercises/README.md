# Exercises

Try each task before opening [the separate solutions](../solutions/README.md).
Use the project-local source path for Math imports:

```sh
export VITTE_PACKAGE_PATH="$(git rev-parse --show-toplevel)/package"
```

1. Choose `i32` or `i64` for a counter that must add two billion and one
   billion. Explain the range requirement.
2. Evaluate `2 + 3 * 4`, then `(2 + 3) * 4`, and verify both with Vitte.
3. Use the checked arithmetic API to add one billion and one billion. Inspect
   both the value and status.
4. Check `2_000_000_000 + 1_000_000_000` as `i32`. Explain the overflow status.
5. Compute the integer quotient and remainder of 22 divided by 7.
6. Compare `0.1 + 0.2` with `0.3` using exact equality and a justified
   relative tolerance.
7. Compare `math_root_sqrt(81.0)` with the bisection result. Report the
   algorithm's error estimate and iteration count.
8. Pass `-1.0` to `math_root_sqrt`. Read the returned status before reading its
   value field.
9. Compute sine of 30 degrees and sine of `pi / 6` radians. Explain the unit
   conversion.
10. Compute `e^1`; distinguish a positive approximation warning from a
    negative error status.
11. Compute `ln(10)` and then call `ln(0)`. Describe the valid domain and the
    distinct zero-argument status.
12. Compute `3^4` and `2^-3` with the integer-exponent API. Check both statuses.
13. Compare `20!` and `21!` using the unsigned factorial result structure.
14. Find `gcd(84, 30)` and `lcm(21, 6)`. Explain why the LCM API returns a
    result structure.
15. Approximate the integral of `x^2` from zero to one with the trapezoid rule
    for 10 and 1,000 intervals. Compare the absolute error with the exact
    integral `1/3`.

## Capstone challenge

Change the orbit project inputs to `e = 0.6`, `M = 1.2` radians, and
`a = 9000 km`. Run both methods, compare their residuals, and check that the
elliptic-orbit bracket remains valid for `0 <= e < 1`. Then deliberately try
`e = 1.0`, observe the project's input status, and restore the valid case.
