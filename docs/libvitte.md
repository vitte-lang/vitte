---
title: libvitte C API
description: Versioned C API for Vitte compiler contexts, sessions, diagnostics, analysis, and compilation.
permalink: /libvitte/
section: Tools
section_url: /tools/
---

# libvitte C API

`libvitte` exposes a versioned C interface for applications that need to keep
compiler sessions and unsaved source revisions. The first ABI is
`VITTE_ABI_VERSION == 1` (`VITTE_LIBRARY_VERSION_MAJOR == 1`). ABI-compatible
additions may increase the library minor version. A breaking change requires a
new ABI major. The public declarations are in [`include/libvitte.h`](https://github.com/vitte-lang/vitte/blob/main/include/libvitte.h).

The current implementation is a process-isolated facade over `vittec`. A
session keeps its VFS document and source revision in the library, then runs
the configured compiler with a VFS snapshot for analysis or compilation. This
keeps LLVM handles and compiler-internal structures out of the public ABI and
gives each operation the compiler's existing semantics. It also means calls
have process startup cost and require a compatible `vittec` executable. The
library does not make `vittec` link against itself.

## Build

```sh
make libvitte
```

This builds `.bin/libvitte.a` and, on supported POSIX hosts, `.bin/libvitte.so`
or `.bin/libvitte.dylib`. Both artifacts are built by `make all` and installed
by `make install`.
Windows DLL production is not implemented yet; the API header has the export
annotations for a future Windows build, but the current implementation uses
POSIX process and temporary-file APIs.

Consumers link the archive or shared library and include `libvitte.h`. When
using a shared library, consumers must deploy a `vittec` executable compatible
with the library. `vitte_context_options.compiler_path` selects that
executable; `NULL` or an empty string uses `vittec` from `PATH`.

## Contexts and sessions

Create a context with `vitte_context_create`, optionally passing a
`vitte_context_options` whose `struct_size` is `sizeof(vitte_context_options)`
and whose `abi_version` is `VITTE_ABI_VERSION`. A context owns its compiler
path and VFS. `vitte_context_destroy` releases the caller's context reference.
Each session retains its context, so the caller may release its context handle
before destroying its sessions. Context option fields are append-only within
ABI version 1; `struct_size` lets a newer library apply defaults for fields
that an older caller does not provide.

Create one session per canonical source path with `vitte_session_create`.
`source_path` accepts a file path or a `file://` URI and supplies the source
identity and relative-import location. Two live sessions for the same source
path in one context are rejected. `vitte_session_update` copies the UTF-8
buffer and records its caller-provided revision. Revisions must increase
strictly after the first update; a stale revision returns
`VITTE_STATUS_STALE_REVISION`. By default, one source buffer is limited to
64 MiB, a context may retain 256 MiB of open source, and it may own 256
sessions. Context options can lower or raise the aggregate byte and session
limits; the per-session limit cannot exceed the 64 MiB hard limit. Exceeding a
configured budget returns `VITTE_STATUS_RESOURCE_LIMIT`.

`vitte_session_analyze` runs semantic analysis and returns the compiler's
versioned semantic JSON snapshot. It does not emit LLVM IR. Compilation uses
`vitte_session_compile` and the artifact and option fields in
`vitte_compile_options`; an omitted output path creates an artifact in the
session's private temporary directory. Target, CPU, feature, and optimization
strings are passed to `vittec` as command-line options. The supported
optimization values are `O0`, `O1`, `O2`, `O3`, `Os`, and `Oz`.

## Ownership and lifetime

All handles are opaque. The library owns session source copies, VFS data,
temporary files, and result strings. A `vitte_result` is independent of its
session and stays valid until `vitte_result_destroy`. Strings returned by a
result accessor are borrowed, read-only pointers; do not free them or retain
them after destroying the result. The artifact path is a borrowed string too;
the artifact itself is a file and is not deleted when the result is destroyed.

Destroy a session with `vitte_session_destroy` after its API calls have
returned. It cancels and waits for an active compiler operation, removes its
temporary files, closes its VFS document, and releases its context reference.
Do not use a context or session handle after its destroy call. Results may be
destroyed independently at any time after their accessor use has ended.

## Errors and diagnostics

Every operation returns a `vitte_status`. Analysis and compilation also
populate a result when an operation reached the compiler. `vitte_result_status`
mirrors that result status; `vitte_result_exit_code` is `-1` if no child exit
code exists. `vitte_result_diagnostics_json` contains compiler stderr requested
with JSON diagnostic formatting, while `vitte_result_standard_error` preserves
the same raw stderr bytes as a NUL-terminated string. If the compiler failed
before producing JSON diagnostics, stderr may contain a plain invocation or
I/O error. Each captured stdout or stderr stream is limited to 128 MiB.
`vitte_status_name` returns a static string suitable for logging.

The C API does not expose a borrowed compiler diagnostic object graph. The
semantic response and diagnostics stay as compiler JSON so their schema can
evolve independently from the C handle ABI. Consumers should check the
compiler's JSON schema/version before interpreting fields.

## Concurrency and cancellation

Calls that mutate or analyze one session are serialized; a concurrent second
operation returns `VITTE_STATUS_BUSY`. Distinct sessions may run concurrently.
`vitte_session_cancel` is the one operation intended to run beside an active
analysis or compilation. It sends `SIGTERM` to that operation's compiler
process group. Cancellation is process-level; it does not interrupt an
individual LLVM pass and it does not roll back an output file already written.
Calling cancel when no operation is active has no lasting effect.

The VFS snapshot is serialized under a context lock before each child is
started, so analysis does not allocate a second in-memory copy of every open
document.
No mutable LLVM context, module, target machine, or LLVM-owned allocation is
shared through this API. Concurrent calls on the same context are supported
for distinct sessions, but destroying a session must not race a caller that is
starting a new operation on that same session.

## Current limits

- The API exposes session update, semantic analysis, compilation, cancellation,
  and diagnostics; it does not yet expose each editor query as a dedicated C
  function.
- The library is currently POSIX-only and does not produce `vitte.dll`.
- A compiler process that ignores `SIGTERM` can delay cancellation or session
  destruction.
- Temporary session directories are removed during normal session teardown;
  crash-left directories are not scavenged automatically.
- Compilation output is written by `vittec`; cancellation and compiler errors
  do not promise rollback of a partially written artifact.

## Memory and LLVM ownership audit

The public library owns each allocation it creates and frees session strings,
temporary-path strings, result payloads, and VFS snapshots on the matching
teardown path. Source and captured-result sizes are bounded before allocation.
VFS path joins, URI expansion, collection growth, and snapshot reads check size
arithmetic before allocation. Semantic identity registries own copied keys and
release them with the registry. The LLVM backend uses per-compilation context,
module, builder, target machine, pass options, and memory buffers; their
cleanup converges on the backend cleanup path. ORC takes ownership of a thread
safe module when it is added to LLJIT, after which the backend does not dispose
that module a second time.

This audit covers the new public facade and the VFS, semantic-ID, and LLVM
resource lifetimes that it relies on. It is not a claim that every allocation
in the whole compiler and standard library has undergone a formal proof.

## Allocation strategy

No mandatory garbage collector is introduced. Vitte's compiler already has
explicit ownership boundaries for syntax/semantic work and LLVM resources,
and the library keeps cross-request state only where the VFS needs it. The
semantic identity registry interns canonical string keys; the type store
already interns compiler types. Those existing tables address identity reuse
directly. The library serializes the VFS per child operation and caps each
root editor buffer at 64 MiB by default, with a configurable aggregate context
budget. It does not expose AST, HIR, or LLVM objects whose
lifetime would need a public arena.

Arena allocation, object pools, and reusable parse buffers are not added here:
this facade does not yet retain parsed trees between requests, and no allocator
profile in this path shows that pooling would improve Vitte's real workload.
Adding a second ownership model before persistent in-process queries exist
would make cancellation and revision teardown harder to audit. If the compiler
later retains syntax trees by revision, per-revision arenas can be evaluated
against that concrete lifetime and measured allocation data.
