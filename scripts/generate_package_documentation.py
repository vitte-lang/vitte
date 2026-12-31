#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Generate and audit the exhaustive source references for Vitte packages."""

from __future__ import annotations

import argparse
import importlib.util
import json
import re
from pathlib import Path

from vitte_source_index import source_inventory


ROOT = Path(__file__).resolve().parents[1]
PARAMETER = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*)\s*:\s*(.+)$")
PACKAGES = {
    "core": "Vitte Core",
    "io": "Vitte I/O",
    "math": "Vitte Math",
}


def split_parameters(value: str) -> list[str]:
    parts: list[str] = []
    start = depth = 0
    for index, character in enumerate(value):
        if character in "(<[":
            depth += 1
        elif character in ")>]":
            depth -= 1
        elif character == "," and depth == 0:
            item = value[start:index].strip()
            if item:
                parts.append(item)
            start = index + 1
    item = value[start:].strip()
    if item:
        parts.append(item)
    return parts


def inventory(package_root: Path) -> tuple[list[dict], dict[str, list[str]], list[Path], list[dict], dict[str, list[str]]]:
    files = sorted(path for path in package_root.rglob("*")
                   if path.is_file() and path.suffix in (".vitl", ".vit")
                   and not path.is_symlink())
    symbols: list[dict] = []
    test_symbols: list[dict] = []
    test_imports: dict[str, list[str]] = {}
    imports: dict[str, list[str]] = {}
    api_files = [path for path in files if path.suffix == ".vitl"]
    for path in api_files:
        declarations, module_imports = source_inventory(path, package_root)
        module = path.relative_to(package_root).with_suffix("").as_posix().replace("/", "::")
        imports[module] = module_imports
        for symbol in declarations:
            symbol["package"] = package_root.name
            symbols.append(symbol)
    for path in (item for item in files if item.suffix == ".vit"):
        declarations, module_imports = source_inventory(path, package_root)
        test_imports[path.relative_to(package_root).as_posix()] = module_imports
        for symbol in declarations:
            symbol["package"] = package_root.name
            test_symbols.append(symbol)
    return symbols, imports, files, test_symbols, test_imports


def procedure_details(symbol: dict) -> tuple[list[tuple[str, str]], str]:
    match = re.search(r"\((.*)\)\s*(?:->\s*(.+))?$", symbol["signature"])
    if not match:
        return [], "Unit"
    parameters = []
    for value in split_parameters(match.group(1)):
        item = PARAMETER.match(value)
        parameters.append((item.group(1), item.group(2).strip()) if item else
                          (value, "type as written in the signature"))
    return parameters, (match.group(2) or "Unit").strip()


def body_summary(symbol: dict) -> list[str]:
    body = [line.rstrip() for line in symbol["body"] if line.strip()]
    executable = [line.strip() for line in body
                  if not line.lstrip().startswith(("#", "//"))]
    loops = sum(bool(re.match(r"(?:while|for)\b", line)) for line in executable)
    branches = sum(bool(re.match(r"(?:if|elif|else)\b", line)) for line in executable)
    calls = sorted(set(re.findall(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(", "\n".join(executable))))
    calls = [name for name in calls if name not in {"if", "while", "for", "return"}]
    returns = sum(bool(re.match(r"return\b", line)) for line in executable)
    return [
        f"Nonblank implementation lines in the source region: {len(executable)}.",
        f"Explicit loop statements in the source region: {loops}.",
        f"Conditional branch statements in the source region: {branches}.",
        f"Return statements in the source region: {returns}.",
        "Direct call names observed: " + (", ".join(calls[:24]) if calls else "none") + ".",
    ]


def module_description(module: str) -> str:
    name = module.split("::")[-1].replace("_", " ")
    return (f"This module groups the declarations implemented in the source file for {name}. "
            "The exact procedure bodies, constants, fields, and source locations are listed below; "
            "no behavior beyond the implementation is inferred.")


def package_dependencies(package: str) -> list[str]:
    manifest_path = ROOT / "package" / package / "vitte.toml"
    if not manifest_path.is_file():
        return []
    text = manifest_path.read_text(encoding="utf-8")
    in_dependencies = False
    result = []
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("["):
            in_dependencies = stripped == "[dependencies]"
        elif in_dependencies and "=" in stripped:
            key, value = stripped.split("=", 1)
            result.append(f"{key.strip()} {value.strip().strip(chr(34))}")
    return result


def source_excerpt(symbol: dict) -> list[str]:
    # Keep the whole implementation next to its contract. This makes the reference
    # reviewable even when an API's behavior is too specific for a safe template.
    output = ["IMPLEMENTATION (verbatim source lines):"]
    source_lines = symbol["body"]
    if not source_lines:
        output.append("  <no following source lines>")
    else:
        output.extend("  " + line for line in source_lines)
    return output


def render(package: str) -> str:
    root = ROOT / "package" / package
    symbols, imports, files, test_symbols, test_imports = inventory(root)
    modules = sorted(imports)
    manifest = root / "vitte.toml"
    version = "unknown"
    if manifest.is_file():
        match = re.search(r'^version\s*=\s*"([^"]+)"', manifest.read_text(encoding="utf-8"), re.M)
        if match:
            version = match.group(1)
    title = PACKAGES[package]
    lines = [
        f"{title.upper()} PACKAGE — EXHAUSTIVE TECHNICAL REFERENCE",
        "Document format: UTF-8 plain text",
        f"Package version declared by vitte.toml: {version}",
        "Source of truth: the checked-in .vit and .vitl files under this package directory.",
        "Visibility: this source grammar has no public/private modifier on these declarations; all top-level declarations are inventoried without assuming an additional visibility rule.",
        "",
        "TABLE OF CONTENTS",
        "  1. Scope, version, and compatibility",
        "  2. Package architecture and dependencies",
        "  3. Complete source tree and audit method",
        "  4. Type and value model",
        "  5. Memory and ownership model",
        "  6. Error and boundary behavior",
        "  7. Numerical, algorithmic, and complexity guidance",
        "  8. Compilation and validation status",
        "  9. Module reference",
        " 10. Practical examples",
        " 11. Portability and security",
        " 12. Complete API reference",
        " 13. Alphabetical symbol index",
        "",
        "1. SCOPE, VERSION, AND COMPATIBILITY",
        f"{title} is distributed as a source package. The package manager archives the manifest, module sources, tests, changelog, and this reference. It does not claim a static or dynamic binary artifact unless the compiler's package build output explicitly provides one.",
        "Release versions use Semantic Versioning. Published version identifiers are immutable. Compiler compatibility and target claims must be taken from the package manifest and signed release manifest; an untested target is not implied by source portability.",
        "",
        "2. PACKAGE ARCHITECTURE AND DEPENDENCIES",
        "Package dependencies declared in vitte.toml: " + (", ".join(package_dependencies(package)) or "none") + ".",
        "Imports observed in source are reproduced exactly in each module entry below. Imports beginning with this package name are intra-package module dependencies. Imports beginning with another package name are package-level dependencies. Built-in language features are not inferred as packages.",
        "The repository dependency graph is Core at the root, with IO and Math depending on Core. No IO-to-Math or Math-to-IO dependency is declared.",
        "",
        "MODULE IMPORT GRAPH",
    ]
    for module in modules:
        values = imports[module]
        lines.append(f"  {package}::{module} -> " + (", ".join(values) if values else "no explicit imports"))
    lines.extend((
        "",
        "3. COMPLETE SOURCE TREE AND AUDIT METHOD",
        "The following recursive source files were included:",
    ))
    for path in files:
        lines.append("  " + path.relative_to(root).as_posix())
    lines.extend((
        f"The source audit found {len(files)} .vit/.vitl files, {len(modules)} library modules, {len(symbols)} library declarations, and {len(test_symbols)} test-program declarations. Every top-level declaration in every recursive source file is classified and documented: `.vitl` declarations are library APIs; `.vit` declarations are test support and are kept in a separate section.",
        "Library API records and test-program records are deliberately distinguished. This avoids presenting a test entry point as an installable package API while retaining complete source-symbol coverage.",
        "TEST SOURCES",
        *["  " + path + " imports " + (", ".join(test_imports[path]) or "no explicit modules")
          for path in test_imports],
        "",
        "4. TYPE AND VALUE MODEL",
        "Exact scalar, pointer, array, generic, and structure types are copied from source signatures. A structure's fields and a constant's initializer are reproduced verbatim. This document does not promise ABI layout, generic monomorphization, implicit conversion, or ownership semantics beyond those established by the compiler and source implementation.",
        "",
        "5. MEMORY AND OWNERSHIP MODEL",
        "The package reference does not infer ownership transfer from raw pointer or slice parameters. A pointer must designate valid storage for the operation unless the implementation explicitly accepts and checks null. Caller-provided capacity, length, alignment, and lifetime remain obligations unless a specific function documents otherwise in source comments or executable checks. No garbage collector or package-wide allocator policy is implied.",
        "",
        "6. ERROR AND BOUNDARY BEHAVIOR",
        "For each procedure, inspect its exact return type, explicit status constants, output parameters, and verbatim body. A returned status, boolean, sentinel, or output value is only assigned the meaning implemented by that source. This document does not reinterpret an error code or promise output preservation where the procedure does not implement it.",
        "",
        "7. NUMERICAL, ALGORITHMIC, AND COMPLEXITY GUIDANCE",
        "Every implementation record reports source-level loop, branch, return, and direct-call observations and includes its source body. This is evidence, not a Big-O promise: bounds depend on parameter values and callees, and the compiler may transform the implementation. Floating-point precision and edge behavior are host/compiler dependent wherever source does not explicitly define a check or special case.",
        "",
        "8. COMPILATION AND VALIDATION STATUS",
        "Documentation generation verifies declaration coverage and staleness; it does not certify that source compiles. The release workflow must run package check and package test before publication. At the time this reference was generated, the package-wide compiler audit is recorded in the accompanying release workflow and changelog; no unverified target support is claimed.",
        "",
        "9. MODULE REFERENCE",
    ))
    for number, module in enumerate(modules, 1):
        module_symbols = [item for item in symbols if item["module"] == module]
        source = module.replace("::", "/") + (".vit" if module.startswith("tests::") else ".vitl")
        kind_counts: dict[str, int] = {}
        for item in module_symbols:
            kind_counts[item["kind"]] = kind_counts.get(item["kind"], 0) + 1
        lines.extend((
            "",
            f"9.{number} MODULE {package}::{module}",
            "SOURCE: package/" + package + "/" + source,
            "PURPOSE: " + module_description(module),
            "IMPORTS: " + (", ".join(imports[module]) if imports[module] else "none"),
            f"TOP-LEVEL DECLARATIONS: {len(module_symbols)}",
            "DECLARATION PROFILE: " + (", ".join(f"{kind} {count}" for kind, count in sorted(kind_counts.items())) or "none"),
            "DECLARATION NAMES: " + (", ".join(item["name"] for item in module_symbols[:18]) or "none"),
        ))
    if package == "io":
        readme = root / "README.md"
        if readme.is_file():
            lines.extend(("", "IO PACKAGE NOTES FROM README.md (verbatim)", ""))
            lines.extend(readme.read_text(encoding="utf-8").splitlines())
    lines.extend((
        "",
        "10. PRACTICAL EXAMPLES",
        "The examples below use declarations present in this source tree. Their expected stdout is recorded as a JSON string. Documentation validation runs all nine package examples and compares exact stdout; a passing run is evidence for the compiler/runtime host used by that workflow only.",
        "",
    ))
    if package == "io":
        examples = [
            ("Simple", "#import <io/buffer>\nproc main()\n    println(buffer_is_empty(0))", "true\n"),
            ("Intermediate", "#import <io/buffer>\nproc main()\n    mut length: i32 = 0\n    mut bytes: u32[4] = [0, 0, 0, 0]\n    const status: i32 = buffer_append_byte(&mut bytes[0], 4, &mut length, 65)\n    println(status)", "0\n"),
            ("Advanced", "#import <io/binary>\nproc main()\n    mut bytes: u32[8] = [0, 0, 0, 0, 0, 0, 0, 0]\n    const status: i32 = binary_write_u32(&mut bytes[0], 8, 0, BINARY_ENDIAN_BIG, 305419896)\n    println(status)", "0\n"),
        ]
    elif package == "math":
        examples = [
            ("Simple", "#import <math/absolute>\nproc main()\n    println(math_abs_f64(-3.0))", "3\n"),
            ("Intermediate", "#import <math/arithmetic>\nproc main()\n    const sum: i32 = math_arithmetic_add_i32(20, 22)\n    println(sum)", "42\n"),
            ("Advanced", "#import <math/vector>\nproc main()\n    const distance: f64 = math_vector_abs(-3.0)\n    const bounded: f64 = math_vector_min(distance, math_vector_max(1.0, 2.0))\n    println(bounded)", "2\n"),
        ]
    else:
        examples = []
    for level, example, expected_stdout in examples:
        lines.extend((level + " example:", "EXPECTED STDOUT (JSON): " + json.dumps(expected_stdout),
                      *["    " + item for item in example.splitlines()], ""))
    lines.extend((
        "11. PORTABILITY AND SECURITY",
        "Source-only distribution avoids shipping architecture-specific package binaries. It does not prove that the compiler, C runtime, operating-system calls, linker, or foreign symbols are available on every target. Platform support is claimed only when a target is explicitly listed in the manifest and passes the release validation gate; source portability alone is not target validation.",
        "The package manager verifies archive SHA-256 digests and official Ed25519 signatures, validates manifests, rejects unsafe archive members, and records installed-file digests. The release registry and its pinned public keys define the trust roots. Private signing keys must remain in the CI secret store.",
        "",
        "12. COMPLETE API REFERENCE",
    ))
    for symbol in symbols:
        kind = "foreign procedure" if symbol["extern"] else symbol["kind"]
        lines.extend((
            "",
            f"SYMBOL {symbol['name']}",
            f"KIND: {kind}",
            f"MODULE: {package}::{symbol['module']}",
            f"SOURCE LOCATION: package/{package}/{symbol['source']}:{symbol['line']}",
            "EXACT DECLARATION: " + symbol["signature"],
        ))
        if symbol["comments"]:
            lines.append("SOURCE COMMENTS:")
            lines.extend("  " + comment for comment in symbol["comments"])
        if symbol["kind"] == "proc":
            parameters, result = procedure_details(symbol)
            lines.append("PARAMETERS:")
            if parameters:
                lines.extend(f"  {name}: {type_name}." for name, type_name in parameters)
            else:
                lines.append("  None.")
            lines.extend((f"RETURN TYPE: {result}.",
                          "DESCRIPTION: Procedure implemented or declared by this module; the exact operation is the source body printed below.",
                          "PRECONDITIONS: Follow the parameter types and explicit checks in the implementation. Invalid pointers, lengths, capacities, domains, and arithmetic bounds are not assumed safe unless checked.",
                          "POSTCONDITIONS: Follow explicit writes and return paths in the implementation. A caller must inspect the result before relying on output parameters when the procedure can fail.",
                          "ERRORS AND EDGE CASES: Enumerated statuses, sentinel results, and handled branches are visible in the declaration context and implementation; no additional cases are invented.",
                          "COMPLEXITY: The structural observations below are source facts, not a stable complexity contract. Callee costs and value-dependent loops apply.",
                          "MEMORY: No ownership transfer is implied by pointer or array syntax. The body is reproduced to expose actual reads and writes.",
                          *["IMPLEMENTATION SHAPE: " + value for value in body_summary(symbol)]))
            if symbol["extern"]:
                lines.append("LINKAGE: Requires the exact foreign implementation and compatible host ABI.")
        elif symbol["kind"] == "struct":
            lines.extend(("DESCRIPTION: Structure declaration; all source fields are listed verbatim.", "FIELDS:"))
            lines.extend("  " + field for field in symbol["fields"])
            lines.extend(("MEMORY: No allocator, destructor, or ownership behavior is implied by the declaration.",
                          "PORTABILITY: Concrete ABI layout is compiler and target dependent unless separately specified."))
        elif symbol["kind"] in ("const", "mut"):
            lines.extend(("DESCRIPTION: Module-level value declaration.",
                          "INITIALIZER: " + (symbol["signature"].partition("=")[2].strip() or "none written") + ".",
                          "LIFETIME: Determined by the language's module-level storage rules."))
        else:
            lines.extend(("DESCRIPTION: Type-level declaration; the source declaration and following implementation are shown exactly.",
                          "CONTRACT: No additional representation, variance, layout, or conversion guarantee is inferred."))
        lines.extend(source_excerpt(symbol))
    lines.extend(("", "12A. TEST PROGRAM SYMBOLS", "The following declarations are defined in `.vit` test programs. They are test-local implementation details, not package imports. Their complete source bodies are included so the recursive symbol audit also covers tests."))
    for symbol in test_symbols:
        lines.extend(("", f"TEST SYMBOL {symbol['name']}", f"KIND: {'foreign procedure' if symbol['extern'] else symbol['kind']}",
                      f"SOURCE LOCATION: package/{package}/{symbol['source']}:{symbol['line']}",
                      "EXACT DECLARATION: " + symbol["signature"]))
        if symbol["comments"]:
            lines.append("SOURCE COMMENTS:")
            lines.extend("  " + comment for comment in symbol["comments"])
        lines.extend(source_excerpt(symbol))
    lines.extend(("", "TEST SYMBOL INDEX"))
    for symbol in sorted(test_symbols, key=lambda item: (item["name"].casefold(), item["source"])):
        lines.append(f"  {symbol['name']} — test source {symbol['source']} — {symbol['kind']} — package/{package}/{symbol['source']}:{symbol['line']}")
    lines.extend(("", "13. ALPHABETICAL SYMBOL INDEX"))
    for symbol in sorted(symbols, key=lambda item: (item["name"].casefold(), item["module"], item["source"])):
        lines.append(f"  {symbol['name']} — {package}::{symbol['module']} — {symbol['kind']} — package/{package}/{symbol['source']}:{symbol['line']}")
    lines.extend(("", f"END OF {title.upper()} REFERENCE", ""))
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--package", choices=sorted(PACKAGES), help="generate one package reference")
    parser.add_argument("--all", action="store_true", help="generate all three package references")
    parser.add_argument("--check", action="store_true", help="fail if a generated reference is stale")
    arguments = parser.parse_args()
    if arguments.all and arguments.package:
        parser.error("--all and --package cannot be combined")
    selected = sorted(PACKAGES) if arguments.all else [arguments.package] if arguments.package else ["io", "math"]
    failed = False
    for package in selected:
        if package == "core":
            generator_path = ROOT / "scripts" / "generate_core_documentation.py"
            specification = importlib.util.spec_from_file_location("vitte_core_documentation", generator_path)
            if specification is None or specification.loader is None:
                raise RuntimeError(f"cannot load {generator_path}")
            generator = importlib.util.module_from_spec(specification)
            specification.loader.exec_module(generator)
            generated = generator.render()
        else:
            generated = render(package)
        # Source excerpts use two-space indentation in the manual. Keep empty
        # excerpt lines truly empty so generated references pass whitespace
        # checks and remain readable in plain-text viewers.
        generated = re.sub(r"(?m)^[\t ]+$", "", generated)
        output = ROOT / "package" / package / "documentation.txt"
        if arguments.check:
            if not output.is_file() or output.read_text(encoding="utf-8") != generated:
                print(f"{output} is missing or stale; run scripts/generate_package_documentation.py --package {package}")
                failed = True
            else:
                symbol_count = len(inventory(ROOT / "package" / package)[0]) if package != "core" else generated.count("\nSYMBOL ")
                print(f"{package}: current, {symbol_count} declarations, {len(generated.splitlines())} lines")
        else:
            output.write_text(generated, encoding="utf-8", newline="\n")
            print(f"Wrote {output} ({len(generated.splitlines())} lines, {len(generated.encode('utf-8'))} bytes).")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
