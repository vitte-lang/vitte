#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Lex Vitte source and inventory top-level package declarations.

This is deliberately a small source lexer rather than a declaration regex. It
ignores comments and string contents, tracks physical source locations, and
recognizes declarations only at column zero, matching the package module
layout used by the current Vitte grammar.
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path


DECLARATION_KINDS = {"proc", "struct", "type", "enum", "const", "mut", "interface"}


@dataclass(frozen=True)
class Token:
    value: str
    kind: str
    line: int
    column: int
    start: int
    end: int


def tokenize(source: str) -> list[Token]:
    """Return significant Vitte tokens and newline markers with source spans."""
    tokens: list[Token] = []
    index = 0
    line = 1
    column = 0
    length = len(source)

    while index < length:
        character = source[index]
        if character in " \t\f\v":
            index += 1
            column += 1
            continue

        if character in "\r\n":
            start = index
            if character == "\r" and index + 1 < length and source[index + 1] == "\n":
                index += 2
            else:
                index += 1
            tokens.append(Token("\\n", "newline", line, column, start, index))
            line += 1
            column = 0
            continue

        # Vitte line comments begin with '#'. Import directives are parsed
        # separately from raw lines and are not declaration tokens.
        if character == "#" or source.startswith("//", index):
            while index < length and source[index] not in "\r\n":
                index += 1
                column += 1
            continue

        # Accept C-style comments when scanning mixed source trees, while
        # preserving line numbers. They do not form declarations in Vitte.
        if source.startswith("/*", index):
            index += 2
            column += 2
            while index < length and not source.startswith("*/", index):
                if source[index] in "\r\n":
                    if source[index] == "\r" and index + 1 < length and source[index + 1] == "\n":
                        index += 2
                    else:
                        index += 1
                    line += 1
                    column = 0
                else:
                    index += 1
                    column += 1
            if index < length:
                index += 2
                column += 2
            continue

        start = index
        token_line = line
        token_column = column

        if character == '"':
            index += 1
            column += 1
            while index < length:
                current = source[index]
                if current == "\\" and index + 1 < length:
                    index += 2
                    column += 2
                    continue
                if current == '"':
                    index += 1
                    column += 1
                    break
                if current in "\r\n":
                    break
                index += 1
                column += 1
            tokens.append(Token(source[start:index], "string", token_line, token_column, start, index))
            continue

        if character == "_" or character.isalpha():
            index += 1
            column += 1
            while index < length and (source[index] == "_" or source[index].isalnum()):
                index += 1
                column += 1
            tokens.append(Token(source[start:index], "identifier", token_line, token_column, start, index))
            continue

        if character.isdigit():
            index += 1
            column += 1
            while index < length and (source[index].isalnum() or source[index] in "._"):
                index += 1
                column += 1
            tokens.append(Token(source[start:index], "number", token_line, token_column, start, index))
            continue

        pair = source[index:index + 2]
        if pair in {"->", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", "%=", ".."}:
            index += 2
            column += 2
            tokens.append(Token(pair, "punctuation", token_line, token_column, start, index))
            continue

        index += 1
        column += 1
        tokens.append(Token(character, "punctuation", token_line, token_column, start, index))

    return tokens


def source_imports(source: str) -> list[str]:
    """Read exact top-level ``#import <...>`` directives from module source."""
    imports: set[str] = set()
    for line in source.splitlines():
        if line[:1].isspace():
            continue
        stripped = line.strip()
        if not stripped.startswith("#import"):
            continue
        rest = stripped[len("#import"):]
        if rest and not rest[0].isspace() and rest[0] != "<":
            continue
        rest = rest.strip()
        if len(rest) >= 2 and rest[0] == "<" and rest[-1] == ">":
            module = rest[1:-1].strip()
            if module:
                imports.add(module)
    return sorted(imports)


def _signature_end(tokens: list[Token], start_index: int) -> int:
    """Find the end offset of a declaration header, including multiline types."""
    parens = brackets = angles = 0
    last_end = tokens[start_index].end
    for token in tokens[start_index:]:
        if token.kind == "newline":
            if parens == brackets == angles == 0:
                return last_end
            continue
        if token.value == "(":
            parens += 1
        elif token.value == ")":
            parens = max(0, parens - 1)
        elif token.value == "[":
            brackets += 1
        elif token.value == "]":
            brackets = max(0, brackets - 1)
        elif token.value == "<":
            angles += 1
        elif token.value == ">":
            angles = max(0, angles - 1)
        last_end = token.end
    return last_end


def _preceding_comments(lines: list[str], line_number: int) -> list[str]:
    """Collect a contiguous comment block immediately above a declaration."""
    output: list[str] = []
    index = line_number - 2
    saw_comment = False
    while index >= 0:
        stripped = lines[index].strip()
        if not stripped and saw_comment:
            index -= 1
            continue
        if stripped.startswith("#") and not stripped.startswith("#import"):
            value = stripped[1:].strip()
            if value and not all(character in "=#-_* " for character in value):
                output.append(value)
            saw_comment = True
            index -= 1
            continue
        break
    return list(reversed(output))


def declarations(source: str, module: str, source_path: str) -> list[dict]:
    """Parse top-level package declarations from one `.vitl` source file."""
    lines = source.splitlines()
    tokens = tokenize(source)
    starts: list[tuple[int, int, str, bool, str]] = []

    for index, token in enumerate(tokens):
        if token.kind != "identifier" or token.column != 0:
            continue
        kind = token.value
        external = False
        keyword_index = index
        if kind == "extern":
            following = index + 1
            if following < len(tokens) and tokens[following].kind != "newline" and tokens[following].value == "proc":
                kind = "proc"
                external = True
                keyword_index = following
            else:
                continue
        elif kind not in DECLARATION_KINDS:
            continue

        name_index = keyword_index + 1
        while name_index < len(tokens) and tokens[name_index].kind == "newline":
            name_index += 1
        if name_index >= len(tokens) or tokens[name_index].kind != "identifier":
            continue
        name = tokens[name_index].value
        starts.append((index, token.line, kind, external, name))

    results: list[dict] = []
    for position, (token_index, line_number, kind, external, name) in enumerate(starts):
        token = tokens[token_index]
        next_line = starts[position + 1][1] if position + 1 < len(starts) else len(lines) + 1
        start_offset = token.start
        header_end = _signature_end(tokens, token_index)
        signature = source[start_offset:header_end].strip()
        # The exact declaration is documented separately; keep this region to
        # the source lines that follow its header and precede the next one.
        body = lines[line_number:next_line - 1]
        fields: list[str] = []
        if kind == "struct":
            for value in body:
                if value[:1].isspace() and value.strip() and not value.lstrip().startswith("#"):
                    fields.append(value.strip().rstrip(","))

        results.append({
            "module": module,
            "source": source_path,
            "name": name,
            "kind": kind,
            "extern": external,
            "line": line_number,
            "end": next_line - 1,
            "signature": signature,
            "fields": fields,
            "body": body,
            "comments": _preceding_comments(lines, line_number),
        })
    return results


def source_inventory(path: Path, package_root: Path) -> tuple[list[dict], list[str]]:
    source = path.read_text(encoding="utf-8")
    module = path.relative_to(package_root).with_suffix("").as_posix().replace("/", "::")
    relative = path.relative_to(package_root).as_posix()
    symbols = declarations(source, module, relative)
    return symbols, source_imports(source)
