#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Synchronize the official site's package manuals and search catalogue.

This generator has no third-party dependencies. It copies package reference
files byte-for-byte, then indexes the audited symbol lists at the end of each
manual so the website can search declarations without reformatting their text.
"""

from __future__ import annotations

import argparse
from html.parser import HTMLParser
import json
import re
import sys
import tomllib
from pathlib import Path

from vitte_source_index import source_inventory


ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
PACKAGES = ("core", "io", "math")
class GlossaryIndexer(HTMLParser):
    """Extract glossary terms and definitions into searchable page records."""

    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.records: list[dict[str, str]] = []
        self._term = ""
        self._term_id = ""
        self._parts: list[str] = []
        self._capture: str | None = None

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        values = {key: value or "" for key, value in attrs}
        if tag == "dt":
            self._capture = "term"
            self._term_id = values.get("id", "")
            self._parts = []
        elif tag == "dd":
            self._capture = "definition"
            self._parts = []

    def handle_endtag(self, tag: str) -> None:
        if tag == "dt" and self._capture == "term":
            self._term = " ".join("".join(self._parts).split())
            self._capture = None
        elif tag == "dd" and self._capture == "definition":
            definition = " ".join("".join(self._parts).split())
            if self._term and definition:
                self.records.append(
                    {
                        "name": self._term,
                        "kind": "page",
                        "package": "",
                        "module": "",
                        "description": definition,
                        "url": f"/glossary/#{self._term_id}" if self._term_id else "/glossary/",
                    }
                )
            self._capture = None

    def handle_data(self, data: str) -> None:
        if self._capture:
            self._parts.append(data)


def read_front_matter(path: Path) -> dict[str, str]:
    try:
        text = path.read_text(encoding="utf-8")
    except (OSError, UnicodeError):
        return {}
    if not text.startswith("---\n"):
        return {}
    end = text.find("\n---\n", 4)
    if end < 0:
        return {}
    fields: dict[str, str] = {}
    for line in text[4:end].splitlines():
        match = re.match(r"^([A-Za-z0-9_-]+):\s*(.*?)\s*$", line)
        if match:
            value = match.group(2).strip().strip('"\'')
            fields[match.group(1)] = value
    return fields


def configured_repository_url() -> str:
    config = (DOCS / "_config.yml").read_text(encoding="utf-8")
    match = re.search(r"(?m)^  url:\s*['\"]([^'\"]+)['\"]\s*$", config)
    if not match:
        raise RuntimeError("docs/_config.yml does not define repository.url")
    return match.group(1).rstrip("/")


def expected_outputs() -> dict[Path, bytes]:
    package_records = []
    symbol_records = []
    repository_url = configured_repository_url()
    published: dict[str, list[str]] = {}
    index_path = DOCS / "api/v1/packages/index.json"
    if index_path.exists():
        for entry in json.loads(index_path.read_text(encoding="utf-8")).get("packages", []):
            published[entry["name"]] = [item["version"] for item in entry.get("versions", [])]

    for name in PACKAGES:
        package_root = ROOT / "package" / name
        manual = package_root / "documentation.txt"
        manifest_path = package_root / "vitte.toml"
        if not manual.is_file() or not manifest_path.is_file():
            raise RuntimeError(f"missing source manual or manifest for package {name}")
        manifest = tomllib.loads(manifest_path.read_text(encoding="utf-8"))
        package = manifest.get("package", {})
        module_paths = sorted(path for path in package_root.rglob("*.vitl") if not path.is_symlink())
        test_paths = sorted(path for path in package_root.rglob("*.vit") if not path.is_symlink())
        module_records = [(path, *source_inventory(path, package_root)) for path in module_paths]
        test_records = [(path, *source_inventory(path, package_root)) for path in test_paths]
        modules = [path.relative_to(package_root).with_suffix("").as_posix().replace("/", "::")
                   for path in module_paths]
        text = manual.read_text(encoding="utf-8")
        package_symbols = [symbol for _, declarations, _ in module_records for symbol in declarations]
        package_test_symbols = [symbol for _, declarations, _ in test_records for symbol in declarations]
        count = len(package_symbols)
        if not count:
            raise RuntimeError(f"no source declarations indexed for package {name}")
        for symbol in package_symbols:
            kind = "foreign procedure" if symbol["extern"] else symbol["kind"]
            source_path = symbol["source"]
            symbol_records.append({
                "name": symbol["name"],
                "kind": kind,
                "category": symbol["kind"],
                "package": name,
                "module": f"{name}::{symbol['module']}",
                "signature": symbol["signature"],
                "source": source_path,
                "line": symbol["line"],
                "sourceUrl": f"{repository_url}/blob/main/package/{name}/{source_path}#L{symbol['line']}",
                "url": f"/packages/{name}/documentation.txt",
            })
        package_records.append(
            {
                "name": name,
                "version": str(package.get("version", "unknown")),
                "description": str(package.get("description", "")),
                "license": str(package.get("license", "")),
                "minimumCompiler": str(package.get("minimum-vitte-version", "")),
                "dependencies": manifest.get("dependencies", {}),
                "modules": modules,
                "moduleCount": len(modules),
                "symbolCount": count,
                "testSymbolCount": len(package_test_symbols),
                "publishedVersions": published.get(name, []),
                "manual": f"/packages/{name}/documentation.txt",
            }
        )

    outputs: dict[Path, bytes] = {}
    for name in PACKAGES:
        outputs[DOCS / "packages" / name / "documentation.txt"] = (
            ROOT / "package" / name / "documentation.txt"
        ).read_bytes()
    outputs[DOCS / "_data" / "package-docs.json"] = (
        json.dumps(package_records, ensure_ascii=False, indent=2) + "\n"
    ).encode("utf-8")

    page_records = []
    # Jekyll pages can be Markdown or HTML. Include authored HTML pages too so
    # course lessons and glossary entries appear in the same site search index.
    page_paths = set(DOCS.rglob("*.md")) | set(DOCS.rglob("*.html"))
    for path in sorted(page_paths):
        if "offline-site" in path.parts or path.name == "README.md":
            continue
        front = read_front_matter(path)
        permalink = front.get("permalink")
        if not permalink or not front.get("title") or front.get("layout") == "redirect":
            continue
        description = front.get("description", "")
        page_records.append(
            {
                "name": front["title"],
                "kind": "page",
                "package": "",
                "module": "",
                "description": description,
                "url": permalink,
            }
        )
        if path == DOCS / "glossary.html":
            glossary = GlossaryIndexer()
            glossary.feed(path.read_text(encoding="utf-8"))
            page_records.extend(glossary.records)
    search_index = {"pages": page_records, "symbols": symbol_records}
    outputs[DOCS / "search-index.json"] = (
        json.dumps(search_index, ensure_ascii=False, separators=(",", ":")) + "\n"
    ).encode("utf-8")
    return outputs


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="report generated files that are out of date")
    args = parser.parse_args()
    stale = []
    try:
        outputs = expected_outputs()
    except (OSError, UnicodeError, json.JSONDecodeError, tomllib.TOMLDecodeError, RuntimeError) as error:
        print(f"site documentation generation failed: {error}", file=sys.stderr)
        return 2
    for path, content in outputs.items():
        if args.check:
            if not path.is_file() or path.read_bytes() != content:
                stale.append(path.relative_to(ROOT).as_posix())
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
    if stale:
        print("generated site files are stale:", file=sys.stderr)
        for path in stale:
            print(f"  {path}", file=sys.stderr)
        return 1
    if not args.check:
        print(f"synchronized {len(PACKAGES)} package manuals and their symbol search index")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
