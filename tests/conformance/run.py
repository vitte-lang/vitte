#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Validate the manifest that maps Vitte's language specification to tests."""

from __future__ import annotations

import argparse
import json
import re
import sys
from collections import Counter
from pathlib import Path


REQUIRED_CATEGORIES = {
    "valid-programs",
    "invalid-programs",
    "syntax",
    "semantics",
    "types",
    "execution",
    "abi",
    "numerical",
    "alignment-structures",
    "generics",
    "portability",
    "diagnostics",
    "regressions",
}


def fail(message: str) -> int:
    print(f"conformance manifest: {message}", file=sys.stderr)
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument(
        "--manifest",
        type=Path,
        default=Path("tests/conformance/corpus.json"),
    )
    args = parser.parse_args()
    root = args.root.resolve()
    manifest_path = args.manifest
    if not manifest_path.is_absolute():
        manifest_path = root / manifest_path

    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        return fail(f"cannot read {manifest_path}: {error}")

    if manifest.get("schema") != "vitte-language-conformance":
        return fail("unexpected schema name")
    if manifest.get("schemaVersion") != 1:
        return fail("unsupported schemaVersion")

    for spec_path in manifest.get("basis", []):
        if not (root / spec_path).is_file():
            return fail(f"specification source is missing: {spec_path}")

    declared_targets = set(manifest.get("makeTargets", []))
    makefile = (root / "Makefile").read_text(encoding="utf-8")
    defined_targets = {
        match.group(1)
        for match in re.finditer(r"^([A-Za-z0-9_.-]+):", makefile, re.MULTILINE)
    }
    absent_targets = sorted(declared_targets - defined_targets)
    if absent_targets:
        return fail("Make targets are not defined: " + ", ".join(absent_targets))

    rows = manifest.get("coverage")
    if not isinstance(rows, list) or not rows:
        return fail("coverage must be a non-empty array")

    categories: set[str] = set()
    ids: set[str] = set()
    category_fixture_counts: Counter[str] = Counter()
    unique_fixtures: set[Path] = set()
    retained_inputs: set[Path] = set()
    for row in rows:
        row_id = row.get("id")
        category = row.get("category")
        if not isinstance(row_id, str) or not row_id or row_id in ids:
            return fail(f"missing or duplicate coverage id: {row_id!r}")
        ids.add(row_id)
        if category not in REQUIRED_CATEGORIES:
            return fail(f"unknown category in {row_id}: {category!r}")
        categories.add(category)

        spec_refs = row.get("spec", [])
        if not spec_refs:
            return fail(f"{row_id} has no specification reference")
        for spec_ref in spec_refs:
            source = spec_ref.split("#", 1)[0]
            if not (root / source).is_file():
                return fail(f"{row_id} references missing specification file: {source}")

        verified_by = row.get("verifiedBy", [])
        if not verified_by:
            return fail(f"{row_id} has no test runner target")
        unknown_targets = sorted(set(verified_by) - declared_targets)
        if unknown_targets:
            return fail(f"{row_id} uses undeclared Make targets: {', '.join(unknown_targets)}")

        fixture_patterns = row.get("fixtures", [])
        if not fixture_patterns:
            return fail(f"{row_id} has no fixture patterns")
        matched: set[Path] = set()
        for pattern in fixture_patterns:
            if Path(pattern).is_absolute() or ".." in Path(pattern).parts:
                return fail(f"{row_id} fixture escapes repository: {pattern}")
            matches = {path for path in root.glob(pattern) if path.is_file()}
            if not matches:
                return fail(f"{row_id} fixture pattern has no files: {pattern}")
            matched.update(matches)
        category_fixture_counts[category] += len(matched)
        unique_fixtures.update(matched)

        for pattern in row.get("retainedInputs", []):
            if Path(pattern).is_absolute() or ".." in Path(pattern).parts:
                return fail(f"{row_id} retained input escapes repository: {pattern}")
            matches = {path for path in root.glob(pattern) if path.is_file()}
            if not matches:
                return fail(f"{row_id} retained input pattern has no files: {pattern}")
            retained_inputs.update(matches)

    missing_categories = sorted(REQUIRED_CATEGORIES - categories)
    if missing_categories:
        return fail("categories without cases: " + ", ".join(missing_categories))

    print(
        "Conformance manifest valid: "
        f"{len(rows)} coverage groups, {len(unique_fixtures)} distinct fixture files"
    )
    for category in sorted(REQUIRED_CATEGORIES):
        print(f"  {category}: {category_fixture_counts[category]} mapped fixtures")
    if retained_inputs:
        print(
            f"  retained fuzz inputs: {len(retained_inputs)} "
            "(campaign seeds; replay requires a supported libFuzzer toolchain)"
        )
    print("Expected results remain in the original test runners.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
