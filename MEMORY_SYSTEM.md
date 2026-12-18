# Vitte memory system

This document records the memory behavior implemented in this checkout. It
separates checked operations from raw-pointer contracts and from features that
the language and backend do not provide. `COMPILER_AUDIT.md` was not present
when this audit was performed. The existing `TYPE_SYSTEM.md` and `IO_SYSTEM.md`
were consulted.

## Architecture and storage duration

The compiler lowers fixed-size local arrays and local aggregates to QBE stack
storage. Global declarations use QBE data definitions. The hosted C runtime
uses the platform C allocator; it does not replace the allocator or track every
allocation. Vitte has no garbage collector, general ownership checker, lifetime
parameters, or automatic destructor mechanism.

Pointers are machine addresses qualified by the current type system as
nullable/non-nullable and mutable/read-only. `*T?` is nullable; `*const T` is a
read-only view. A non-nullable type does not prove that an external C function
returned a valid address. The compiler does not detect use-after-free, stale
aliases, leaks, invalid non-null addresses, or references whose owner has gone
out of scope.

Fixed arrays and slices carry length information and retain the existing
compiler-generated bounds checks. Raw pointers have no allocation length or
capacity metadata. `pointer[index]` is now accepted for a non-nullable pointer
to a complete, non-zero-sized type. It performs element-scaled address
arithmetic, rejects negative signed indices at runtime, checks multiplication
and address wraparound, and rejects a null address. It cannot check that an
index stays within the actual allocation. The caller must provide a valid
range. Read-only pointer indexing cannot be used as an assignment target.

Explicit pointer dereferences and implicit pointer dereferences now emit a
runtime null check. That check catches a null value, not an arbitrary invalid
address or a pointer that has already been freed. These checks are always
emitted; this checkout has no separate debug/release memory-check policy.

## Modules and existing APIs

`package/core/memory.vitl` provides arithmetic, layout, range, cursor,
typed-access, caller-state bookkeeping, and checked C-runtime allocation and
byte-operation bindings. Its typed routines are explicitly specialized for
the scalar types they name; the compiler still does not support generic
procedures, generic constant parameters, or `size_of<T>()`/`align_of<T>()`
reflection. Typed pointer routines require the caller-supplied length to match
readable/writable storage. A raw pointer's actual allocation cannot be
inferred from that length.

`package/core/allocator.vitl` implements allocation status, layout, growth,
and bookkeeping algorithms in Vitte; it does not call the system allocator.
`package/core/arena.vitl` tracks offsets in caller-owned backing storage, and
`package/core/pool.vitl` uses caller-owned storage and an occupancy table. These
algorithms do not allocate their own buffers or metadata.

All sizes passed to allocation and byte-memory operations are bytes, except
`memory_allocate_zeroed(count, element_bytes, ...)`, where the runtime checks
the product before calling `calloc`. Array helpers in `memory.vitl` express
lengths in elements. The compiler does not automatically convert between these
units.

## Allocation contracts

The allocation procedures return a status and write through a caller-provided
pointer-to-owner (`**u8?`):

| Procedure | Contract |
| --- | --- |
| `memory_allocate(bytes, &mut owner)` | Rejects zero bytes. Sets the output to null before attempting allocation. Returns `MEMORY_OUT_OF_MEMORY` on allocator failure. |
| `memory_allocate_zeroed(count, element_bytes, &mut owner)` | Rejects zero operands; checks multiplication overflow; successful storage is zero-filled. |
| `memory_allocate_aligned(bytes, alignment, &mut owner)` | Requires nonzero bytes and a power-of-two alignment at least the platform pointer alignment. |
| `memory_reallocate(&mut owner, new_bytes)` | Rejects zero. Updates the owner only after success. On failure, the old allocation and owner value remain valid. A successful resize may move the allocation and invalidates prior aliases. |
| `memory_free(&mut owner)` | Frees the owner and sets it to null. Passing an already-null owner is safe. Copies of the former pointer are not cleared. |
| `memory_free_aligned(&mut owner)` | Releases a block from `memory_allocate_aligned`; use the matching release family. |

`vitte_mem_alloc`, `vitte_mem_alloc_zeroed`, and `vitte_mem_realloc` return
stable `MEMORY_*` status values defined in both `rt/vitte.h` and
`package/core/memory.vitl`. Allocation failure injection exists only in test
builds compiled with `VITTE_MEMORY_TESTING`; it is not part of the production
runtime API.

The older `vitte_malloc`/`vitte_free` functions remain for runtime compatibility.
`vitte_malloc(0)` still requests a one-byte block. New code should use the
checked owner-based API, where zero-size requests are errors. An aligned block
must be released by `memory_free_aligned`, especially on Windows.

## Byte operations

`memory_copy_bytes` uses `memcpy` only for non-overlapping ranges and returns
`MEMORY_OVERLAP` otherwise. `memory_move_bytes` allows overlap. `memory_set_bytes`
sets each byte to one `u8` value; it is not a repeated typed-value fill.
`memory_zero_bytes` zeroes a byte range. These operations accept zero length
without dereferencing their data pointers. For nonzero lengths they reject null
pointers and integer wraparound in the address range, but cannot prove that the
whole range is mapped or belongs to the caller.

`memory_compare_bytes` returns an order of exactly `-1`, `0`, or `1` through an
output pointer. `memory_search_byte` reports the first byte offset or
`MEMORY_NOT_FOUND` and leaves the output offset unchanged when absent.
`memory_swap_bytes` supports disjoint regions, treats identical regions as a
no-op, rejects partial overlap, and may return `MEMORY_OUT_OF_MEMORY` because it
uses temporary storage. A failed operation does not modify either region.
`memory_pointer_is_aligned` accepts power-of-two alignments and returns false
for null pointers.

The legacy `vitte_memcpy`, `vitte_memmove`, and `vitte_memset` functions are
thin C-library wrappers. They do not perform the validation described above.

## Arena and pool

`arena_allocate` reserves an aligned numeric offset and updates caller-owned
position/peak/allocation counters. It does not return a pointer and cannot
account for the backing buffer's actual base address. Callers must align the
backing base themselves or compute base-aware padding with
`memory_pointer_alignment_padding`. Failed reservations leave position and
allocation counters unchanged. `arena_restore` validates caller-supplied
checkpoint values; it does not track checkpoint ownership. Reset/restore
changes the logical lifetime boundary but does not free backing storage.

`pool_initialize`, `pool_acquire`, `pool_release_index`, and `pool_reset` use a
caller-owned `i32` occupancy table with `0` for free and `1` for occupied.
`pool_acquire` checks the total byte requirement against storage capacity and
returns a pointer to a block plus its index. Release validates the index and
detects a repeated release while the occupancy table remains intact. A pool
does not construct or destroy typed objects, and it does not validate that the
storage is suitably aligned for the caller's object type. Block size/stride
must meet that type's alignment requirement.

## Layout, ABI, and portability

Compile-time type sizes, array layouts, structure field offsets, padding, and
aggregate representation are computed by the compiler's type system. The
existing `memory_layout_*` helpers operate on caller-supplied numeric sizes and
alignments; they are not reflection APIs. `mem_size` for an arbitrary allocator
pointer is intentionally unavailable because the C allocator does not expose a
portable allocation-size query.

The repository currently describes 64-bit QBE targets (`x86_64`, `aarch64`,
and `riscv64`). Only macOS arm64 was exercised end-to-end for this memory change.
The C runtime unit tests also compiled and ran inside Debian trixie Linux
arm64 and amd64 containers. The QBE-generated Vitte memory program was not run
in either Linux container. macOS x86_64, Windows, FreeBSD, riscv64, musl, and
non-host C ABIs remain unverified by this task. No compatibility claim is made
for those environments.

The Windows aligned allocation path uses `_aligned_malloc` and
`_aligned_free`, but was not compiled or executed here. The compiler/backend's
Windows PE/COFF support is not established by this runtime implementation.
Likewise, C aggregate ABI compatibility is not generalized by the pointer
tests.

## Tests and results

On macOS arm64, the C runtime memory tests and the Vitte integration program
passed. The integration program exercised zeroed allocation, byte fill/copy/
compare/search, reallocation with data preservation, aligned allocation,
owner-nulling free, offset-based arena accounting, a caller-backed pool, and
writes via a read-only pointer variable whose referent type remains mutable. Separate
negative programs confirmed runtime rejection of negative raw-pointer indices,
index/address overflow, and a null pointer returned from an external C
procedure. Semantic tests confirmed that nullable pointer indexing and writes
through `*const` are rejected.

The C memory test was also compiled with strict warnings and run on Debian
trixie arm64 and amd64 in containers. Its allocation failure hook verified that failed
allocation returns a status and failed reallocation preserves the original
pointer and bytes.

`tests/core/run` now checks every `package/core/*.vitl` module and compiles and
runs the core and array examples. The complete `make check` still fails later
when other suites load `package/io/binary.vitl`: that module assigns between
signed and unsigned integer widths without an explicit conversion API. Runtime
and memory C tests and the focused memory Vitte suite pass; the remaining
failure is outside the memory implementation.

No benchmarks were run. The new wrappers call the platform C allocator and
memory functions, but a useful Vitte-versus-C measurement still needs a stable
benchmark harness, repeated runs, and comparable compiler/link flags. No
performance claims are made here.

## Remaining limitations

- No generic `mem<T>(count)`, automatic element-size calculation, or generic
  typed allocation exists.
- No static ownership, borrow, or lifetime checking exists. Aliasing,
  use-after-free, dangling pointers, invalid frees, and leaks remain the
  programmer's responsibility.
- Raw pointer indexing has no bounds metadata. It checks null and address
  arithmetic overflow, but cannot establish that the address belongs to a
  live allocation.
- No portable allocation-size query, runtime-wide allocation counters, leak
  report, allocator registry, fault-injection production switch, or automatic
  memory statistics exist. `memory_statistics_*` only updates counters passed
  by the caller.
- Arena/pool storage and metadata are externally owned. Arena alignment does
  not include the base address unless the caller uses the separate
  base-aware padding procedure; arena checkpoints are caller-provided values.
  Pool destruction,
  typed construction/destruction, thread safety, and allocation ownership
  tracking are not implemented.
- Generic memory operations over arbitrary Vitte types, reflection-based
  layout queries, pointer subtraction/difference, and general pointer
  arithmetic remain unsupported.
- Sanitizers applied to the C runtime do not automatically instrument QBE code.
  No Valgrind, AddressSanitizer, LeakSanitizer, Instruments, GDB, or LLDB memory
  run was completed in this task.
- The full existing `make check` suite remains blocked by the numeric package
  errors listed above.
