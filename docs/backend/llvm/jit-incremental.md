---
title: LLVM JIT and incremental artifact cache
description: Current ORC JIT boundary and persistent native artifact cache behavior.
permalink: /backend/llvm/jit-incremental/
section: Implementation
section_url: /compiler/
---

# LLVM JIT and incremental artifact cache

## One-shot JIT

ORC is optional at build time. Make accepts `LLVM_JIT=auto|on|off`; CMake
accepts `VITTE_LLVM_JIT=AUTO|ON|OFF`. With the default `auto`, AOT builds keep
working when an LLVM package has no ORC component, and `vittec jit` reports that
the compiler was built without LLJIT.

An LLVM-enabled compiler accepts:

```sh
vittec jit main.vitte
```

The command runs the normal lexer, parser, checker, typed lowering, LLVM
verification, and optimization path, then adds the generated module to one ORC
LLJIT session and calls its `main` wrapper. The supported entry signature is
`proc main()`. The session owns the thread-safe context and module, and the
compiler disposes the session when the entry returns or an ORC operation fails.
JIT target and data layout must match the host.

This is an experimental, one-shot path. It supports only constructs already
lowered by the LLVM backend. There is no external process-symbol generator or
runtime bridge; unresolved external procedures fail during ORC lookup. JIT code
runs in the compiler process with its operating-system permissions and is not
sandboxed. The compiler, project driver, and editor do not invoke this command
automatically. Running `vittec jit FILE` is an explicit request to execute that
file; only use it for source you trust. AOT remains the normal build path, and
the compiler can be built without ORC while retaining AOT support through
LLVM's target machine and object-emission components.

`vittec repl` currently returns an explicit unavailable diagnostic. The parser
and semantic checker own a complete compilation unit per invocation and do not
expose a persistent session, module namespace, or declaration transaction API.
Re-reading accumulated text would rerun earlier side effects and would not be a
correct REPL implementation.

## Incremental compilation

The generic query engine, fingerprint contract, and persistent payload format
are documented in [Incremental query engine]({{ '/compiler/incremental/' | relative_url }}).

With an explicit output path, linked LLVM builds can cache module objects and
bitcode:

```sh
vittec build main.vitte --emit=exe --incremental -o build/main
```

The checker still parses and type checks the complete source graph on every
invocation. After checking, the compiler builds a dependency graph with stable
SHA-256 identities for source modules and the compiler executable. Each code
node fingerprints its exact source bytes, relevant LLVM/build settings, and
the semantic interfaces of the modules it imports. Interface fingerprints
describe declaration names, visibility, function signatures, and nested type
layout. When a declaration shape cannot be summarized safely, the fingerprint
falls back to the module source bytes.

Module artifacts live beside the output in `OUTPUT.vitte-modcache`. A cache
entry contains the code fingerprint, emitted native object, and verified LLVM
bitcode. A hit checks the entry format, exact lengths, and payload digest before
reusing the artifacts. A body-only edit rebuilds that module; callers stay
green when its semantic interface is unchanged. An interface edit invalidates
dependent modules transitively. Unrelated modules remain reusable. Linker and
archive options are part of the final build key but do not invalidate module
objects; the system linker or archive tool still runs for every linked build.

The cache is split into a project namespace and versioned records. The record
key covers the Vitte and LLVM versions, target, ABI, optimization settings,
and runtime selection. SHA-256 checks guard record payloads. Invalid or
truncated records are rebuilt. Writes go through unique temporary files and
atomic replacement. A failed cache-record publication produces a warning when
the required link intermediates and final artifact can still be written.

The default cache limits are 1 GiB on disk and 256 MiB for the in-memory
dependency graph. Set `VITTE_CACHE_MAX_DISK_BYTES` or
`VITTE_CACHE_MAX_MEMORY_BYTES` to change them. Cache reads refresh access time;
automatic pruning evicts least recently used records, and stale temporary
files older than 24 hours are removed. Inspect and clear a cache with:

```sh
vittec cache status build/main.vitte-modcache
vittec cache clean build/main.vitte-modcache
```

Independent cache misses emit through a bounded dependency-aware thread pool.
`VITTEC_JOBS=N` sets the worker limit; the default is four. Use
`VITTEC_PARALLEL_MEMORY_BYTES` to set the estimated in-flight memory budget
(default 512 MiB). The scheduler orders ready modules by priority, respects
module imports, and stops queued work after a failure while joining active
workers. See [Parallel compilation scheduler]({{ '/compiler/parallel/' | relative_url }}) for
the queue, cancellation, and LLVM isolation contract. The dependency graph and
fingerprinting code do not depend on LLVM. `--incremental` also retains its
exact whole-artifact cache for LLVM IR, bitcode, assembly, and a single
combined object output.

Semantic-interface summaries are persisted and reused as generic query
results. The frontend still does not serialize ASTs, typed expressions, HIR,
or semantic diagnostics, so parsing, checking, and HIR construction remain
global on each invocation. Interface reuse prevents unnecessary downstream
code generation but does not skip semantic checking. The existing type store
interns resolved generic type instances by structural type equality; backend
specialization code generation is not a separate cached query. AOT module
cache support covers LLVM executable, static-library, and shared-library
outputs. JIT and the standard project-driver path are not incremental.

Run the local checks with:

```sh
VITTE_ALLOW_JIT_TEST_EXECUTION=1 make llvm-jit-check
make llvm-incremental-check
```

The JIT check runs its Vitte fixtures inside the compiler process and is
skipped unless `VITTE_ALLOW_JIT_TEST_EXECUTION=1` is set explicitly. The
incremental check compiles and runs AOT artifacts; it does not use ORC.

The generic `make incremental-check` verifies query fingerprints, graph
invalidation and retry, persistent analysis payload integrity, and parallel
work without LLVM. `make llvm-incremental-check` exercises unchanged hits, a
transitive body-only edit, an interface edit, linker-only and optimization
changes, parallel module emission, and clean-build equivalence. It also
byte-compares an updated single-object artifact with a clean LLVM object build.
