---
title: Incremental query engine
description: Backend-independent dependency graph, fingerprints, persistent query cache, and reuse limits.
permalink: /compiler/incremental/
section: Implementation
section_url: /compiler/
---

# Incremental query engine

The bounded dependency-aware task scheduler used by module emission is
documented in [Parallel compilation scheduler]({{ '/compiler/parallel/' | relative_url }}).

`include/incremental.h` and `src/incremental.c` implement the query graph and
persistent query cache without including LLVM headers or calling LLVM APIs.
LLVM is one client of this engine. Other frontends and tools can use the same
fingerprint and query-result interfaces.

## Query keys

A node has a stable caller-owned identity, an ordered list of input paths,
opaque configuration bytes, and dependency nodes. Its SHA-256 fingerprint
includes the identity, configuration, each input path and its content length
and digest, then each dependency identity and fingerprint. Dependency edges
are normalized by stable identity, so the order in which the caller registers
them does not change a query key. Missing files and dependency cycles fail the
evaluation; a failed evaluation leaves the graph retryable.

Input paths are hashed exactly as supplied to the graph. Compiler call sites
use canonical paths for resolved modules; project roots remain part of the
project namespace, so caches from separate checkout paths are intentionally
isolated rather than silently shared.

Configuration bytes are part of the node key. Callers must encode every
version or option that can change the query result, including schema version,
compiler version, target and ABI, optimization settings, and relevant tool
versions. Mutating the graph or evaluating it again rereads its current input
contents and invalidates prior node fingerprints.

`incremental_query_cache_load` and `incremental_query_cache_publish` persist
opaque analysis payloads for a fingerprint. The on-disk record carries its
format version, query fingerprint, payload size, and SHA-256 payload digest.
Publication uses a temporary file and atomic replacement. A caller supplies
the payload codec and must use configuration bytes to version that codec.
The paired module cache stores exact native object and LLVM bitcode streams
under the same integrity checks.

## LLVM build integration

The LLVM module graph has a code-generation query for each source module and
a semantic-interface query for imported modules. A body-only edit rebuilds
the changed module while callers keep their objects. A public signature or
layout change invalidates dependent module objects transitively. Declarations
whose public shape cannot be summarized safely use the module source bytes as
the interface input. The root query includes every root source file.

Native object fingerprints include source and interface dependencies, the
compiler image and version, LLVM version, output kind, target triple, CPU and
features, frontend target, ABI, entry symbol, module search path, optimization,
relocation, code model, and debug settings. Linker, SDK, sysroot, runtime, and
link arguments are kept in the final build configuration but do not invalidate
module objects; the linker runs on every linked build. Module cache entries
also retain verified LLVM bitcode for later LLVM consumers.

The LLVM integration also persists semantic-interface summaries through the
generic query-result cache. It reuses an unchanged summary and recomputes a
summary when that module's source, configuration, or imported interfaces
change. A body edit can therefore recompute that module's summary while
preserving an unchanged caller's summary and object.

## Persistent cache maintenance

Cache records use explicit format tags and versioned build configuration.
SHA-256 fingerprints cover source contents, query inputs, exact payload bytes,
and the relevant compiler and LLVM settings. A malformed record, length
mismatch, fingerprint mismatch, or payload digest mismatch is a cache miss; the
compiler rebuilds the result and atomically replaces the record through a
unique temporary file. Interrupted temporary files older than 24 hours are
removed during pruning. Cache data is disposable, so failed publication (for
example, when the disk is full) emits a warning when the compiler can still
write the required link intermediates and final artifact. Failure to write a
required build artifact remains a build error.

Module caches are namespaced by a SHA-256 key derived from the root source
identity. Cache records also include the Vitte compiler version, cache schema,
LLVM version, target triple, CPU and features, ABI, optimization, relocation,
code model, debug mode, and runtime setting. The exact artifact key includes
the target and link configuration. This prevents reuse across incompatible
projects or toolchain configurations.

`VITTE_CACHE_MAX_DISK_BYTES` sets the cache tree's disk budget (default 1 GiB;
zero evicts all persistent entries). Before and after incremental builds, the
compiler removes least recently used records until the tree fits the budget.
Successful cache reads update access time. `VITTE_CACHE_MAX_MEMORY_BYTES` sets
the dependency graph's memory budget (default 256 MiB; zero selects the
default). These limits bound cache state; they do not change source or runtime
semantics.

The cache maintenance commands inspect or remove a cache tree:

```sh
vittec cache status build/main.vitte-modcache
vittec cache clean build/main.vitte-modcache
```

Maintenance operations use a per-tree operating-system lock so concurrent
status, prune, and clean operations do not overlap. Cache record publication
uses unique temporary names and atomic replacement, so a concurrent build can
produce a miss during cleanup but cannot expose a partially written record.

The current frontend still parses, checks, and lowers the full module graph on
every invocation. It does not yet serialize ASTs, typed expressions, HIR, or
diagnostics, so persistent interface summaries do not skip lexer, parser,
semantic checking, or HIR construction. Public interface queries control
downstream object invalidation after that frontend analysis has completed.

Run the generic engine tests without invoking LLVM with `make
incremental-check`. `make llvm-incremental-check` also checks cache repair,
unchanged reuse, body and interface edits, linker-only changes, optimization
changes, and executable behavior against clean builds. It byte-compares an
incrementally rebuilt object with a full object build.

The build stamps use SHA-256 over sorted source paths and contents plus the
configured compiler and LLVM versions. Byte reproducibility scopes, normalized
diagnostic comparisons, archive metadata, and residual path and linker
variation are recorded in the [reproducibility guide]({{ '/compiler/reproducibility/' | relative_url }}).
