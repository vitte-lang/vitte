#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Generate the Core source reference and audit its top-level declarations."""

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

from vitte_source_index import source_inventory as index_source_inventory


ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / "package/core"
OUTPUT = CORE / "documentation.txt"
PARAMETER = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*)\s*:\s*(.+)$")

MODULES = {
    "algorithm": "Generic and typed algorithms, ordering, searching, extrema, and aggregate operations.",
    "allocation": "Status-bearing allocation convenience procedures over Core memory primitives.",
    "allocator": "Allocator interfaces and concrete allocation strategies for caller-managed storage.",
    "arena": "Arena allocation, reset, alignment, capacity, and lifetime operations.",
    "arithmetic": "Checked and saturating arithmetic helpers for integer and floating-point values.",
    "array": "Fixed-array lengths, element operations, traversal, aggregation, and sorting helpers.",
    "assert": "Assertions and validation procedures used to express runtime invariants.",
    "atomic": "Atomic integer operations and their foreign runtime declarations.",
    "bits": "Bit tests, mutations, population counts, and rotations for 32-bit unsigned values.",
    "boolean": "Boolean predicates, logical operations, comparisons, and selection helpers.",
    "comparison": "Typed comparison, ordering, equality, and range predicates.",
    "conversion": "Explicit checked and unchecked conversions between supported numeric types.",
    "error": "Core error codes, names, classification, and utility procedures.",
    "iterator": "Stateful index-based iteration helpers over fixed arrays and slices.",
    "limits": "Compile-time numeric limits, representations, and platform-independent bounds.",
    "memory": "Checked size arithmetic, copy, move, fill, compare, and memory status operations.",
    "nullable": "Nullable-value tests, fallbacks, and extraction helpers.",
    "numeric": "Numeric constants, checked operations, statistics, and domain-sensitive functions.",
    "option": "Option-like presence/value helpers and extraction operations.",
    "pointer": "Pointer identity, null checks, offsets, indexing, and typed pointer operations.",
    "pool": "Fixed-capacity object-pool primitives and slot state operations.",
    "result": "Result-like success/error values and extraction helpers.",
    "slice": "Length-aware operations over fixed arrays and caller-provided element counts.",
    "types": "Core type aliases, classification, identity, and layout-related helpers.",
}

MODULE_EXAMPLES = {
    "boolean": (
        "const enabled: Bool = bool_and(true, not false)",
        "if bool_is_true(enabled)\n        println(\"enabled\")",
        "const same: Bool = bool_equivalent(bool_xor(true, false), true)",
    ),
    "numeric": (
        "const tau_value: f64 = NUMERIC_TAU",
        "mut mean: f64 = 0.0\n    const status: i32 = numeric_f64_mean(&samples[0], 3, &mut mean)",
        "core_assert(status == NUMERIC_OK and mean == 2.0)",
    ),
    "allocation": (
        "mut raw: *u8? = null",
        "const status: i32 = allocation_zeroed(4, 1, &mut raw)",
        "core_assert(status == ALLOCATION_OK)\n    core_assert(allocation_release(&mut raw) == ALLOCATION_OK)",
    ),
    "array": (
        "const count: size = core_array_length_i32(values)",
        "core_array_sort_stable_i32(values, count)",
        "core_assert(core_array_try_sum_i32(values, count, &mut total) and total == 10)",
    ),
}


def split_parameters(value: str) -> list[str]:
    parts, start, depth = [], 0, 0
    for index, character in enumerate(value):
        if character in "(<[":
            depth += 1
        elif character in ")>]":
            depth -= 1
        elif character == "," and depth == 0:
            part = value[start:index].strip()
            if part:
                parts.append(part)
            start = index + 1
    part = value[start:].strip()
    if part:
        parts.append(part)
    return parts


def source_inventory(path: Path) -> tuple[list[dict], list[str]]:
    symbols, imports = index_source_inventory(path, CORE)
    return symbols, [value.removeprefix("core/").replace("/", "::") for value in imports]


def procedure_details(symbol: dict) -> tuple[list[tuple[str, str]], str]:
    signature = symbol["signature"]
    match = re.search(r"\((.*)\)\s*(?:->\s*(.+))?$", signature)
    if not match:
        return [], "Unit"
    parameters = []
    for value in split_parameters(match.group(1)):
        item = PARAMETER.match(value)
        if item:
            parameters.append((item.group(1), item.group(2).strip()))
        else:
            parameters.append((value, "type as written in the signature"))
    return_type = (match.group(2) or "Unit").strip()
    return parameters, return_type


def symbol_description(symbol: dict) -> str:
    name, kind, module = symbol["name"], symbol["kind"], symbol["module"]
    if kind == "const":
        value = symbol["signature"].partition("=")[2].strip()
        return f"Compile-time constant in the {module} module. Its source initializer is `{value}`."
    if kind == "struct":
        fields = ", ".join(symbol["fields"]) if symbol["fields"] else "no fields"
        return f"Data structure declared by Core. Its source fields are: {fields}."
    if kind in ("type", "enum", "interface"):
        return f"Type-level declaration in the {module} module; the exact declaration is reproduced below."
    if kind == "mut":
        return f"Mutable module-level storage declared by the {module} module. The initializer, if present, is reproduced below."
    if symbol["extern"]:
        return f"Foreign procedure declaration used by {module}. Its implementation is supplied by the Vitte runtime or the host link, not by this `.vitl` body."
    return f"Procedure implemented by the {module} module. Its complete source signature is reproduced below; behavior follows the implementation and the preconditions documented for its pointer and count parameters."


def render() -> str:
    files = sorted(path for path in CORE.rglob("*") if path.is_file() and path.suffix in (".vitl", ".vit"))
    api_files = [path for path in files if path.suffix == ".vitl"]
    test_files = [path for path in files if path.suffix == ".vit"]
    inventories = {path.relative_to(CORE).with_suffix("").as_posix().replace("/", "::"): source_inventory(path) for path in api_files}
    test_inventories = {path.relative_to(CORE).with_suffix("").as_posix().replace("/", "::"): source_inventory(path) for path in test_files}
    symbols = [symbol for name in sorted(inventories) for symbol in inventories[name][0]]
    test_symbols = [symbol for name in sorted(test_inventories) for symbol in test_inventories[name][0]]
    lines = [
        "VITTE CORE PACKAGE — TECHNICAL REFERENCE",
        "Document format: UTF-8 plain text",
        "Package release line: 1.0.x; source compatibility is recorded in vitte.toml and the registry release manifest.",
        "",
        "TABLE OF CONTENTS",
        "  1. Package scope and compatibility",
        "  2. Architecture and module graph",
        "  3. Source tree",
        "  4. Type and value model",
        "  5. Memory, allocators, and pointer ownership",
        "  6. Numeric and conversion facilities",
        "  7. Algorithms, arrays, slices, and iteration",
        "  8. Errors, options, results, and assertions",
        "  9. Atomics and foreign runtime requirements",
        " 10. Building, testing, and packaging",
        " 11. Portability, safety, and performance",
        " 12. Module-by-module API reference",
        " 13. Practical examples",
        " 14. Alphabetical symbol index",
        "",
        "1. PACKAGE SCOPE AND COMPATIBILITY",
        "Core is the foundational Vitte source package. It provides `.vitl` modules intended to be imported by Vitte programs and other Vitte packages. The distribution contains source and documentation; it does not require precompiled object files. The compiler resolves each imported module and compiles it as part of the consuming program.",
        "",
        "The package manifest is `vitte.toml`. Release versions follow SemVer. Compiler compatibility is an exact release-manifest field because the compiler's current display version `1.0_12.2026` is not itself SemVer. No API in this document is inferred from another language or from an unimplemented module.",
        "",
        "2. ARCHITECTURE AND MODULE GRAPH",
        "Each `.vitl` file is a Vitte module. Imports use the current Vitte form `#import <core/module>`. The package manager installs module source beneath the package name and prepends the project package store to the compiler's existing module search path. Core's standard name is reserved for unsigned manual archives; a registry Core release must carry a valid Ed25519 signature from a key trusted by the client.",
        "",
        "The modules have no package-level third-party dependency. `atomic.vitl` declares host runtime entry points. Allocation and memory modules expose explicit status-returning operations; they do not imply automatic ownership or garbage collection.",
        "",
        "MODULE IMPORT GRAPH",
    ]
    for name in sorted(inventories):
        imports = inventories[name][1]
        lines.append(f"  core::{name} -> " + (", ".join(imports) if imports else "no Core module imports"))
    lines.extend((
        "",
        "3. SOURCE TREE",
        "  package/core/vitte.toml          Package identity, version, compatibility, and source root",
        "  package/core/*.vitl              The 24 implemented Core modules",
        "  package/core/tests/core.vit      Executable integration test for the imported Core APIs",
        "  package/core/README.md           Package overview and build instructions",
        "  package/core/documentation.txt   This reference",
        "",
        f"The source audit found {sum(path.suffix == '.vitl' for path in files)} `.vitl` modules, {sum(path.suffix == '.vit' for path in files)} `.vit` source files, and {len(symbols)} top-level declarations. The reference below includes procedures, foreign procedures, structures and their fields, type declarations, constants, module-level mutable declarations, and declarations in test programs. Signature text is copied from the checked-in source line to avoid silently normalizing Vitte syntax.",
        "",
        "4. TYPE AND VALUE MODEL",
        "Core uses the compiler's built-in scalar types (including `Bool`, signed and unsigned integers, floating-point values, and `size`) and declares the structures shown in the API reference. Generic parameters are written with the grammar used by the source, for example `NumericResult<T>`. Nullability is explicit in pointer types such as `*u8?`; it is not a guarantee that every operation accepts null.",
        "",
        "A structure stores its listed fields. The source reference does not add hidden fields or promise an ABI layout beyond the compiler's actual layout rules. A type alias, where present, has only the identity and conversion behavior implemented by its declaration and procedures.",
        "",
        "5. MEMORY, ALLOCATORS, AND POINTER OWNERSHIP",
        "Core does not provide garbage collection. Pointer lifetime, aliasing, and deallocation remain the caller's responsibility unless a particular procedure explicitly updates an owner pointer. Allocation functions in `allocation`, `allocator`, `arena`, and `pool` report status values and use output pointers; callers must retain the allocator or arena lifetime for as long as returned storage is used.",
        "",
        "For pointer parameters, a non-nullable pointer must designate valid storage of the declared type for the duration of the call. A nullable pointer may still be rejected by an operation; consult its status or boolean result. Output pointers must be writable and correctly aligned. Count and byte-size arguments must describe valid extents and must not overflow addressable storage.",
        "",
        "6. NUMERIC AND CONVERSION FACILITIES",
        "`arithmetic` and `numeric` provide explicit checked operations and status values. `conversion` contains the conversions actually declared in source. Integer overflow, underflow, division by zero, non-finite floating values, invalid domains, empty inputs, and non-convergence are represented only where the relevant procedure defines a status or result; Core does not globally replace Vitte arithmetic semantics.",
        "",
        "7. ALGORITHMS, ARRAYS, SLICES, AND ITERATION",
        "Array and slice procedures receive counts explicitly where shown. The caller must pass a count within the backing object's initialized extent. Iterator state is represented by caller-owned position storage. Sorting and searching behavior is implemented in the named procedures; stability is promised only by procedures whose source names or comments explicitly say so.",
        "",
        "8. ERRORS, OPTIONS, RESULTS, AND ASSERTIONS",
        "Core status constants and return codes are module-specific. A boolean failure result is not interchangeable with an error code. `option` and `nullable` provide presence/fallback operations; `result` provides success/error selection; `error` supplies error identifiers and names. Assertion procedures may terminate through the runtime when a condition fails. Never assume a successful output value was written after a failure result unless the procedure contract says so.",
        "",
        "9. ATOMICS AND FOREIGN RUNTIME REQUIREMENTS",
        "The `atomic` module wraps the `vitte_atomic_*` foreign procedures declared in its source. Applications must link the Vitte runtime that implements those symbols. The exposed operations are limited to those present in `atomic.vitl`; this reference does not infer a memory-order parameter or stronger ordering guarantee. Atomic alignment and supported widths follow the host runtime implementation.",
        "",
        "10. BUILDING, TESTING, AND PACKAGING",
        "From `package/core`, run `vitte package check` to validate all `.vitl` modules one at a time with the package directory on the module path. Running all modules as one compiler input is not equivalent: repeated external declarations can collide in a combined translation unit. Run `vitte package test` to execute `tests/core.vit`, and `vitte package build` to create the deterministic source archive.",
        "",
        "11. PORTABILITY, SAFETY, AND PERFORMANCE",
        "The package contains source rather than architecture-specific machine code. A source-only archive does not establish that the compiler backend, runtime, atomics, linker, or C toolchain work on every target. The release manifest must list only platforms that have passed the package release workflow. The current initial release gate is macOS AArch64.",
        "",
        "Archive integrity is SHA-256. Official Core releases also require Ed25519 verification against a locally trusted public key. Archive extraction rejects path traversal, symbolic links, special files, duplicate paths, and configured size/count excesses. Installation records per-file digests; `vitte verify` detects edits and `vitte repair` preserves altered files before restoring the locked release.",
        "",
        "No universal asymptotic complexity guarantee is declared for the module as a whole. Scalar operations are normally constant-time; algorithms that traverse a caller-provided count depend on that count. Consult each implementation before relying on tighter time or space bounds. The package does not claim cryptographic constant-time behavior.",
        "",
        "12. MODULE-BY-MODULE API REFERENCE",
        f"The recursive audit covers {len(api_files)} `.vitl` library modules ({len(symbols)} declarations) and {len(test_files)} `.vit` test programs ({len(test_symbols)} declarations). The following API records cover every `.vitl` declaration. Test-local symbols are documented in the separate test-symbol section below.",
        "RECURSIVE TEST SOURCES",
        *["  package/core/" + path.relative_to(CORE).as_posix() + " imports " +
          (", ".join(test_inventories[path.relative_to(CORE).with_suffix("").as_posix().replace("/", "::")][1]) or "no explicit modules")
          for path in test_files],
    ))
    for name in sorted(inventories):
        symbols_for_module, imports = inventories[name]
        source = symbols_for_module[0]["source"] if symbols_for_module else name.replace("::", "/") + ".vitl"
        kind_counts: dict[str, int] = {}
        for item in symbols_for_module:
            kind_counts[item["kind"]] = kind_counts.get(item["kind"], 0) + 1
        lines.extend(("", f"12.{len([n for n in sorted(inventories) if n < name]) + 1} MODULE core::{name}",
                      f"PURPOSE: {MODULES.get(name, 'Core source module.')}",
                      "SOURCE: package/core/" + source,
                      "IMPORTS: " + (", ".join("core::" + value for value in imports) if imports else "none"),
                      f"DECLARATIONS: {len(symbols_for_module)}",
                      "DECLARATION PROFILE: " + (", ".join(f"{kind} {count}" for kind, count in sorted(kind_counts.items())) or "none"),
                      "DECLARATION NAMES: " + (", ".join(item["name"] for item in symbols_for_module[:18]) or "none")))
        if name in MODULE_EXAMPLES:
            simple, intermediate, advanced = MODULE_EXAMPLES[name]
            lines.extend(("EXAMPLES (module scope; use the exact procedure signatures below):",
                          "  Simple: " + simple.replace("\n", "\n          "),
                          "  Intermediate: " + intermediate.replace("\n", "\n               "),
                          "  Advanced: " + advanced.replace("\n", "\n           ")))
        for symbol in symbols_for_module:
            lines.extend(("", f"SYMBOL {symbol['name']}", f"KIND: {'foreign procedure' if symbol['extern'] else symbol['kind']}",
                          f"SOURCE LOCATION: package/core/{symbol['source']}:{symbol['line']}",
                          f"SIGNATURE: {symbol['signature']}",
                          "DESCRIPTION: " + symbol_description(symbol)))
            if symbol["comments"]:
                lines.append("SOURCE COMMENTS:")
                lines.extend("  " + comment for comment in symbol["comments"])
            if symbol["kind"] == "proc":
                parameters, return_type = procedure_details(symbol)
                lines.append("PARAMETERS:")
                if parameters:
                    for parameter, type_name in parameters:
                        pointer_note = (" Caller-provided pointer; its mutability/nullability is part of the type." if "*" in type_name else "")
                        lines.append(f"  {parameter}: {type_name}." + pointer_note)
                else:
                    lines.append("  None.")
                lines.append(f"RETURN: {return_type}.")
                lines.append("PRECONDITIONS: Pointer validity, mutability, alignment, count bounds, and value-domain requirements follow the parameter types and this procedure's source body. Do not pass an invalid non-null pointer or an extent larger than its backing storage.")
                lines.append("POSTCONDITIONS: The declared return value is the only guaranteed result. Output parameters must be treated as unspecified on failure unless the implementation explicitly writes them before returning.")
                lines.append("ERRORS AND EDGE CASES: Follow the procedure's boolean/status result and the error constants declared in this module. Zero counts, overflow boundaries, null values, and invalid domains are handled only where the implementation checks them.")
                lines.append("COMPLEXITY: No independent asymptotic contract is stated here. Inspect the implementation's loops and calls before depending on a bound.")
                lines.append("MEMORY: No ownership transfer is implied by the signature. Pointer-backed storage remains caller-managed unless the named allocation/release operation explicitly changes an owner pointer.")
                if symbol["extern"]:
                    lines.append("LINKAGE: Requires the host/runtime implementation of the exact foreign symbol.")
            elif symbol["kind"] == "struct":
                lines.append("FIELDS:")
                for field in symbol["fields"]:
                    lines.append("  " + field)
                lines.append("MEMORY: Fields are stored according to the compiler's structure layout. No hidden ownership behavior is implied.")
            elif symbol["kind"] == "const":
                lines.append("VALUE: Exact initializer is included in SIGNATURE. This is a compile-time value, not mutable storage.")
            else:
                lines.append("DETAIL: The exact source declaration is included in SIGNATURE; interpretation is governed by current Vitte grammar and compiler type rules.")
            lines.append("PORTABILITY: This is a source-level declaration. Any architecture or operating-system dependency must be validated in the compiler/runtime implementation; no additional target support is implied by this entry.")
    lines.extend(("", "12A. TEST PROGRAM SYMBOLS", "The following procedures and declarations belong to Core's `.vit` test programs. They are test-local and are not package APIs. Each declaration and its source region is included for complete source-tree coverage."))
    for symbol in test_symbols:
        lines.extend(("", f"TEST SYMBOL {symbol['name']}", f"KIND: {'foreign procedure' if symbol['extern'] else symbol['kind']}",
                      f"SOURCE LOCATION: package/core/{symbol['source']}:{symbol['line']}",
                      f"SIGNATURE: {symbol['signature']}"))
        if symbol["comments"]:
            lines.append("SOURCE COMMENTS:")
            lines.extend("  " + comment for comment in symbol["comments"])
        lines.append("TEST IMPLEMENTATION (verbatim source lines):")
        lines.extend("  " + line for line in symbol["body"])
    lines.extend(("", "TEST SYMBOL INDEX"))
    for symbol in sorted(test_symbols, key=lambda item: (item["name"].casefold(), item["source"])):
        lines.append(f"  {symbol['name']} — test source {symbol['source']} — {symbol['kind']} — package/core/{symbol['source']}:{symbol['line']}")
    lines.extend(("", "13. PRACTICAL EXAMPLES", ""))
    lines.extend((
        "Simple — use a scalar helper:",
        "EXPECTED STDOUT (JSON): " + json.dumps("Core is available\n"),
        "    #import <core/boolean>",
        "    proc main()\n        if bool_not(false)\n            println(\"Core is available\")",
        "",
        "Intermediate — use output storage and check status before reading it:",
        "EXPECTED STDOUT (JSON): " + json.dumps(""),
        "    #import <core/arithmetic>\n    #import <core/assert>",
        "    proc main()\n        mut value: i32 = 0\n        if arithmetic_checked_add_i32(20, 22, &mut value)\n            core_assert(value == 42)",
        "",
        "Advanced — compose imported algorithms, explicit storage, and status checks:",
        "EXPECTED STDOUT (JSON): " + json.dumps(""),
        "    #import <core/array>\n    #import <core/assert>",
        "    proc main()\n        mut values: i32[4] = [4, 1, 3, 2]\n        core_array_sort_stable_i32(values, 4)\n        mut total: i32 = 0\n        core_assert(core_array_try_sum_i32(values, 4, &mut total) and total == 10)",
        "",
        "14. ALPHABETICAL SYMBOL INDEX",
    ))
    for symbol in sorted(symbols, key=lambda item: (item["name"].casefold(), item["module"])):
        lines.append(f"  {symbol['name']} — core::{symbol['module']} — {symbol['kind']} — package/core/{symbol['source']}:{symbol['line']}")
    lines.extend(("", "END OF VITTE CORE REFERENCE", ""))
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="fail if documentation is missing or stale")
    args = parser.parse_args()
    generated = render()
    if args.check:
        if not OUTPUT.is_file() or OUTPUT.read_text(encoding="utf-8") != generated:
            print(f"{OUTPUT} is missing or stale; run scripts/generate_core_documentation.py")
            return 1
        print(f"Core documentation is current ({generated.count(chr(10)) + 1} lines).")
        return 0
    OUTPUT.write_text(generated, encoding="utf-8", newline="\n")
    print(f"Wrote {OUTPUT} ({generated.count(chr(10)) + 1} lines, {len(generated.encode('utf-8'))} bytes).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
