# Vitte test report

- Started: `2026-12-23T11:23:14+00:00`
- Platform: `macOS-26.7.4-arm64-arm-64bit-Mach-O` (arm64)
- Vitte version: `1.0_12.2026_3`
- QBE: `/opt/homebrew/bin/qbe`
- Duration: 167.41s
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
| test-runner | PASS | 0.11s | `logs/02-test-runner.log` |
| fuzz-smoke | PASS | 0.78s | `logs/03-fuzz-smoke.log` |
| runtime-c | PASS | 0.37s | `logs/04-runtime-c.log` |
| memory-runtime-c | PASS | 0.32s | `logs/05-memory-runtime-c.log` |
| lexer-c | PASS | 0.35s | `logs/06-lexer-c.log` |
| parser | PASS | 1.04s | `logs/07-parser.log` |
| diagnostics | PASS | 0.84s | `logs/08-diagnostics.log` |
| core | PASS | 4.37s | `logs/09-core.log` |
| semantic | PASS | 1.79s | `logs/10-semantic.log` |
| compiler-language | PASS | 4.27s | `logs/11-compiler-language.log` |
| cli | PASS | 11.32s | `logs/12-cli.log` |
| package-manager | PASS | 18.54s | `logs/13-package-manager.log` |
| lsp | PASS | 2.34s | `logs/14-lsp.log` |
| formatter | PASS | 2.56s | `logs/15-formatter.log` |
| debugger | PASS | 4.48s | `logs/16-debugger.log` |
| editor-tools | PASS | 0.44s | `logs/17-editor-tools.log` |
| qbe-native | PASS | 49.16s | `logs/18-qbe-native.log` |
| ffi | PASS | 5.60s | `logs/19-ffi.log` |
| stdlib | PASS | 55.62s | `logs/20-stdlib.log` |
| memory-vitte | PASS | 3.10s | `logs/21-memory-vitte.log` |

Skipped suites are not counted as passes. See `report.json` and `junit.xml` for machine-readable details.
