---
title: Debugging Vitte programs
description: Current LLVM DWARF metadata, host debugger, runtime diagnostics, and debug limits.
permalink: /debugging/
section: Implementation
section_url: /compiler/
---

# Debugging

The compiler can emit DWARF line tables with `-g1` and the currently supported
scalar parameter and local metadata with `-g`. Metadata coverage and
verification limits are described in [runtime and native debugging]({{
  '/backend/llvm/runtime-debugging/' | relative_url }}).

```sh
vittec build main.vit -g1 -O0 --emit=exe -o build/main
vittec build main.vit -g -O0 --emit=exe -o build/main-debug
make llvm-debug-check LLVM_CONFIG=/path/to/llvm-config
```

The checker uses host debugger tools such as LLDB when present. Aggregate
debug types, complete optimized variable locations, and full runtime stack
metadata are not covered. The older JSON source-map sidecar is not produced by
the LLVM backend. A DWARF object-format test does not establish a working PDB
or Windows debugger pipeline.

Vitte assertions and runtime failures can terminate the process. The hosted
runtime documents the structured failure record and its thread-safety limits
in the [runtime guide]({{ '/runtime/' | relative_url }}). The debugger frontend
and optional DAP adapter have additional platform gates in
[Debugger]({{ '/tools/debugger/' | relative_url }}).
