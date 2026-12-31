#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Replace retired French/legacy site pages with English client redirects."""

from __future__ import annotations

import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
CANONICAL_SOURCE = {"index.html", "404.html"}


def route_from_source(path: Path) -> str:
    rel = path.relative_to(DOCS)
    # The old formatter documents had been assigned /tools/formatter/* routes,
    # which collide with the new canonical tools/formatter.md page. Preserve
    # their original /formatter/* URLs and redirect those to the canonical page.
    if rel.parts and rel.parts[0] == "formatter":
        stem = rel.with_suffix("").as_posix()
        return f"/{stem}/"
    text = path.read_text(encoding="utf-8", errors="replace")
    if text.startswith("---\n"):
        end = text.find("\n---\n", 4)
        if end >= 0:
            match = re.search(r"(?m)^permalink:\s*[\"']?([^\"'\s]+)", text[4:end])
            if match:
                return match.group(1).rstrip("/") + "/"
    if rel.name == "index.html" or rel.name == "index.md":
        stem = rel.parent.as_posix()
        return "/" if stem == "." else f"/{stem}/"
    return f"/{rel.with_suffix('').as_posix()}/"


def destination(route: str) -> str:
    if route.startswith("/cours/"):
        match = re.search(r"/(\d\d)-", route)
        number = int(match.group(1)) if match else 1
        return "/guide/beginner/" if number <= 7 else "/guide/intermediate/" if number <= 13 else "/guide/advanced/"
    if route.startswith("/reference/"):
        slug = route.removeprefix("/reference/").strip("/")
        if slug in {"capabilities", "support"}:
            return "/compatibility/"
        if slug == "cli":
            return "/cli/"
        if slug in {"bibliotheques", "catalogue-modules"}:
            return "/packages/"
        if slug == "json":
            return "/packages/json/"
        if slug in {"edition-vscode", "configuration-vscode", "navigation-vscode", "diagnostics-vscode"}:
            return "/tools/lsp/"
        if slug == "types":
            return "/language/types/"
        if slug == "syntaxe" or slug == "mots-cles":
            return "/language/grammar/"
        return "/language/reference/"
    if route.startswith("/guides/"):
        slug = route.removeprefix("/guides/").strip("/")
        return {
            "installation-depannage": "/installation/",
            "package-manager": "/package-manager/",
            "vscode-extension": "/tools/lsp/",
            "diagnostics": "/cli/",
            "erreurs-courantes": "/faq/",
        }.get(slug, "/getting-started/")
    if route.startswith("/lsp/"):
        return "/tools/lsp/"
    if route.startswith("/formatter/"):
        return "/tools/formatter/"
    if route.startswith("/debugger/"):
        return "/tools/debugger/"
    if route.startswith("/ffi/"):
        return "/compiler/"
    if route.startswith("/development/"):
        return "/compatibility/"
    if route.startswith("/packages/generated/category-") or route.startswith("/packages/") and route not in {"/packages/core/", "/packages/io/", "/packages/math/", "/packages/json/"}:
        return "/packages/"
    if route.startswith("/license/"):
        return "/license/"
    return {
        "/apprendre/": "/getting-started/",
        "/exemples/": "/examples/",
        "/guides/": "/getting-started/",
        "/module/json/": "/packages/json/",
        "/modules/": "/packages/",
        "/nouveautes/": "/changelog/",
        "/outils/": "/tools/",
        "/projet/": "/about/",
        "/projets/configuration-json/": "/packages/json/",
        "/platforms/": "/compatibility/",
    }.get(route, "/")


def main() -> int:
    candidates = []
    for path in DOCS.rglob("*"):
        if not path.is_file() or "offline-site" in path.parts:
            continue
        rel = path.relative_to(DOCS)
        if any(part.startswith("_") for part in rel.parts):
            continue
        if rel.as_posix() in CANONICAL_SOURCE:
            continue
        if rel.as_posix() in {
            "packages/index.html",
            "packages/generated/package-core.html",
            "packages/generated/package-json.html",
        }:
            path.unlink()
            continue
        if path.suffix not in {".html", ".md"}:
            continue
        if rel.as_posix() in {
            "about.md", "getting-started.md", "installation.md", "downloads.md",
            "releases.md", "changelog.md", "compatibility.md", "roadmap.md",
            "contributing.md", "faq.md", "package-manager.md", "compiler.md",
            "runtime.md", "cli.md", "index.html",
            "packages/index.md", "packages/core/index.md", "packages/io/index.md",
            "packages/math/index.md", "packages/json/index.md",
        }:
            continue
        if rel.as_posix().startswith(("guide/", "language/", "compiler/", "backend/", "examples/", "license/", "registry/", "tools/")):
            continue
        candidates.append(path)

    for path in candidates:
        route = route_from_source(path)
        target = destination(route)
        if route == target:
            continue
        front = (
            "---\n"
            "layout: redirect\n"
            "lang: en\n"
            f"title: Page moved\n"
            f"permalink: \"{route}\"\n"
            f"redirect_url: \"{target}\"\n"
            "---\n"
        )
        path.write_text(front, encoding="utf-8", newline="\n")
    print(f"replaced {len(candidates)} legacy pages with redirects")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
