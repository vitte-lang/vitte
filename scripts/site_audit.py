#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Check a rendered Vitte site for broken local links and invalid Vitte examples."""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import os
import re
import subprocess
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
from collections import defaultdict
from html.parser import HTMLParser
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class PageParser(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.links: list[str] = []
        self.ids: set[str] = set()
        self.examples: list[str] = []
        self.canonical: str | None = None
        self._code: list[str] | None = None

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        values = dict(attrs)
        identifier = values.get("id") or values.get("name")
        if identifier:
            self.ids.add(identifier)
        if tag in {"a", "link", "script", "img", "source", "iframe"}:
            for key in ("href", "src"):
                value = values.get(key)
                if value:
                    self.links.append(value)
        if tag == "link" and values.get("rel") == "canonical":
            self.canonical = values.get("href")
        if tag == "code" and self._code is None and re.search(r"(?:^|\s)language-vit(?:te|l)?(?:\s|$)", values.get("class", "")):
            self._code = []

    def handle_endtag(self, tag: str) -> None:
        if tag == "code" and self._code is not None:
            self.examples.append("".join(self._code))
            self._code = None

    def handle_data(self, data: str) -> None:
        if self._code is not None:
            self._code.append(data)


def resolve_local(site: Path, source: Path, value: str) -> tuple[Path | None, str]:
    parsed = urllib.parse.urlsplit(value)
    route = urllib.parse.unquote(parsed.path)
    if route.startswith("/"):
        base = site / route.lstrip("/")
    elif route:
        base = source.parent / route
    else:
        base = source
    candidates = [base]
    if not base.suffix:
        candidates.extend([base / "index.html", base.with_suffix(".html")])
    for candidate in candidates:
        if candidate.is_file():
            return candidate.resolve(), parsed.fragment
    return None, parsed.fragment


def audit(site: Path, examples: bool, external: bool) -> int:
    pages = sorted(site.rglob("*.html"))
    parsers: dict[Path, PageParser] = {}
    failures: list[str] = []
    all_links: list[tuple[Path, str]] = []
    example_sources: list[tuple[Path, str]] = []
    for path in pages:
        parser = PageParser()
        parser.feed(path.read_text(encoding="utf-8"))
        parsers[path.resolve()] = parser
        all_links.extend((path.resolve(), link) for link in parser.links)
        example_sources.extend((path, source) for source in parser.examples)

    site_origin = next((
        (urllib.parse.urlsplit(parser.canonical).scheme, urllib.parse.urlsplit(parser.canonical).netloc)
        for parser in parsers.values() if parser.canonical
    ), ("", ""))

    checked_links = 0
    fragment_targets: dict[Path, set[str]] = defaultdict(set)
    for source, link in all_links:
        if link.startswith(("mailto:", "tel:", "data:", "javascript:")):
            continue
        parsed = urllib.parse.urlsplit(link)
        if parsed.scheme or parsed.netloc:
            if (parsed.scheme, parsed.netloc) == site_origin:
                target, fragment = resolve_local(site, source, link)
                checked_links += 1
                if target is None:
                    failures.append(f"broken local link in {source.relative_to(site)}: {link}")
                elif fragment and target.suffix == ".html":
                    fragment_targets[target].add(urllib.parse.unquote(fragment))
            elif external and parsed.scheme in {"http", "https"}:
                continue
            continue
        target, fragment = resolve_local(site, source, link)
        checked_links += 1
        if target is None:
            failures.append(f"broken local link in {source.relative_to(site)}: {link}")
        elif fragment and target.suffix == ".html":
            fragment_targets[target].add(urllib.parse.unquote(fragment))
    for target, fragments in fragment_targets.items():
        parser = parsers.get(target)
        if parser is None:
            parser = PageParser()
            parser.feed(target.read_text(encoding="utf-8"))
        for fragment in sorted(fragments - parser.ids):
            failures.append(f"missing fragment #{fragment} in {target.relative_to(site)}")

    if examples:
        env = os.environ.copy()
        env.update({"VITTE_ROOT": str(ROOT), "VITTE_PATH": str(ROOT / "package"), "VITTEC": str(ROOT / ".bin/vittec")})
        with tempfile.TemporaryDirectory(prefix="vitte-site-audit-") as temporary:
            for number, (page, source) in enumerate(example_sources, 1):
                path = Path(temporary) / f"example-{number}.vit"
                path.write_text(source, encoding="utf-8")
                result = subprocess.run([str(ROOT / "scripts/vitte"), "check", str(path)],
                                        cwd=ROOT, env=env, text=True, capture_output=True)
                if result.returncode:
                    detail = (result.stdout + result.stderr).strip().replace("\n", " | ")
                    failures.append(f"invalid Vitte example {number} in {page.relative_to(site)}: {detail}")

    external_count = 0
    if external:
        urls = sorted({
            link for _, link in all_links
            if urllib.parse.urlsplit(link).scheme in {"http", "https"}
            and (urllib.parse.urlsplit(link).scheme, urllib.parse.urlsplit(link).netloc) != site_origin
            and not urllib.parse.urlsplit(link).path.endswith("/issues/new")
            and "/edit/" not in urllib.parse.urlsplit(link).path
        })
        def check_external(url: str) -> tuple[str, str | None]:
            headers = {"User-Agent": "Vitte-site-audit/1.0"}
            try:
                request = urllib.request.Request(url, method="HEAD", headers=headers)
                with urllib.request.urlopen(request, timeout=10) as response:
                    if response.status >= 400:
                        raise urllib.error.HTTPError(url, response.status, "bad response", response.headers, None)
                return url, None
            except urllib.error.HTTPError as error:
                if error.code not in {403, 405, 501}:
                    return url, str(error)
            except (urllib.error.URLError, TimeoutError) as error:
                return url, str(error)

            # Some hosts reject HEAD while serving GET. A one-byte range request
            # distinguishes that case without downloading an entire release asset.
            try:
                request = urllib.request.Request(url, headers={**headers, "Range": "bytes=0-0"})
                with urllib.request.urlopen(request, timeout=10) as response:
                    response.read(1)
                    if response.status >= 400:
                        raise urllib.error.HTTPError(url, response.status, "bad response", response.headers, None)
                return url, None
            except (urllib.error.HTTPError, urllib.error.URLError, TimeoutError) as error:
                return url, str(error)

        with ThreadPoolExecutor(max_workers=2) as pool:
            futures = [pool.submit(check_external, url) for url in urls]
            for future in as_completed(futures):
                url, error = future.result()
                if error:
                    failures.append(f"external link failed: {url} ({error})")
            external_count = len(urls)

    print(f"HTML pages: {len(pages)}")
    print(f"Internal links: {checked_links}")
    if examples:
        print(f"Vitte examples compiled: {len(example_sources)}")
    if external:
        print(f"External links checked: {external_count}")
    print(f"Failures: {len(failures)}")
    for failure in failures:
        print(f"  {failure}")
    return 1 if failures else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", type=Path, required=True, help="rendered Jekyll output directory")
    parser.add_argument("--no-examples", action="store_true", help="skip Vitte compiler checks")
    parser.add_argument("--external-links", action="store_true", help="check HTTP(S) links over the network")
    args = parser.parse_args()
    site = args.site.resolve()
    if not site.is_dir():
        print(f"rendered site directory does not exist: {site}", file=sys.stderr)
        return 2
    return audit(site, not args.no_examples, args.external_links)


if __name__ == "__main__":
    raise SystemExit(main())
