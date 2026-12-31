# Vitte test report

- Started: `2026-12-31T09:33:16+00:00`
- Platform: `macOS-26.7.4-arm64-arm-64bit-Mach-O` (arm64)
- Vitte version: `1.0_12.2026_4`
- LLVM config: `/opt/homebrew/Cellar/llvm/23.1.8/bin/llvm-config`
- Duration: 191.09s
- Suite invocations: 22 (legacy scripts do not expose per-assertion counts)

| Status | Suites |
| --- | ---: |
| PASS | 22 |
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
| cli-python | PASS | 0.17s | `logs/03-cli-python.log` |
| fuzz-smoke | PASS | 0.88s | `logs/04-fuzz-smoke.log` |
| runtime-c | PASS | 0.05s | `logs/05-runtime-c.log` |
| memory-runtime-c | PASS | 0.01s | `logs/06-memory-runtime-c.log` |
| lexer-c | PASS | 0.02s | `logs/07-lexer-c.log` |
| parser | PASS | 0.74s | `logs/08-parser.log` |
| diagnostics | PASS | 1.08s | `logs/09-diagnostics.log` |
| core | PASS | 4.13s | `logs/10-core.log` |
| semantic | PASS | 4.51s | `logs/11-semantic.log` |
| compiler-language | PASS | 20.23s | `logs/12-compiler-language.log` |
| cli | PASS | 13.54s | `logs/13-cli.log` |
| package-manager | PASS | 22.70s | `logs/14-package-manager.log` |
| lsp | PASS | 2.06s | `logs/15-lsp.log` |
| formatter | PASS | 2.44s | `logs/16-formatter.log` |
| debugger | PASS | 5.09s | `logs/17-debugger.log` |
| editor-tools | PASS | 0.47s | `logs/18-editor-tools.log` |
| llvm-native | PASS | 0.73s | `logs/19-llvm-native.log` |
| ffi | PASS | 7.27s | `logs/20-ffi.log` |
| stdlib | PASS | 101.50s | `logs/21-stdlib.log` |
| memory-vitte | PASS | 3.34s | `logs/22-memory-vitte.log` |

Skipped suites are not counted as passes. See `report.json` and `junit.xml` for machine-readable details.
