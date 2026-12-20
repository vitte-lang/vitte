# Vitte test report

- Started: `2026-12-20T14:56:40+00:00`
- Platform: `macOS-26.7.4-arm64-arm-64bit-Mach-O` (arm64)
- Vitte version: `1.0_12.2026`
- QBE: `/opt/homebrew/bin/qbe`
- Duration: 85.09s
- Suite invocations: 21 (legacy scripts do not expose per-assertion counts)

| Status | Suites |
| --- | ---: |
| PASS | 21 |
| FAIL | 0 |
| SKIP | 0 |
| XFAIL | 0 |
| XPASS | 0 |
| TIMEOUT | 0 |
| CRASH | 0 |
| ERROR | 0 |

| Suite | Status | Duration | Log |
| --- | --- | ---: | --- |
| build | PASS | 0.00s | `build.log` |
| test-runner | PASS | 0.06s | `logs/02-test-runner.log` |
| fuzz-smoke | PASS | 0.14s | `logs/03-fuzz-smoke.log` |
| runtime-c | PASS | 0.02s | `logs/04-runtime-c.log` |
| memory-runtime-c | PASS | 0.01s | `logs/05-memory-runtime-c.log` |
| lexer-c | PASS | 0.01s | `logs/06-lexer-c.log` |
| parser | PASS | 0.45s | `logs/07-parser.log` |
| diagnostics | PASS | 0.43s | `logs/08-diagnostics.log` |
| core | PASS | 2.24s | `logs/09-core.log` |
| semantic | PASS | 0.93s | `logs/10-semantic.log` |
| compiler-language | PASS | 2.25s | `logs/11-compiler-language.log` |
| cli | PASS | 5.10s | `logs/12-cli.log` |
| package-manager | PASS | 9.71s | `logs/13-package-manager.log` |
| lsp | PASS | 1.81s | `logs/14-lsp.log` |
| formatter | PASS | 1.55s | `logs/15-formatter.log` |
| debugger | PASS | 2.00s | `logs/16-debugger.log` |
| editor-tools | PASS | 0.20s | `logs/17-editor-tools.log` |
| qbe-native | PASS | 23.92s | `logs/18-qbe-native.log` |
| ffi | PASS | 3.45s | `logs/19-ffi.log` |
| stdlib | PASS | 28.77s | `logs/20-stdlib.log` |
| memory-vitte | PASS | 2.04s | `logs/21-memory-vitte.log` |

Skipped suites are not counted as passes. See `report.json` and `junit.xml` for machine-readable details.
