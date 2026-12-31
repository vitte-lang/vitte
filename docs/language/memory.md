---
title: Memory management
description: Storage duration, pointers, allocation contracts, checks, and memory safety limitations in Vitte.
permalink: /language/memory/
section: Language
section_url: /language/reference/
---

# Memory management

Vitte exposes low-level memory operations and pointers, with explicit caller obligations. It currently has no garbage collector, ownership checker, borrow checker, lifetime parameters, or automatic destructor mechanism. This page summarizes the implementation described in `MEMORY_SYSTEM.md`; the complete package-specific contracts live in the [Core manual]({{ '/packages/core/documentation.txt' | relative_url }}).

## Storage duration

Fixed-size local arrays and local aggregates are lowered to stack storage. Global declarations are not yet lowered by the current LLVM backend. The hosted C runtime uses the platform C allocator for heap operations; it does not track all allocations. Values have no implicit default initialization guarantee. Reading an uninitialized mutable binding is not defined as zero initialization.

## Pointer checks and their limits

Pointer types carry nullability and read-only qualifications. `*T?` is nullable and `*const T` is a read-only view. Explicit pointer dereferences and supported non-null pointer indexing receive a runtime null check. Pointer indexing scales by element size and checks signed-negative indices, multiplication overflow, and address wraparound.

Raw pointers carry no length or capacity. The compiler cannot check whether an index stays inside the real allocation, whether a non-null address is mapped, whether it has been freed, whether another alias changes its contents, or whether its owner remains alive. These checks are not a proof of memory safety.

## Allocation contracts

Core's memory module exposes checked allocation calls through a status value and an output pointer to an owner. The caller must provide a valid writable output slot. Allocation sizes are bytes except for explicitly named count-times-element-size functions. Zero-size requests are errors in the checked owner-based API. Reallocation updates the owner only on success; a successful resize may move storage and invalidate aliases. Freeing an owner sets that binding to null, but copies of the old address are not cleared.

Aligned allocations must be released by the matching aligned-free function. Do not mix allocator families. Handle every returned status before accessing output storage.

## Byte operations

Byte copy rejects overlapping ranges; byte move permits overlap. Set repeats one byte value, not an arbitrary typed element. Zero-length operations return without dereferencing data pointers. Nonzero operations reject null pointers and address-range wraparound, but cannot prove that the claimed memory is mapped or belongs to the caller. Some compound operations may need temporary storage and can fail with an allocation status.

## Caller-owned allocators

Core also provides algorithms for arenas, pools, cursors, and allocation bookkeeping. These modules operate on caller-provided storage and metadata rather than allocating their own buffers. Callers must reserve enough backing bytes, maintain alignment, preserve backing storage for every active allocation, and respect each allocator's lifetime/reset contract.

## Robustness checklist

- Validate every status code and output value.
- Keep byte sizes separate from element counts.
- Preserve the original pointer when reallocation fails.
- Do not use any alias after the owner has been released or moved.
- Match aligned allocation and deallocation APIs.
- Bounds-check raw pointer indexes against a separately known allocation length.
- Test C FFI layouts and error behavior on every supported target.

The language currently cannot enforce these rules. Sanitizers applied to the C runtime do not automatically instrument LLVM-generated Vitte code. The repository records host-specific test evidence and explicitly does not claim exhaustive cross-platform memory-safety validation.
