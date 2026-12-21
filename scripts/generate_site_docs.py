#!/usr/bin/env python3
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


ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
PACKAGES = ("core", "io", "math")
SYMBOL_LINE = re.compile(
    r"^(?P<name>.+?) — (?P<kind>.+?) — (?P<module>.+?) — "
    r"package/(?P<package>[^/]+)/(?P<source>.+\.vitl):(?P<line>[0-9]+)$"
)
SYMBOL_LINE_CURRENT = re.compile(
    r"^(?P<name>.+?) — (?P<qualified>[^ ]+::[^ ]+) — (?P<kind>.+?) — "
    r"package/(?P<package>[^/]+)/(?P<source>.+\.vitl):(?P<line>[0-9]+)$"
)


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


def expected_outputs() -> dict[Path, bytes]:
    package_records = []
    symbol_records = []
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
        modules = sorted(path.stem for path in package_root.glob("*.vitl"))
        text = manual.read_text(encoding="utf-8")
        index_start = re.search(
            r"(?im)^\s*\d+\.\s+ALPHABETICAL (?:SYMBOL )?INDEX\s*$", text
        )
        if not index_start:
            raise RuntimeError(f"no alphabetical symbol index found in {manual}")
        count = 0
        for line in text[index_start.end() :].splitlines():
            match = SYMBOL_LINE.fullmatch(line.strip())
            current_format = False
            if not match:
                match = SYMBOL_LINE_CURRENT.fullmatch(line.strip())
                current_format = bool(match)
            if not match:
                continue
            data = match.groupdict()
            if data["package"] != name:
                continue
            module = data["qualified"] if current_format else data["module"]
            kind = data["kind"]
            symbol_records.append([data["name"], kind, module, name])
            count += 1
        if not count:
            raise RuntimeError(f"no symbols indexed for package {name}")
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
