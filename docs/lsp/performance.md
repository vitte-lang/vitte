# Performance and resource limits

No latency or memory target has been certified. Each `didOpen`, full
`didChange`, and `didSave` starts one `vittec --check` subprocess and waits
synchronously, up to five seconds. The server retains up to 256 currently
open document slots and accepts protocol messages up to 16 MiB. Compiler
diagnostic output is capped at 8 MiB.

There are no measured cold-start, completion, hover, or large-workspace
benchmarks because completion and workspace indexing are not implemented.
This process model is suitable for validating the protocol foundation, not a
claim that the interactive latency target has been met.
