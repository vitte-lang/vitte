# Vitte test report

- Started: `2027-01-01T11:13:39+00:00`
- Platform: `macOS-26.7.4-arm64-arm-64bit-Mach-O` (arm64)
- Vitte version: `2.1_01.2026`
- LLVM config: `/opt/homebrew/Cellar/llvm/23.1.8/bin/llvm-config`
- Duration: 62.28s
- Suite invocations: 22 (legacy scripts do not expose per-assertion counts)

| Status | Suites |
| --- | ---: |
| PASS | 11 |
| FAIL | 11 |
| SKIP | 0 |
| XFAIL | 0 |
| XPASS | 0 |
| TIMEOUT | 0 |
| CRASH | 0 |
| ERROR | 0 |

| Suite | Status | Duration | Log |
| --- | --- | ---: | --- |
| build | PASS | 0.00s | `build.log` |
| test-runner | PASS | 0.09s | `logs/02-test-runner.log` |
| cli-python | PASS | 0.17s | `logs/03-cli-python.log` |
| fuzz-smoke | PASS | 1.17s | `logs/04-fuzz-smoke.log` |
| runtime-c | PASS | 0.30s | `logs/05-runtime-c.log` |
| memory-runtime-c | PASS | 0.26s | `logs/06-memory-runtime-c.log` |
| lexer-c | PASS | 0.26s | `logs/07-lexer-c.log` |
| parser | FAIL | 0.62s | `logs/08-parser.log` |
| diagnostics | FAIL | 1.10s | `logs/09-diagnostics.log` |
| core | FAIL | 2.89s | `logs/10-core.log` |
| semantic | PASS | 4.02s | `logs/11-semantic.log` |
| compiler-language | FAIL | 16.99s | `logs/12-compiler-language.log` |
| cli | PASS | 13.86s | `logs/13-cli.log` |
| package-manager | FAIL | 11.18s | `logs/14-package-manager.log` |
| lsp | PASS | 1.73s | `logs/15-lsp.log` |
| formatter | FAIL | 1.63s | `logs/16-formatter.log` |
| debugger | FAIL | 1.57s | `logs/17-debugger.log` |
| editor-tools | PASS | 0.44s | `logs/18-editor-tools.log` |
| llvm-native | FAIL | 0.43s | `logs/19-llvm-native.log` |
| ffi | FAIL | 0.47s | `logs/20-ffi.log` |
| stdlib | FAIL | 2.53s | `logs/21-stdlib.log` |
| memory-vitte | FAIL | 0.56s | `logs/22-memory-vitte.log` |

Skipped suites are not counted as passes. See `report.json` and `junit.xml` for machine-readable details.
