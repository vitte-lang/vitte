#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Regenerate editor token tables from syntax/grammar.ebnf and keywords.txt."""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GRAMMAR = ROOT / "syntax/grammar.ebnf"
KEYWORD_FILE = ROOT / "syntax/keywords.txt"
NUMBER_REGEX = r"(?<![A-Za-z0-9_])(?:0[bB][01]+|0[oO][0-7]+|0[xX][0-9A-Fa-f]+|[0-9]+\.[0-9]+(?:[eE][+-]?[0-9]+)?|[0-9]+(?:[eE][+-]?[0-9]+)?)(?![A-Za-z0-9_])"


def canonical_tokens():
    keywords = [line.strip() for line in KEYWORD_FILE.read_text(encoding="utf-8").splitlines()
                if line.strip() and not line.lstrip().startswith("#")]
    text = GRAMMAR.read_text(encoding="utf-8")
    match = re.search(r"(?ms)^primitive_type\s*::=(.*?);", text)
    if not match:
        raise ValueError("primitive_type production is missing from syntax/grammar.ebnf")
    types = re.findall(r'"([^"\n]+)"', match.group(1))
    operators = set()
    for production in ("assignment_operator", "comparison_expression", "additive_expression",
                       "multiplicative_expression", "unary_expression"):
        rule = re.search(rf"(?ms)^{production}\s*::=(.*?);", text)
        if not rule:
            raise ValueError(f"{production} production is missing from syntax/grammar.ebnf")
        operators.update(re.findall(r'"([^"\n]+)"', rule.group(1)))
    return keywords, types, sorted(operators, key=lambda value: (-len(value), value))


def word_pattern(words):
    return r"\b(?:" + "|".join(re.escape(word) for word in sorted(words, key=lambda value: (-len(value), value)) if word != "_") + r")\b|(?<!\w)_(?!\w)"


def textmate(keywords, types, operators):
    keyword_words = [word for word in keywords if word not in {"true", "false", "null"}]
    symbol_operators = [word for word in operators if re.fullmatch(r"[^A-Za-z_]+", word)]
    patterns = [
        {"name": "keyword.directive.import.vitte", "match": r"^\s*(#import)\s*(<)([^<>\r\n]*)(>)", "captures": {
            "1": {"name": "keyword.control.import.vitte"}, "2": {"name": "punctuation.definition.import.begin.vitte"},
            "3": {"name": "string.unquoted.import-path.vitte"}, "4": {"name": "punctuation.definition.import.end.vitte"}}},
        {"name": "comment.line.number-sign.vitte", "match": r"#.*$"},
        {"name": "string.quoted.double.vitte", "begin": '"', "end": '"', "patterns": [
            {"name": "constant.character.escape.vitte", "match": r'\\(?:["\\nrt0])'},
            {"name": "invalid.illegal.escape.vitte", "match": r"\\."}]},
        {"name": "constant.numeric.vitte", "match": NUMBER_REGEX},
        {"name": "constant.language.vitte", "match": r"\b(?:true|false|null)\b"},
        {"name": "storage.type.primitive.vitte", "match": word_pattern(types)},
        {"name": "keyword.other.vitte", "match": word_pattern(keyword_words)},
        {"name": "entity.name.function.vitte", "match": r"\bproc\s+([A-Za-z_][A-Za-z0-9_]*)", "captures": {"1": {"name": "entity.name.function.vitte"}}},
        {"name": "entity.name.type.vitte", "match": r"\bstruct\s+([A-Za-z_][A-Za-z0-9_]*)", "captures": {"1": {"name": "entity.name.type.vitte"}}},
        {"name": "keyword.operator.vitte", "match": "(?:" + "|".join(re.escape(op) for op in symbol_operators) + ")"},
        {"name": "punctuation.vitte", "match": r"[()\[\],:<>]"},
    ]
    return {"$schema": "https://raw.githubusercontent.com/martinring/tmlanguage/master/tmlanguage.json",
            "name": "Vitte", "scopeName": "source.vitte", "fileTypes": ["vit", "vitl"], "patterns": patterns}


def expected_files(keywords, types, operators):
    keyword_text = " ".join(keywords)
    type_text = " ".join(types)
    vim_path = ROOT / "editors/vim/syntax/vitte.vim"
    vim = vim_path.read_text(encoding="utf-8")
    vim = re.sub(r"(?m)^syn keyword vitteKeyword.*(?:\n[ \t]*\\.*)*", "syn keyword vitteKeyword\n      \\ " + keyword_text, vim)
    vim = re.sub(r"(?m)^syn keyword vitteType.*$", "syn keyword vitteType " + type_text, vim)
    vim = re.sub(r'(?m)^syn match vitteNumber ".*"$',
        lambda _: 'syn match vitteNumber "\\<\\%(0[bB][01]\\+\\|0[oO][0-7]\\+\\|0[xX][0-9A-Fa-f]\\+\\|[0-9][0-9]*\\%([eE][+-]\\?[0-9][0-9]*\\)\\?\\)\\>"', vim)

    emacs_path = ROOT / "editors/emacs/vitte-mode.el"
    emacs = emacs_path.read_text(encoding="utf-8")
    emacs = re.sub(r"(?m)^  '\(.*\)\)$", "  '(" + " ".join(json.dumps(word) for word in keywords) + "))", emacs, count=1)
    emacs = re.sub(r"(?m)^\(defconst vitte-types .*\)$", "(defconst vitte-types '(" + " ".join(json.dumps(word) for word in types) + "))", emacs)

    geany_path = ROOT / "editors/geany/filetypes.vitte.conf"
    geany = geany_path.read_text(encoding="utf-8")
    geany = re.sub(r"(?m)^primary=.*$", "primary=" + keyword_text, geany)
    geany = re.sub(r"(?m)^secondary=.*$", "secondary=" + type_text, geany)

    nano_path = ROOT / "editors/nano/vitte.nanorc"
    nano = nano_path.read_text(encoding="utf-8")
    nano = re.sub(r'(?m)^color brightcyan ".*"$', 'color brightcyan "\\<(' + "|".join(re.escape(word) for word in keywords) + ')\\>"', nano)
    nano = re.sub(r'(?m)^color brightblue ".*"$', 'color brightblue "\\<(' + "|".join(re.escape(word) for word in types) + ')\\>"', nano)

    generated = {
        vim_path: vim,
        emacs_path: emacs,
        geany_path: geany,
        nano_path: nano,
        ROOT / "editors/grammar/vitte_highlight_grammar.json": json.dumps({
            "schema_version": "3.0", "sources": ["../../syntax/grammar.ebnf", "../../syntax/keywords.txt"],
            "keywords": keywords, "types": types, "literals": ["true", "false", "null"],
            "comments": {"line": ["#"], "directive": "#import"},
            "operators": operators + [word for word in ("not", "and", "or") if word in keywords],
            "number_regex": NUMBER_REGEX
        }, ensure_ascii=False, indent=2) + "\n",
        ROOT / "vscode/VitteLangVsCode-main/syntaxes/vitte.tmLanguage.json": json.dumps(textmate(keywords, types, operators), ensure_ascii=False, indent=2) + "\n",
    }

    vscode_package = ROOT / "vscode/VitteLangVsCode-main/package.json"
    package = json.loads(vscode_package.read_text(encoding="utf-8"))
    package["contributes"]["languages"] = [entry for entry in package["contributes"]["languages"] if entry.get("id") != "vitte"]
    for group in ("grammars", "snippets"):
        package["contributes"][group] = [entry for entry in package["contributes"][group] if entry.get("language") != "vitte"]
    generated[vscode_package] = json.dumps(package, ensure_ascii=False, indent=2) + "\n"
    return generated


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="fail instead of writing when generated editor data is stale")
    args = parser.parse_args()
    keywords, types, operators = canonical_tokens()
    stale = []
    for path, content in expected_files(keywords, types, operators).items():
        if not path.exists() or path.read_text(encoding="utf-8") != content:
            stale.append(path)
            if not args.check:
                path.write_text(content, encoding="utf-8", newline="\n")
    if stale and args.check:
        for path in stale:
            print(f"stale editor grammar output: {path.relative_to(ROOT)}")
        return 1
    print(f"Synchronized {len(keywords)} reserved words, {len(types)} primitive types, and {len(operators)} symbolic operators from syntax/.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
