# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Vitte-aware lexical helpers, scope index, highlighting and safe formatting."""
from dataclasses import dataclass
from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parents[2]
GRAMMAR = json.loads((Path(__file__).resolve().parents[1] / 'grammar/vitte_highlight_grammar.json').read_text())
KEYWORDS = set(GRAMMAR['keywords'])
TYPES = set(GRAMMAR['types'])
LITERALS = set(GRAMMAR['literals'])
TOKEN_TYPES = ['namespace', 'type', 'class', 'enum', 'interface', 'parameter', 'variable', 'property', 'enumMember', 'function', 'macro', 'keyword', 'modifier', 'comment', 'string', 'number', 'operator']
TOKEN_MODIFIERS = ['declaration', 'readonly', 'static', 'async', 'defaultLibrary']
SYMBOL_KINDS = {'namespace': 3, 'class': 5, 'enum': 10, 'interface': 11, 'type': 26, 'function': 12, 'macro': 12, 'variable': 13, 'parameter': 13, 'property': 7, 'enumMember': 22}
NUMBER = re.compile(r'(?:0[bB][01]+|0[oO][0-7]+|0[xX][0-9A-Fa-f]+|[0-9]+\.[0-9]+(?:[eE][+-]?[0-9]+)?|[0-9]+(?:[eE][+-]?[0-9]+)?)')
IDENTIFIER = re.compile(r'[A-Za-z_][A-Za-z0-9_]*')
OPERATORS = tuple(sorted(GRAMMAR['operators'], key=len, reverse=True))
BLOCK_HEADERS = {'proc', 'struct', 'if', 'elif', 'else', 'while', 'for'}


def utf16(text):
    return len(text.encode('utf-16-le')) // 2


def offset_at(text, position):
    lines = text.splitlines(keepends=True)
    line = position['line']
    if line >= len(lines): return len(text)
    start = sum(map(len, lines[:line]))
    target = position['character']
    count = 0
    for index, char in enumerate(lines[line]):
        if count >= target: return start + index
        count += utf16(char)
    return start + len(lines[line])


def position_at(text, offset):
    prefix = text[:offset]
    return {'line': prefix.count('\n'), 'character': utf16(prefix.rsplit('\n', 1)[-1])}


@dataclass
class Token:
    text: str
    start: int
    end: int
    kind: str
    declaration: bool = False
    scope: tuple = ()

    def range(self, source):
        return {'start': position_at(source, self.start), 'end': position_at(source, self.end)}


def _line_start(source, index):
    return source.rfind('\n', 0, index) + 1


def lex(source):
    """Tokenize the lexical forms in syntax/grammar.ebnf without parsing syntax."""
    tokens = []
    index = 0
    while index < len(source):
        c = source[index]
        if c in ' \t\r\n':
            index += 1
            continue
        start = index
        if c == '#':
            line_start = _line_start(source, index)
            at_line_start = not source[line_start:index].strip(' \t')
            match = IDENTIFIER.match(source, index + 1)
            if at_line_start and source.startswith('#import', index) and (index + 7 == len(source) or not (source[index + 7].isalnum() or source[index + 7] == '_')):
                index += 7
                kind = 'keyword'
            else:
                end = source.find('\n', index)
                index = len(source) if end < 0 else end
                kind = 'comment'
        elif c == '"':
            index += 1
            while index < len(source):
                if source[index] == '\\':
                    # Consume the escaped character as a pair; the compiler reports bad escapes.
                    index = min(len(source), index + 2)
                elif source[index] == '"':
                    index += 1
                    break
                elif source[index] in '\r\n':
                    break
                else:
                    index += 1
            kind = 'string'
        elif c.isdigit() and (match := NUMBER.match(source, index)):
            index = match.end()
            kind = 'number'
        elif match := IDENTIFIER.match(source, index):
            index = match.end()
            word = match.group()
            kind = 'type' if word in TYPES else 'keyword' if word in KEYWORDS else 'variable'
            if word in LITERALS: kind = 'keyword'
        else:
            operator = next((item for item in OPERATORS if source.startswith(item, index)), None)
            if operator:
                index += len(operator)
                kind = 'operator' if operator not in {'(', ')', '[', ']', ',', ':', '<', '>'} else 'operator'
            else:
                index += 1
                kind = 'operator'
        tokens.append(Token(source[start:index], start, index, kind))
    return tokens


class Analysis:
    """A lightweight editor index over the compiler's indentation-based syntax."""
    def __init__(self, source):
        self.source = source
        self.tokens = lex(source)
        lines = source.splitlines(keepends=True)
        by_line = {}
        for token in self.tokens:
            by_line.setdefault(position_at(source, token.start)['line'], []).append(token)

        scopes = []  # (child indentation, block opener offset)
        pending = None
        self.lines = []
        for line_no, raw in enumerate(lines):
            current = by_line.get(line_no, [])
            if not current or all(token.kind == 'comment' for token in current):
                continue
            prefix = raw[:len(raw) - len(raw.lstrip(' \t'))]
            indent = 0
            for char in prefix:
                indent = ((indent // 4) + 1) * 4 if char == '\t' else indent + 1
            if pending is not None:
                parent_indent, opener = pending
                if indent > parent_indent:
                    scopes.append((indent, opener))
                pending = None
            while scopes and indent < scopes[-1][0]:
                scopes.pop()
            scope = tuple(opener for _, opener in scopes)
            for token in current: token.scope = scope
            first = current[0]
            words = [token.text for token in current if token.kind != 'comment']
            self.lines.append((line_no, indent, current, words))
            if first.text in BLOCK_HEADERS:
                pending = (indent, first.start)

        declarations = []
        declaration_tokens = set()
        procedure_tokens = set()
        struct_scope_markers = set()
        for _, _, current, words in self.lines:
            code = [token for token in current if token.kind != 'comment']
            if not code: continue
            i = 0
            while i < len(code):
                word = code[i].text
                if word == 'extern' and i + 2 < len(code) and code[i + 1].text == 'proc':
                    target = code[i + 2]
                    self._declare(target, 'function', declarations, declaration_tokens)
                    procedure_tokens.add(target.start)
                    i += 2
                elif word == 'proc' and i + 1 < len(code):
                    target = code[i + 1]
                    if target.kind == 'variable':
                        self._declare(target, 'function', declarations, declaration_tokens)
                        procedure_tokens.add(target.start)
                elif word == 'struct' and i + 1 < len(code):
                    target = code[i + 1]
                    if target.kind == 'variable':
                        self._declare(target, 'type', declarations, declaration_tokens)
                        struct_scope_markers.add(code[i].start)
                        if i + 3 < len(code) and code[i + 2].text == '<' and code[i + 3].kind == 'variable':
                            generic = code[i + 3]
                            generic.scope = target.scope + (code[i].start,)
                            self._declare(generic, 'type', declarations, declaration_tokens)
                elif word in {'mut', 'const'} and i + 1 < len(code):
                    target = code[i + 1]
                    if target.kind == 'variable': self._declare(target, 'variable', declarations, declaration_tokens)
                elif word == 'for' and i + 1 < len(code):
                    target = code[i + 1]
                    if target.kind == 'variable': self._declare(target, 'variable', declarations, declaration_tokens)
                i += 1

        # Parameter and struct-field names have a colon in their grammar production.
        for _, _, current, _ in self.lines:
            code = [token for token in current if token.kind != 'comment']
            if not code: continue
            proc_line = any(token.text == 'proc' for token in code)
            in_proc_params = False
            depth = 0
            for i, token in enumerate(code):
                if proc_line and token.text == '(' and not in_proc_params:
                    in_proc_params = True
                    depth = 1
                    continue
                if in_proc_params:
                    if token.text == '(':
                        depth += 1
                    elif token.text == ')':
                        depth -= 1
                        if depth == 0: in_proc_params = False
                    elif token.kind == 'variable' and i + 1 < len(code) and code[i + 1].text == ':' and (i == 0 or code[i - 1].text in {'(', ','}):
                        self._declare(token, 'parameter', declarations, declaration_tokens)
                elif token.kind == 'variable' and i + 1 < len(code) and code[i + 1].text == ':' and token.scope:
                    # Only structure bodies declare fields; ordinary typed declarations follow mut/const.
                    owner = token.scope[-1]
                    if owner in struct_scope_markers:
                        self._declare(token, 'property', declarations, declaration_tokens)

        code_tokens = [token for token in self.tokens if token.kind != 'comment']
        for index, token in enumerate(code_tokens):
            if token.start in declaration_tokens or token.kind != 'variable': continue
            nxt = code_tokens[index + 1].text if index + 1 < len(code_tokens) else ''
            if nxt == '(':
                token.kind = 'function'
            else:
                declaration = self.resolve(token, declarations)
                if declaration: token.kind = declaration.kind

        self.symbols = declarations

    @staticmethod
    def _declare(token, kind, declarations, declaration_tokens):
        token.kind = kind
        token.declaration = True
        declarations.append(token)
        declaration_tokens.add(token.start)

    def token_at(self, position):
        offset = offset_at(self.source, position)
        return next((token for token in self.tokens if token.start <= offset < token.end), None)

    def scope_at(self, offset):
        token = next((item for item in self.tokens if item.start <= offset < item.end), None)
        if token is None:
            token = next((item for item in reversed(self.tokens) if item.start < offset and item.kind != 'comment'), None)
        return token.scope if token else ()

    def resolve(self, token, declarations=None):
        if declarations is None: declarations = self.symbols
        candidates = [item for item in declarations if item.text == token.text and token.scope[:len(item.scope)] == item.scope and (item.start <= token.start or item.kind in {'function', 'type', 'class', 'enum', 'interface', 'namespace'})]
        return max(candidates, key=lambda item: (len(item.scope), item.start), default=None)

    def semantic_tokens(self):
        data = []
        previous_line = previous_column = 0
        for token in self.tokens:
            position = position_at(self.source, token.start)
            value = token.text
            if not value: continue
            line, column = position['line'], position['character']
            modifiers = int(token.declaration)
            if token.text in TYPES: modifiers |= 1 << 4
            data.extend([line - previous_line, column - previous_column if line == previous_line else column, utf16(value), TOKEN_TYPES.index(token.kind), modifiers])
            previous_line, previous_column = line, column
        return data

    def document_symbols(self):
        return [{'name': t.text, 'kind': SYMBOL_KINDS[t.kind], 'range': t.range(self.source), 'selectionRange': t.range(self.source)} for t in self.symbols]


def format_source(source, width=4):
    """Expand tabs in indentation using Vitte's four-space convention only."""
    output = []
    for line in source.splitlines(keepends=True):
        count = 0
        index = 0
        while index < len(line) and line[index] in ' \t':
            if line[index] == '\t': count = ((count // width) + 1) * width
            else: count += 1
            index += 1
        output.append(' ' * count + line[index:])
    return ''.join(output)
