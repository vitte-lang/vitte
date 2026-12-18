# Vitte test report

- Started: `2026-12-18T17:40:53+00:00`
- Platform: `macOS-26.7.4-arm64-arm-64bit-Mach-O` (arm64)
- Vitte version: `1.0_12.2026`
- QBE: `/opt/homebrew/bin/qbe`
- Duration: 34.98s
- Suite invocations: 21 (legacy scripts do not expose per-assertion counts)

| Status | Suites |
| --- | ---: |
| PASS | 18 |
| FAIL | 3 |
| SKIP | 0 |
| XFAIL | 0 |
| XPASS | 0 |
| TIMEOUT | 0 |
| CRASH | 0 |
| ERROR | 0 |

| Suite | Status | Duration | Log |
| --- | --- | ---: | --- |
| build | PASS | 0.00s | `build.log` |
| test-runner | PASS | 0.05s | `logs/02-test-runner.log` |
| fuzz-smoke | PASS | 0.12s | `logs/03-fuzz-smoke.log` |
| runtime-c | PASS | 0.30s | `logs/04-runtime-c.log` |
| memory-runtime-c | PASS | 0.24s | `logs/05-memory-runtime-c.log` |
| lexer-c | PASS | 0.21s | `logs/06-lexer-c.log` |
| parser | PASS | 0.60s | `logs/07-parser.log` |
| diagnostics | PASS | 0.37s | `logs/08-diagnostics.log` |
| core | PASS | 2.24s | `logs/09-core.log` |
| semantic | FAIL | 0.13s | `logs/10-semantic.log` |
| compiler-language | FAIL | 0.20s | `logs/11-compiler-language.log` |
| cli | PASS | 6.73s | `logs/12-cli.log` |
| package-manager | PASS | 4.78s | `logs/13-package-manager.log` |
| lsp | PASS | 2.21s | `logs/14-lsp.log` |
| formatter | PASS | 1.42s | `logs/15-formatter.log` |
| debugger | PASS | 2.42s | `logs/16-debugger.log` |
| editor-tools | PASS | 0.20s | `logs/17-editor-tools.log` |
| qbe-native | FAIL | 0.52s | `logs/18-qbe-native.log` |
| ffi | PASS | 3.60s | `logs/19-ffi.log` |
| stdlib | PASS | 6.68s | `logs/20-stdlib.log` |
| memory-vitte | PASS | 1.95s | `logs/21-memory-vitte.log` |

Skipped suites are not counted as passes. See `report.json` and `junit.xml` for machine-readable details.
