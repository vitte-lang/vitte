#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Black-box protocol checks for the native Vitte language server."""

from __future__ import annotations

import json
import os
import select
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path


class Client:
    def __init__(self, server: str, compiler: str, package_path: str,
                 server_args: list[str] | None = None) -> None:
        environment = dict(os.environ)
        environment.update({"VITTEC": compiler, "VITTE_PATH": package_path, "VITTEC_COLOR": "never"})
        self.process = subprocess.Popen(
            [server, *(server_args if server_args is not None else ["--stdio"])], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, env=environment,
        )

    def send(self, message: dict, fragment: bool = False) -> None:
        assert self.process.stdin is not None
        body = json.dumps(message, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        self.send_bytes(body, fragment)

    def send_bytes(self, body: bytes, fragment: bool = False) -> None:
        assert self.process.stdin is not None
        frame = f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body
        if fragment:
            for byte in (frame[:5], frame[5:19], frame[19:24], frame[24:]):
                self.process.stdin.write(byte)
                self.process.stdin.flush()
        else:
            self.process.stdin.write(frame)
            self.process.stdin.flush()

    def receive(self, timeout: float = 6.0) -> dict:
        assert self.process.stdout is not None
        deadline = time.monotonic() + timeout

        def exact(length: int) -> bytes:
            result = bytearray()
            while len(result) < length:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise TimeoutError("timed out waiting for an LSP frame")
                ready, _, _ = select.select([self.process.stdout], [], [], remaining)
                if not ready:
                    raise TimeoutError("timed out waiting for an LSP frame")
                chunk = os.read(self.process.stdout.fileno(), length - len(result))
                if not chunk:
                    raise EOFError(self.stderr_text())
                result.extend(chunk)
            return bytes(result)

        header = bytearray()
        while not header.endswith(b"\r\n\r\n"):
            if len(header) > 8192:
                raise AssertionError("oversized response header")
            header.extend(exact(1))
        lengths = [line.split(b":", 1)[1].strip() for line in header.split(b"\r\n")
                   if line.lower().startswith(b"content-length:")]
        assert len(lengths) == 1, header
        body = exact(int(lengths[0]))
        try:
            return json.loads(body.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as error:
            raise AssertionError(f"invalid JSON-RPC response: {body!r}") from error

    def no_message(self, timeout: float = 0.15) -> None:
        assert self.process.stdout is not None
        ready, _, _ = select.select([self.process.stdout], [], [], timeout)
        assert not ready, "unexpected server message"

    def stderr_text(self) -> str:
        if self.process.stderr is None:
            return ""
        return self.process.stderr.read().decode("utf-8", errors="replace")

    def close(self) -> int:
        if self.process.stdin and not self.process.stdin.closed:
            self.process.stdin.close()
        return self.process.wait(timeout=6)


def expect(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def elisp_string(value: str) -> str:
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def emacs_client_smoke(server: str, compiler: str, package_path: str) -> None:
    emacs = shutil.which("emacs")
    if not emacs:
        print("SKIP: Emacs/Eglot client smoke test (Emacs is not installed)")
        return
    probe = subprocess.run(
        [emacs, "--batch", "-Q", "--eval", "(progn (require 'eglot) (princ \"available\"))"],
        capture_output=True, text=True, timeout=10, check=False,
    )
    if probe.returncode:
        print("SKIP: Emacs/Eglot client smoke test (Eglot is unavailable)")
        return
    with tempfile.TemporaryDirectory(prefix="vitte-eglot-") as temporary:
        Path(temporary, ".git").mkdir()
        source = Path(temporary, "sample.vit")
        source.write_text('proc main()\n    const missing = not_known\n', encoding="utf-8")
        expression = (
            "(progn (require 'eglot) (require 'flymake) "
            "(define-derived-mode vitte-lsp-test-mode prog-mode \"Vitte-LSP-Test\") "
            f"(setq eglot-server-programs '((vitte-lsp-test-mode . ({elisp_string(server)} \"--stdio\")))) "
            f"(find-file {elisp_string(str(source))}) (vitte-lsp-test-mode) "
            "(apply #'eglot (eglot--guess-contact)) "
            "(let ((limit (+ (float-time) 5))) "
            "(while (and (null (flymake-diagnostics)) (< (float-time) limit)) "
            "(accept-process-output nil 0.05))) "
            "(let ((items (flymake-diagnostics))) "
            "(unless items (error \"Eglot received no compiler diagnostics\")) "
            "(unless (string-match-p \"E0501\" (flymake-diagnostic-text (car items))) "
            "(error \"Unexpected Flymake diagnostic: %S\" (flymake-diagnostic-text (car items)))) "
            "(princ (format \"Eglot/Flymake received: %s\\n\" (flymake-diagnostic-text (car items))))) "
            "(eglot-shutdown (eglot-current-server)) (kill-buffer (current-buffer)))"
        )
        environment = dict(os.environ, VITTEC=compiler, VITTE_PATH=package_path)
        result = subprocess.run(
            [emacs, "--batch", "-Q", "--eval", expression],
            capture_output=True, text=True, env=environment, timeout=15, check=False,
        )
        expect(result.returncode == 0 and "E0501" in result.stdout,
               f"Emacs/Eglot did not receive compiler diagnostics: {result.stdout}\n{result.stderr}")


def position_encoding_smoke(server: str, compiler: str, package_path: str,
                            encoding: str) -> None:
    with tempfile.TemporaryDirectory(prefix="vitte-lsp-encoding-") as temporary:
        client = Client(server, compiler, package_path)
        client.send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
            "rootUri": Path(temporary).as_uri(),
            "capabilities": {"general": {"positionEncodings": [encoding]}},
        }})
        initialized = client.receive()
        expect(initialized["result"]["capabilities"]["positionEncoding"] == encoding,
               f"{encoding} position encoding was not negotiated")
        source = 'proc main()\n    const label = "😀" + missing_symbol\n'
        uri = (Path(temporary) / "utf-symbol.vitl").as_uri()
        client.send({"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
            "textDocument": {"uri": uri, "languageId": "vitte", "version": 1, "text": source},
        }})
        diagnostic = next(item for item in client.receive()["params"]["diagnostics"]
                          if item.get("code") == "E0501")
        prefix = source.splitlines()[1][:source.splitlines()[1].index("missing_symbol")]
        if encoding == "utf-8": expected = len(prefix.encode("utf-8"))
        elif encoding == "utf-32": expected = len(prefix)
        else: expected = len(prefix.encode("utf-16-le")) // 2
        expect(diagnostic["range"]["start"]["character"] == expected,
               f"{encoding} location mismatch: expected {expected}, got {diagnostic['range']['start']}")
        client.send({"jsonrpc": "2.0", "id": 2, "method": "shutdown", "params": None})
        client.receive()
        client.send({"jsonrpc": "2.0", "method": "exit"})
        expect(client.close() == 0, f"{encoding} session did not exit cleanly")


def package_import_smoke(server: str, compiler: str, package_path: str) -> None:
    with tempfile.TemporaryDirectory(prefix="vitte-lsp-package-") as temporary:
        root = Path(temporary)
        package = root / ".vitte/packages/demo"
        package.mkdir(parents=True)
        (package / "answer.vitl").write_text(
            "proc answer() -> i32\n    return 42\n", encoding="utf-8",
        )
        source = '#import <demo/answer>\nproc main()\n    const value = answer()\n'
        client = Client(server, compiler, package_path)
        client.send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
            "rootUri": root.as_uri(), "capabilities": {},
        }})
        client.receive()
        client.send({"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
            "textDocument": {"uri": (root / "main.vit").as_uri(), "languageId": "vitte", "version": 1, "text": source},
        }})
        diagnostics = client.receive()["params"]["diagnostics"]
        expect(not diagnostics, f"workspace package import produced diagnostics: {diagnostics}")
        client.send({"jsonrpc": "2.0", "id": 2, "method": "vitte/statistics", "params": None})
        before = client.receive().get("result", {})
        client.send({"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
            "textDocument": {"uri": (root / "main.vit").as_uri(), "version": 2},
            "contentChanges": [{"text": source + "# trailing comment\n"}],
        }})
        expect(client.receive().get("params", {}).get("diagnostics") == [],
               "trailing comment changed package import diagnostics")
        client.send({"jsonrpc": "2.0", "id": 3, "method": "vitte/statistics", "params": None})
        after = client.receive().get("result", {})
        expect(after.get("analysisRuns") == before.get("analysisRuns", 0) + 1
               and after.get("semanticReuse", {}).get("total") == 0,
               f"imported document skipped dependency-aware analysis: {before} {after}")
        client.send({"jsonrpc": "2.0", "id": 4, "method": "shutdown", "params": None})
        client.receive()
        client.send({"jsonrpc": "2.0", "method": "exit"})
        expect(client.close() == 0, "package import session did not exit cleanly")


def hover_smoke(server: str, compiler: str, package_path: str) -> None:
    with tempfile.TemporaryDirectory(prefix="vitte-lsp-hover-") as temporary:
        client = Client(server, compiler, package_path)
        root = Path(temporary)
        uri = (root / "hover.vit").as_uri()
        client.send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
            "rootUri": root.as_uri(), "capabilities": {},
        }})
        client.receive()
        client.send({"jsonrpc": "2.0", "method": "initialized", "params": {}})
        source = "proc main()\n    const answer: i32 = 42\n    println(answer)\n"
        client.send({"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
            "textDocument": {"uri": uri, "languageId": "vitte", "version": 1,
                             "text": source},
        }})
        client.receive()
        client.send({"jsonrpc": "2.0", "id": 2, "method": "textDocument/hover", "params": {
            "textDocument": {"uri": uri}, "position": {"line": 2, "character": 14},
        }})
        hover = client.receive()
        result = hover.get("result")
        expect(hover.get("id") == 2 and isinstance(result, dict),
               f"hover response was not a valid JSON object: {hover}")
        contents = result.get("contents")
        expect(isinstance(contents, dict) and "answer : i32" in contents.get("value", ""),
               f"hover did not return the resolved type: {result}")
        expect(result.get("range", {}).get("start") == {"line": 2, "character": 12},
               f"hover range did not identify the symbol: {result}")
        client.send({"jsonrpc": "2.0", "id": 3, "method": "vitte/statistics", "params": None})
        before = client.receive().get("result", {})
        expect(before.get("schema") == "vitte.server-statistics" and before.get("analysisRuns", 0) > 0,
               f"server statistics did not report the document analysis: {before}")
        client.send({"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
            "textDocument": {"uri": uri, "version": 2},
            "contentChanges": [{"text": source + "# trailing comment\n"}],
        }})
        trailing_diagnostics = client.receive().get("params", {}).get("diagnostics")
        expect(trailing_diagnostics == [],
               f"appending a source comment changed diagnostics: {trailing_diagnostics}")
        client.send({"jsonrpc": "2.0", "id": 4, "method": "vitte/statistics", "params": None})
        after_trivia = client.receive().get("result", {})
        expect(after_trivia.get("analysisRuns") == before.get("analysisRuns"),
               f"trailing trivia reran the compiler pipeline: before={before} after={after_trivia}")
        reuse = after_trivia.get("semanticReuse", {})
        expect(reuse.get("trailingTrivia") == 1,
               f"trailing trivia semantic reuse was not counted: {after_trivia}")
        client.send({"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
            "textDocument": {"uri": uri, "version": 3},
            "contentChanges": [{"text": source}],
        }})
        removed_trivia_diagnostics = client.receive().get("params", {}).get("diagnostics")
        expect(removed_trivia_diagnostics == [],
               f"removing trailing trivia changed diagnostics: {removed_trivia_diagnostics}")
        client.send({"jsonrpc": "2.0", "id": 5, "method": "vitte/statistics", "params": None})
        after_trivia_removal = client.receive().get("result", {})
        expect(after_trivia_removal.get("analysisRuns") == before.get("analysisRuns")
               and after_trivia_removal.get("semanticReuse", {}).get("trailingTrivia") == 2,
               f"removing trailing trivia reran semantic analysis: {after_trivia_removal}")
        request_count = 24
        for request_id in range(6, 6 + request_count):
            client.send({"jsonrpc": "2.0", "id": request_id, "method": "textDocument/hover", "params": {
                "textDocument": {"uri": uri}, "position": {"line": 2, "character": 14},
            }})
            repeated = client.receive()
            expect(repeated.get("id") == request_id and isinstance(repeated.get("result"), dict),
                   f"repeated hover did not use the open document snapshot: {repeated}")
        final_stats_id = 6 + request_count
        client.send({"jsonrpc": "2.0", "id": final_stats_id, "method": "vitte/statistics", "params": None})
        after = client.receive().get("result", {})
        expect(after.get("analysisRuns") == before.get("analysisRuns"),
               f"hover requests reran compiler analysis: before={before} after={after}")
        expect(after.get("semanticRequests", 0) >= before.get("semanticRequests", 0) + request_count,
               f"semantic request counter did not include cached hovers: before={before} after={after}")
        changed_source = source.replace("= 42", "= 43")
        client.send({"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
            "textDocument": {"uri": uri, "version": 4},
            "contentChanges": [{"text": changed_source}],
        }})
        changed_diagnostics = client.receive().get("params", {}).get("diagnostics")
        expect(changed_diagnostics == [],
               f"valid semantic edit produced diagnostics: {changed_diagnostics}")
        client.send({"jsonrpc": "2.0", "id": final_stats_id + 1,
                     "method": "vitte/statistics", "params": None})
        after_code_edit = client.receive().get("result", {})
        expect(after_code_edit.get("analysisRuns") == after.get("analysisRuns", 0) + 1,
               f"semantic code edit did not run a fresh compiler analysis: {after} {after_code_edit}")
        client.send({"jsonrpc": "2.0", "id": final_stats_id + 2, "method": "shutdown", "params": None})
        client.receive()
        client.send({"jsonrpc": "2.0", "method": "exit"})
        expect(client.close() == 0, "hover session did not exit cleanly")


def formatting_smoke(server: str, compiler: str, package_path: str) -> None:
    with tempfile.TemporaryDirectory(prefix="vitte-lsp-format-") as temporary:
        root = Path(temporary)
        uri = (root / "format.vit").as_uri()
        source = "proc main()\n  const value=42\n"
        client = Client(server, compiler, package_path)
        client.send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
            "rootUri": root.as_uri(), "capabilities": {},
        }})
        capabilities = client.receive()["result"]["capabilities"]
        expect(capabilities.get("documentFormattingProvider") is True,
               "native formatter was not advertised")
        client.send({"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
            "textDocument": {"uri": uri, "languageId": "vitte", "version": 1, "text": source},
        }})
        client.receive()  # compiler diagnostics for the intentionally noncanonical indentation
        client.send({"jsonrpc": "2.0", "id": 2, "method": "textDocument/formatting", "params": {
            "textDocument": {"uri": uri}, "options": {"tabSize": 4, "insertSpaces": True},
        }})
        response = client.receive()
        edits = response.get("result")
        expect(response.get("id") == 2 and isinstance(edits, list) and len(edits) == 1,
               f"formatting request returned an invalid TextEdit: {response}")
        edit = edits[0]
        expect(edit["range"]["start"] == {"line": 0, "character": 0}
               and edit["range"]["end"] == {"line": 2, "character": 0},
               f"formatting range did not use the current document end: {edit}")
        formatted = "proc main()\n    const value = 42\n"
        expect(edit["newText"] == formatted, f"unexpected LSP formatting result: {edit['newText']!r}")
        client.send({"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
            "textDocument": {"uri": uri, "version": 2},
            "contentChanges": [{"text": formatted}],
        }})
        expect(client.receive()["params"]["diagnostics"] == [],
               "formatted document did not clear diagnostics")
        client.send({"jsonrpc": "2.0", "id": 3, "method": "shutdown", "params": None})
        client.receive()
        client.send({"jsonrpc": "2.0", "method": "exit"})
        expect(client.close() == 0, "formatting session did not exit cleanly")


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: run.py VITTE_LSP VITTEC", file=sys.stderr)
        return 2
    server = str(Path(sys.argv[1]).resolve())
    compiler = str(Path(sys.argv[2]).resolve())
    package_path = str((Path(__file__).resolve().parents[2] / "package").resolve())
    version = subprocess.run([server, "--version"], check=True, capture_output=True, text=True).stdout.strip()
    expect(version.startswith("vitte-lsp "), f"unexpected version response: {version}")
    with tempfile.TemporaryDirectory(prefix="vitte-lsp-") as temporary:
        document_path = Path(temporary) / "sample.vit"
        uri = document_path.as_uri()
        client = Client(server, compiler, package_path)
        client.send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
            "rootUri": Path(temporary).as_uri(),
            "experimental": {"vitte": {"protocolVersion": 1}},
            "capabilities": {"general": {"positionEncodings": ["utf-16", "utf-8"]}},
        }}, fragment=True)
        initialized = client.receive()
        expect(initialized.get("id") == 1, "initialize response id was not preserved")
        capabilities = initialized["result"]["capabilities"]
        vitte_protocol = initialized["result"]["experimental"]["vitte"]
        expect(vitte_protocol.get("protocolVersion") == 1 and vitte_protocol.get("negotiated") is True,
               "Vitte protocol version was not negotiated")
        expect(capabilities.get("positionEncoding") == "utf-16", "client position encoding was not negotiated")
        expect(capabilities.get("textDocumentSync") == {
            "openClose": True, "change": 1, "save": {"includeText": True},
        }, "server advertised an unexpected document synchronization capability")
        expect(capabilities.get("documentFormattingProvider") is True,
               "native formatting capability was not advertised")
        completion_capability = capabilities.get("completionProvider")
        expect(isinstance(completion_capability, dict)
               and completion_capability.get("resolveProvider") is True
               and completion_capability.get("triggerCharacters") == [".", ":", "#"],
               "implemented completion and resolve capabilities were not advertised accurately")
        client.send({"jsonrpc": "2.0", "method": "initialized", "params": {}})
        invalid_source = 'proc main()\n    const label = "😀" + missing_symbol\n'
        client.send({"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
            "textDocument": {"uri": uri, "languageId": "vitte", "version": 1, "text": invalid_source},
        }})
        pushed = client.receive()
        expect(pushed.get("method") == "textDocument/publishDiagnostics", "diagnostics were not published")
        params = pushed["params"]
        expect(params.get("version") == 1, "diagnostic document version was omitted")
        diagnostics = params["diagnostics"]
        expect(any(item.get("code") == "E0501" for item in diagnostics),
               f"compiler's unknown-symbol diagnostic missing: {diagnostics}")
        unknown = next(item for item in diagnostics if item.get("code") == "E0501")
        expected_utf16 = len(invalid_source.splitlines()[1][:invalid_source.splitlines()[1].index("missing_symbol")].encode("utf-16-le")) // 2
        expect(unknown["range"]["start"] == {"line": 1, "character": expected_utf16},
               f"UTF-16 diagnostic position mismatch: expected {expected_utf16}, got {unknown['range']['start']}")

        fixed_source = 'proc main()\n    const label = "😀"\n'
        client.send({"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
            "textDocument": {"uri": uri, "version": 2},
            "contentChanges": [{"text": fixed_source}],
        }})
        cleared = client.receive()
        expect(cleared["params"].get("version") == 2 and cleared["params"]["diagnostics"] == [],
               "fixing the source did not clear diagnostics at the current version")
        client.send({"jsonrpc": "2.0", "id": 5, "method": "vitte/semanticSnapshot", "params": {
            "textDocument": {"uri": uri},
        }})
        semantic_snapshot = client.receive()
        semantic_result = semantic_snapshot.get("result", {})
        expect(semantic_snapshot.get("id") == 5
               and semantic_result.get("schema") == "vitte.semantic-analysis"
               and semantic_result.get("schemaVersion") == 2
               and any(symbol.get("stableId", "").startswith("symbol:")
                       and symbol.get("functionId", "").startswith("function:")
                       for symbol in semantic_result.get("symbols", [])),
               f"persistent semantic snapshot omitted stable compiler identities: {semantic_snapshot}")
        client.send({"jsonrpc": "2.0", "id": 3, "method": "textDocument/completion", "params": {
            "textDocument": {"uri": uri}, "position": {"line": 1, "character": 15},
        }})
        completions = client.receive()
        items = completions.get("result", {}).get("items", [])
        expect(completions.get("id") == 3 and any(item.get("label") == "label" for item in items),
               f"valid-source completion did not resolve the local binding: {completions}")
        label_item = next(item for item in items if item.get("label") == "label")
        client.send({"jsonrpc": "2.0", "id": 4, "method": "completionItem/resolve", "params": label_item})
        resolved = client.receive()
        expect(resolved.get("id") == 4 and resolved.get("result", {}).get("label") == "label",
               f"completion resolve did not preserve the checked item: {resolved}")
        client.send({"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
            "textDocument": {"uri": uri, "version": 1},
            "contentChanges": [{"text": invalid_source}],
        }})
        client.no_message()
        client.send({"jsonrpc": "2.0", "method": "textDocument/didClose", "params": {
            "textDocument": {"uri": uri},
        }})
        closed = client.receive()
        expect(closed["params"]["diagnostics"] == [], "didClose did not clear diagnostics")
        client.send({"jsonrpc": "2.0", "id": 2, "method": "shutdown", "params": None})
        shutdown = client.receive()
        expect(shutdown.get("id") == 2 and shutdown.get("result") is None, "shutdown failed")
        client.send({"jsonrpc": "2.0", "method": "exit"})
        expect(client.close() == 0, f"clean shutdown failed: {client.stderr_text()}")

    editor_source = (
        "proc format_label(label: String) -> Bool\n"
        "    return true\n"
        "proc no_result()\n"
        "    return\n"
    )
    editor_result = subprocess.run(
        [compiler, "--editor-json", "-"], input=editor_source,
        capture_output=True, text=True, check=True,
        env={**os.environ, "VITTE_PATH": package_path},
    )
    editor_analysis = json.loads(editor_result.stdout)
    editor_symbols = {symbol["name"]: symbol for symbol in editor_analysis["symbols"]}
    format_type = editor_symbols["format_label"]["type"]["function"]
    expect(format_type["parameters"][0]["type"] == "String"
           and format_type["returnType"] == "Bool",
           f"editor type spellings diverged from the public language: {format_type}")
    expect(editor_symbols["no_result"]["type"]["function"]["returnType"] == "Unit",
           "the editor protocol must use the public Unit spelling for procedures without a result")

    malformed = Client(server, compiler, package_path)
    malformed.send({"jsonrpc": "2.0", "method": "initialize", "params": {}})
    malformed.no_message()
    malformed.send_bytes(b'{"jsonrpc":')
    error = malformed.receive()
    expect(error.get("id") is None and error.get("error", {}).get("code") == -32700,
           f"invalid JSON was not rejected: {error}")
    malformed.send({"bad": "request"})
    error = malformed.receive()
    expect(error.get("id") is None and error.get("error", {}).get("code") == -32600,
           f"invalid JSON-RPC request was not rejected: {error}")
    malformed.send({"jsonrpc": "2.0", "id": 3, "method": "initialize", "params": []})
    init_error = malformed.receive()
    expect(init_error.get("id") == 3 and init_error.get("error", {}).get("code") == -32602,
           "invalid initialize params were not rejected")
    malformed.send({"jsonrpc": "2.0", "id": 4, "method": "initialize", "params": {
        "experimental": {"vitte": {"protocolVersion": 99}}, "capabilities": {},
    }})
    version_error = malformed.receive()
    expect(version_error.get("id") == 4 and version_error.get("error", {}).get("code") == -32004,
           "unsupported Vitte protocol version was not rejected")
    malformed.send({"jsonrpc": "2.0", "id": 5, "method": "initialize", "params": {"capabilities": {}}})
    expect(malformed.receive().get("id") == 5, "server did not recover after rejected initialization")
    malformed.send({"jsonrpc": "2.0", "id": 6, "method": "textDocument/hover", "params": {}})
    error = malformed.receive()
    expect(error.get("id") == 6 and error.get("error", {}).get("code") == -32602,
           f"invalid hover params were not rejected accurately: {error}")
    malformed.send({"jsonrpc": "2.0", "id": 7, "method": "textDocument/unknownRequest", "params": {}})
    error = malformed.receive()
    expect(error.get("id") == 7 and error.get("error", {}).get("code") == -32601,
           f"unknown text document request was left unanswered: {error}")
    malformed.send({"jsonrpc": "2.0", "id": 8, "method": "workspace/executeCommand", "params": {}})
    error = malformed.receive()
    expect(error.get("id") == 8 and error.get("error", {}).get("code") == -32601,
           f"unsupported workspace request was left unanswered: {error}")
    malformed.send({"jsonrpc": "2.0", "method": "workspace/didChangeConfiguration", "params": {}})
    malformed.no_message()
    malformed.send({"jsonrpc": "2.0", "method": "shutdown", "params": None})
    malformed.no_message()
    malformed.send({"jsonrpc": "2.0", "id": 9, "method": "shutdown", "params": None})
    expect(malformed.receive().get("id") == 9, "shutdown after invalid request failed")
    malformed.send({"jsonrpc": "2.0", "method": "exit"})
    expect(malformed.close() == 0, "second server session did not exit cleanly")

    for header in (b"Content-Length: nope\r\n\r\n",
                   b"Content-Length: 16777217\r\n\r\n"):
        invalid_header = subprocess.Popen([server, "--stdio"], stdin=subprocess.PIPE,
                                          stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        assert invalid_header.stdin is not None
        invalid_header.stdin.write(header)
        invalid_header.stdin.flush()
        framed_error = invalid_header.stdout.read() if invalid_header.stdout else b""
        expect(invalid_header.wait(timeout=5) == 1 and b"Invalid LSP framing" in framed_error,
               f"invalid or oversized Content-Length was not rejected: {header!r}")
    position_encoding_smoke(server, compiler, package_path, "utf-8")
    position_encoding_smoke(server, compiler, package_path, "utf-32")
    package_import_smoke(server, compiler, package_path)
    hover_smoke(server, compiler, package_path)
    formatting_smoke(server, compiler, package_path)
    serve = Client(compiler, compiler, package_path, ["serve", "--stdio"])
    serve.send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"capabilities": {}}})
    serve_initialized = serve.receive()
    expect(serve_initialized.get("id") == 1, "vittec serve did not start its persistent LSP")
    serve.send({"jsonrpc": "2.0", "id": 2, "method": "shutdown", "params": None})
    expect(serve.receive().get("id") == 2, "vittec serve shutdown request failed")
    serve.send({"jsonrpc": "2.0", "method": "exit"})
    expect(serve.close() == 0, "vittec serve process did not stop cleanly")
    emacs_client_smoke(server, compiler, package_path)
    print("PASS: native LSP framing, protocol negotiation, lifecycle, diagnostics, UTF-8/16/32 positions, package imports, formatting, clearing and vittec serve")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (AssertionError, EOFError, OSError, subprocess.SubprocessError, TimeoutError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        raise SystemExit(1)
