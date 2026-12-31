---
title: Hosted runtime
description: Runtime services, native linking requirements, and platform-specific limits.
permalink: /runtime/
section: Implementation
section_url: /compiler/
---

# Hosted runtime

Native Vitte programs link against a hosted C runtime in `rt/vitte.c` and
`rt/vitte.h`. Descriptor I/O is separated into `rt/vitte_io.c`. The runtime
supplies services used by generated programs and imported `.vitl` modules; it
is not a garbage collector, virtual machine, or bare-metal startup layer.

## Runtime responsibilities

The checked-in implementation includes string and typed output, comparison and
search helpers, filesystem metadata, process and clock calls, memory helpers,
runtime failure reporting, raw descriptor I/O, and OS-level routines used by
the source libraries. POSIX descriptor operations and pipes are implemented.
The I/O C layer also contains a Windows CRT branch, but that branch has not
been validated as a complete Windows Vitte toolchain.

## Runtime ABI and ownership

The public C ABI is declared in `rt/vitte.h` and currently reports
`VITTE_RUNTIME_ABI_VERSION == 1`. The version changes for an
incompatible public function contract or data-layout change; adding an entry
point does not require an ABI-version change. C callers must compile against
the header and link a runtime built for the same target, C ABI, and pointer
width. No binary compatibility across different operating systems or targets
is implied.

The header can be included from C and C++ translation units; C++ declarations
use `extern "C"`. The ABI uses the platform's default C calling convention.
`Bool` maps to C `bool`, fixed-width Vitte integers map to `intN_t` and
`uintN_t`, and `size_t` and `uintptr_t` remain target-sized. This is a native
process ABI, not a packed or cross-platform wire format.

`struct vitte_string` is `{ const char *data; size_t length; size_t capacity; }`.
Its length and capacity are byte counts. The data is not required to end in a
NUL byte, so consumers must honor `length`. `struct vitte_slice` uses a mutable
data pointer and `size_t` length/capacity; the generic allocation helpers treat
those fields as element counts and multiply by the supplied element size.
Neither structure is currently part of the LLVM backend's supported by-value
FFI surface, even though its C layout is declared. For descriptor I/O, slice
length and capacity are byte counts. A slice operation requires
`length <= capacity`; callers must provide storage that covers the declared
capacity. The runtime cannot validate an arbitrary non-null address.

Memory is explicitly owned. `vitte_malloc`/`vitte_mem_alloc` allocations pair
with `vitte_free`/`vitte_mem_free`; aligned allocations pair with
`vitte_mem_free_aligned` and must not be passed to ordinary `free` through the
runtime API. `vitte_mem_realloc` leaves the original owner untouched if
reallocation fails. Checked allocation functions return a `VITTE_MEMORY_*`
status and may also set `errno`. A zero requested allocation size is rejected
by the checked APIs; use a free function rather than reallocating to zero.
Reallocation accepts a null owner as a fresh allocation. Free functions accept
an already-null owner and keep it null. Copy rejects overlap, move permits it,
and swap rejects partially overlapping ranges. Zero-byte operations permit
null data pointers when their other arguments are valid. The runtime has no
tracing collector, automatic lifetime management, or global heap shutdown hook.

## Public entry-point groups

| Header group | ABI contract |
| --- | --- |
| `vitte_write`, string helpers | Byte-counted UTF-8 data; output wrappers target stdout and do not return an I/O status. `vitte_strcmp` returns equality, not a lexical ordering. |
| `vitte_assert`, `vitte_abort*` | Fatal process termination. Source-located aborts take borrowed string views and exit with failure status. |
| `vitte_mem_*`, `vitte_malloc`, `vitte_free` | Explicit host-allocator ownership; checked calls return `VITTE_MEMORY_*` values and clear output owners on successful free. |
| `vitte_atomic_i32_*`, `vitte_atomic_i64_*` | Sequentially consistent operations on naturally aligned scalar storage. A compare-exchange call returns operation status; its `expected` value reports the observed value on mismatch. |
| `vitte_string_*`, `vitte_fs_*`, `vitte_os_*`, `vitte_time_*` | Borrowed byte spans for strings and paths; booleans indicate success, signed numeric results use `-1` for failure where applicable. |
| `vitte_io_*`, `vitte_console_*` | Raw host descriptors and caller-owned buffers; byte counts/statuses are described above and in `package/io/README.md`. The legacy console line uses shared scratch storage. |

For `vitte_mem_alloc*`, a non-null output argument is set to null before the
allocation request is validated.
`vitte_mem_realloc` preserves the old owner on failure and does not change it
when a zero size is rejected. `vitte_mem_free` and `vitte_mem_free_aligned`
null the owner after release. Aligned allocation and aligned free must be used
as a pair; supported alignments are powers of two at least `sizeof(void *)`.
`VITTE_MEMORY_NOT_FOUND` is a normal search result and does not promise a
particular `errno` value.

| `VITTE_MEMORY_*` value | Meaning |
| --- | --- |
| `OK` (0) | Operation succeeded. |
| `ERROR` (1) | Generic runtime failure. |
| `INVALID_SIZE` (2) | A checked allocation size or element size is zero. |
| `INVALID_ALIGNMENT` (3) | Alignment is not supported by the host allocator. |
| `OUT_OF_BOUNDS` (4) | Range is outside the operation's permitted bounds. |
| `OVERFLOW` (5) | Size multiplication or address range overflowed. |
| `OUT_OF_MEMORY` (6) | Host allocation failed. |
| `NULL_POINTER` (7) | Required data pointer is null. |
| `INVALID_ARGUMENT` (8) | Required control or output pointer is null or invalid. |
| `INSUFFICIENT_CAPACITY` (9) | Destination storage is too small. |
| `OVERLAP` (10) | Operation requires disjoint ranges but they overlap. |
| `UNSUPPORTED` (11) | Host compiler or runtime does not provide the operation. |
| `NOT_FOUND` (12) | Search completed without a matching byte. |

Descriptor I/O uses the host descriptor represented by `int32_t` (POSIX file
descriptor or Windows CRT descriptor). `vitte_io_read` returns a byte count,
zero for end of input, and `-1` for an error. A single `vitte_io_write` can
write fewer bytes than requested; `vitte_io_write_all` retries until complete
or error. Most convenience functions return `bool` or a documented status and
retain the native error in `errno`; `vitte_io_last_error` returns the current
`errno`, so callers should read it immediately after a failed operation.
String and file paths passed to OS APIs are byte sequences copied and
NUL-terminated internally; file-path helpers reject embedded NUL bytes, and
numeric parsing rejects embedded NUL bytes in the selected input span. Legacy
memory and output wrappers reject null pointers when the requested length is
nonzero, but they cannot validate the address range or lifetime behind a
non-null pointer.

`vitte_io_read` returns at most one system-call result and can be short;
`vitte_io_write_all` retries interruptions and partial writes. Its signed
64-bit result means requests larger than `INT64_MAX` fail with `EOVERFLOW`.
Line, delimiter, token, exact, and read-all operations return the status values
declared by `package/io/error.vitl`; on a full destination they do not consume
the following byte. A failed parse leaves its output unchanged. UTF-8
character reads reject malformed scalars with `EILSEQ`.

## Lifecycle and concurrency

There is no required runtime initialization or shutdown call. The platform C
startup initializes the process; AOT output contains native code and runtime C
objects and does not load LLVM. The executable still needs the target's normal
C startup/runtime and system libraries. A static archive currently contains
the generated Vitte object only; consumers must link the matching Vitte runtime
and required system libraries. A shared library and an executable link the
runtime objects into the output.

The structured runtime-error writer serializes its own standard-error record
with an atomic spin lock. This does not make all runtime calls thread-safe.
`vitte_console_read_line` returns a pointer to one shared 4096-byte scratch
buffer that the next call overwrites; concurrent calls race. The optional I/O
benchmark counters are not atomic. Ordinary writes to the same descriptor may
interleave unless the caller serializes them. On POSIX, the first descriptor
write changes the process-wide `SIGPIPE` disposition to ignored so a closed
pipe is reported as an I/O error instead of terminating the process. This
side effect is process-wide. The checked atomic APIs provide sequentially
consistent 32-bit and 64-bit scalar operations on naturally aligned storage;
they do not provide a general mutex or memory allocator synchronization
contract.

The hosted runtime has no `atexit` hook and does not own application objects.
Normal return and `vitte_os_exit` use the C process exit path. `vitte_abort`,
`vitte_abort_fixed`, `vitte_assert`, and `vitte_core_abort` terminate the
process; the assertion and core-abort entry points call `abort()`, while the
source-located abort helpers exit with failure status.

## Linking

`vitte build` lowers supported source to LLVM IR, emits a native object, compiles
or selects runtime objects, and links through the host C toolchain. `--cc PATH`
selects a C compiler. `--link-file PATH` adds one C source or object file;
`-L DIR` and `-l NAME` pass native library search inputs on validated host
paths.

The runtime ABI is platform-specific. LLVM target availability does not prove
that the runtime, linker, C ABI, and OS interfaces work together. Cross-target
build and execution coverage has not been established for the current backend.

Repeated object, static archive, shared library, and executable builds were
compared byte-for-byte on the local macOS ARM64/LLVM 23.1.8 host using identical
inputs, options, and output paths. Debug-symbol bundles were included in the
comparison. This is a same-toolchain reproducibility check, not a promise of
identical bytes across compiler versions, SDK revisions, environment changes,
or different source paths. Link outputs use a deterministic adjacent staging
directory; a process killed during linking can leave that directory behind,
which must be removed before retrying the same output path.

Run the compile-only reproducibility probe with `make llvm-repro-check`. It
compares repeated object, archive, shared-library, executable, and available
debug-symbol-bundle outputs. It does not launch a generated Vitte program.

## Memory and errors

The runtime allocator uses the host C allocation family. Vitte's explicit
checked allocation APIs return status values and write owners through
caller-provided pointers. Null checks cannot validate arbitrary addresses,
allocation length, object lifetime, or ownership. Runtime failure paths can
terminate a program; output instructions do not expose every native I/O error
as a Vitte return value.

For native debugging, the hosted runtime writes a tab-delimited,
percent-encoded `VITTE_RUNTIME_ERROR` record to standard error only when
`VITTE_DEBUG_EVENTS=1`. The record carries a schema version, source path,
one-based source line and column when available, a stable failure code, and a
message. Direct calls to `vitte_assert` and `vitte_core_abort` have no source
metadata, so their records do not provide a source location. The separately
maintained experimental VS Code DAP adapter enables this setting for its
debuggee and converts source-located records into DAP output events. Runtime
failure paths still terminate or abort the program; the record does not make
them resumable.

## Support boundary

Runtime C tests and package checks are listed in the [compatibility
matrix]({{ '/compatibility/' | relative_url }}). The current LLVM AOT backend
supports only a subset of Vitte, so standard-library code that depends on
pointers, slices, arrays passed as parameters, aggregates, non-scalar globals,
or other unsupported constructs may fail to compile. Initialized scalar
globals are supported. Windows runtime code is unvalidated. Bare-metal startup
and system-call runtimes are not implemented.

The runtime C API and source standard library are broader than the LLVM
backend's current lowering. In particular, Vitte pointer and slice types and
by-value `String` parameters/results in external C calls are not supported. The backend
rejects an external by-value `String` signature with a diagnostic; existing
`.vitl` modules keep their public Vitte declarations and can still be checked
by the frontend, but that does not make every native-backed procedure callable
from an LLVM-compiled program. The C runtime API remains available to C
callers and to future backend bridges.

The LLVM AOT runtime boundary, current standard-library coverage, DWARF flags,
and VS Code DAP handoff are tracked in the [LLVM runtime and debugging
notes]({{ '/backend/llvm/runtime-debugging/' | relative_url }}).
