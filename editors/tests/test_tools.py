# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Regressions for Vitte editor helpers against the current grammar and CLI."""
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from editors.cli import sources
from editors.semantic_tokens.engine import Analysis, KEYWORDS, TYPES, lex, format_source, offset_at, position_at, utf16
from editors.semantic_tokens.diagnostics import compiler_diagnostics
from editors.semantic_tokens.server import Server
from editors.snippets.engine import load_catalog, expand, generate


class LanguageTools(unittest.TestCase):
    def test_keywords_match_language_source(self):
        expected = set((ROOT / 'syntax/keywords.txt').read_text().split())
        self.assertEqual(KEYWORDS, expected)
        from editors.sync_grammar import canonical_tokens
        self.assertEqual(TYPES, set(canonical_tokens()[1]))

    def test_all_editor_keyword_lists_match_source(self):
        expected = (ROOT / 'syntax/keywords.txt').read_text().split()
        geany = next(line.split('=', 1)[1].split() for line in (ROOT / 'editors/geany/filetypes.vitte.conf').read_text().splitlines() if line.startswith('primary='))
        vim_lines = (ROOT / 'editors/vim/syntax/vitte.vim').read_text().splitlines()
        vim = vim_lines[vim_lines.index('syn keyword vitteKeyword') + 1].strip().lstrip('\\').split()
        emacs_source = (ROOT / 'editors/emacs/vitte-mode.el').read_text().split('(defconst vitte-keywords', 1)[1].split('\n(defconst vitte-types', 1)[0]
        emacs = __import__('re').findall(r'"([^"]+)"', emacs_source)
        nano_source = (ROOT / 'editors/nano/vitte.nanorc').read_text()
        nano = __import__('re').search(r'color brightcyan "\\<\(([^)]*)\)\\>"', nano_source).group(1).split('|')
        for name, actual in [('Geany', geany), ('Vim', vim), ('Emacs', emacs), ('Nano', nano)]:
            with self.subTest(editor=name): self.assertEqual(actual, expected)

    def test_tree_sitter_declares_vitte_extensions(self):
        metadata = json.loads((ROOT / 'editors/tree-sitter/tree-sitter.json').read_text())
        grammar = metadata['grammars'][0]
        self.assertEqual(grammar['name'], 'vitte')
        self.assertEqual(grammar['file-types'], ['vit', 'vitl'])
        self.assertEqual(grammar['highlights'], 'queries/highlights.scm')
        package = json.loads((ROOT / 'editors/tree-sitter/package.json').read_text())
        self.assertIn('tree-sitter.json', package['files'])
        self.assertEqual(package['tree-sitter'][0]['file-types'], ['vit', 'vitl'])

    def test_lexer_uses_vitte_comments_literals_and_numbers(self):
        source = '# comment\n#import <io>\nproc main()\n    mut n = 1.25e2\n    const binary = 0b101\n    const octal = 0o77\n    const hexadecimal = 0xFa\n    const exponent = 1e2\n    println("# not a comment")\n'
        tokens = lex(source)
        self.assertIn(('comment', '# comment'), [(t.kind, t.text) for t in tokens])
        self.assertIn(('keyword', '#import'), [(t.kind, t.text) for t in tokens])
        self.assertIn(('number', '1.25e2'), [(t.kind, t.text) for t in tokens])
        for number in ('0b101', '0o77', '0xFa', '1e2'):
            self.assertIn(('number', number), [(t.kind, t.text) for t in tokens])
        self.assertFalse(any(t.kind == 'comment' and t.text.startswith('# not') for t in tokens))
        self.assertEqual([(t.kind, t.text) for t in lex('1e2')], [('number', '1e2')])
        self.assertEqual([t.text for t in lex('"// not a comment"')], ['"// not a comment"'])

    def test_format_expands_only_leading_tabs(self):
        source = 'proc main()\n\tmut value = "[text]"  \n\t# comment\n'
        formatted = format_source(source)
        self.assertEqual(formatted, 'proc main()\n    mut value = "[text]"  \n    # comment\n')
        self.assertEqual(formatted, format_source(formatted))
        self.assertEqual([t.text for t in lex(source)], [t.text for t in lex(formatted)])

    def test_utf16_positions(self):
        source = 'a😀é\n第二行'
        for offset in range(len(source) + 1):
            self.assertEqual(offset_at(source, position_at(source, offset)), offset)
        self.assertEqual(utf16('😀'), 2)
        self.assertEqual(position_at(source, 2), {'line': 0, 'character': 3})

    def test_indentation_scopes_parameters_and_shadowing(self):
        source = ('proc calculate(input: i32) -> i32\n'
                  '    mut value = input\n'
                  '    if true\n'
                  '        mut value = 2\n'
                  '        value += 1\n'
                  '    value += 3\n'
                  '    return value\n')
        analysis = Analysis(source)
        values = [token for token in analysis.tokens if token.text == 'value']
        self.assertEqual(len(values), 5)
        self.assertIs(analysis.resolve(values[2], analysis.symbols), values[1])
        self.assertIs(analysis.resolve(values[3], analysis.symbols), values[0])
        input_tokens = [token for token in analysis.tokens if token.text == 'input']
        self.assertEqual(input_tokens[0].kind, 'parameter')
        self.assertIs(analysis.resolve(input_tokens[1], analysis.symbols), input_tokens[0])
        self.assertEqual(len(analysis.semantic_tokens()) % 5, 0)

    def test_struct_fields_and_imports_are_indexed(self):
        analysis = Analysis('#import <core>\nstruct Pair\n    first: i32\n    second: i32\n')
        self.assertIn('#import', [token.text for token in analysis.tokens])
        self.assertEqual([item.text for item in analysis.symbols], ['Pair', 'first', 'second'])
        self.assertEqual([item.kind for item in analysis.symbols], ['type', 'property', 'property'])

    def test_comments_and_strings_do_not_create_symbols(self):
        analysis = Analysis('# proc fake()\nproc real()\n    const text = "mut fake = 2"\n')
        self.assertEqual([token.text for token in analysis.symbols], ['real', 'text'])

    def test_snippets_are_valid_shape_and_regenerated(self):
        self.assertFalse(generate(ROOT / 'editors', check=True))
        catalog = load_catalog()
        self.assertGreaterEqual(len(catalog), 15)
        all_keywords = ' '.join((ROOT / 'syntax/keywords.txt').read_text().split())
        for entry in catalog:
            body = expand(entry['body'])
            self.assertNotIn('{', body)
            self.assertNotIn('}', body)
            self.assertNotIn(';', body)
            self.assertNotIn('//', body)
            self.assertNotIn('/*', body)
        self.assertIn('if', all_keywords)
        self.assertEqual(expand('${1:name}($1)$0', {'1': 'hello'}), 'hello(hello)')

    def test_editor_cli_exposes_only_real_compiler_commands(self):
        result = subprocess.run([sys.executable, str(ROOT / 'editors/vitte-editor'), '--help'], capture_output=True, text=True, check=True)
        for command in ['check', 'build', 'run', 'emit-ir']:
            self.assertIn(command, result.stdout)
        for command in ['lex', 'parse', 'ast', 'test']:
            self.assertNotIn(command, result.stdout)

    def test_source_discovery_uses_vitte_extensions_only(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name in ['a.vit', 'b.vitl', 'old.vitte', 'notes.txt']:
                (root / name).touch()
            self.assertEqual([path.name for path in sources(root)], ['a.vit', 'b.vitl'])

    def test_lsp_semantic_delta_navigation_and_completion(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory, 'main.vit')
            uri = path.as_uri()
            server = Server(writer=io.BytesIO())
            try:
                caps = server.dispatch('initialize', {'rootUri': Path(directory).as_uri(), 'initializationOptions': {'diagnostics': False}, 'capabilities': {'textDocument': {'completion': {'completionItem': {'snippetSupport': True}}}}})
                self.assertEqual(caps['capabilities']['positionEncoding'], 'utf-16')
                source = 'proc main()\n    mut value = "😀"\n    println("ok")\n'
                server.dispatch('textDocument/didOpen', {'textDocument': {'uri': uri, 'text': source, 'version': 1}})
                params = {'textDocument': {'uri': uri}}
                first = server.dispatch('textDocument/semanticTokens/full', params)
                same = server.dispatch('textDocument/semanticTokens/full/delta', dict(params, previousResultId=first['resultId']))
                self.assertEqual(same['edits'], [])
                reference_pos = position_at(source, source.index('value', source.index('mut')))
                definition = server.dispatch('textDocument/definition', dict(params, position=reference_pos))
                self.assertEqual(definition['range']['start'], position_at(source, source.index('value')))
                completions = server.dispatch('textDocument/completion', dict(params, position=reference_pos))
                self.assertTrue(any(item.get('insertTextFormat') == 2 for item in completions['items']))
                start = source.index('😀')
                server.dispatch('textDocument/didChange', {'textDocument': {'uri': uri, 'version': 2}, 'contentChanges': [{'range': {'start': position_at(source, start), 'end': position_at(source, start + 1)}, 'text': 'é'}]})
                self.assertEqual(server.documents[uri]['text'], source.replace('😀', 'é'))
                delta = server.dispatch('textDocument/semanticTokens/full/delta', dict(params, previousResultId=first['resultId']))
                self.assertTrue(delta['edits'])
                server.dispatch('textDocument/didClose', params)
                self.assertNotIn(uri, server.documents)
            finally:
                server.pool.shutdown(wait=True)

    def test_signature_help_for_procedure(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory, 'main.vit')
            uri = path.as_uri()
            server = Server(writer=io.BytesIO())
            try:
                source = 'proc sum(left: i32, right: i32) -> i32\n    return left\nproc main()\n    sum(1, 2)\n'
                server.dispatch('initialize', {'rootUri': Path(directory).as_uri()})
                server.dispatch('textDocument/didOpen', {'textDocument': {'uri': uri, 'text': source, 'version': 1}})
                position = position_at(source, source.index('2)') + 1)
                result = server.dispatch('textDocument/signatureHelp', {'textDocument': {'uri': uri}, 'position': position})
                self.assertEqual(result['activeParameter'], 1)
                self.assertEqual(len(result['signatures'][0]['parameters']), 2)
                label = result['signatures'][0]['label']
                first = result['signatures'][0]['parameters'][0]['label']
                self.assertEqual(label[slice(*first)], 'left: i32')
            finally:
                server.pool.shutdown(wait=True)

    def test_stdio_protocol(self):
        messages = [
            {'jsonrpc': '2.0', 'id': 1, 'method': 'initialize', 'params': {'initializationOptions': {'diagnostics': False}}},
            {'jsonrpc': '2.0', 'id': 2, 'method': 'shutdown'},
            {'jsonrpc': '2.0', 'method': 'exit'},
        ]
        payload = b''
        for item in messages:
            raw = json.dumps(item).encode()
            payload += f'Content-Length: {len(raw)}\r\n\r\n'.encode() + raw
        result = subprocess.run([sys.executable, str(ROOT / 'editors/vitte-editor'), 'lsp', '--stdio'], input=payload, capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)
        reader = Server(reader=io.BytesIO(result.stdout), writer=io.BytesIO())
        try:
            self.assertEqual(reader.read()['id'], 1)
            self.assertEqual(reader.read(), {'jsonrpc': '2.0', 'id': 2, 'result': None})
            self.assertIsNone(reader.read())
        finally:
            reader.pool.shutdown(wait=True)

    def test_compiler_diagnostics_for_unsaved_buffer(self):
        compiler = ROOT / '.bin/vitte'
        if not compiler.is_file(): self.skipTest('Repository Vitte driver unavailable')
        with tempfile.TemporaryDirectory(prefix='vitte diagnostic ') as directory:
            path = Path(directory, 'unsaved file.vit')
            path.write_text('proc main()\n    return\n')
            source = 'proc main()\n    missing_value\n'
            diagnostics = compiler_diagnostics(source, path, str(compiler))
            self.assertTrue(diagnostics)
            self.assertEqual(diagnostics[0]['severity'], 1)
            self.assertIn('missing_value', diagnostics[0]['message'])
            self.assertEqual(path.read_text(), 'proc main()\n    return\n')
            self.assertEqual(list(Path(directory).glob('.vitte-editor-*')), [])
            self.assertEqual(compiler_diagnostics(path.read_text(), path, str(compiler)), [])


if __name__ == '__main__':
    unittest.main(verbosity=2)
