#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Compare observable behavior across Vitte compiler paths."""

from __future__ import annotations

import collections
import json
import os
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any


EXPORTS = (
    "vitte_answer", "vitte_wide", "vitte_float", "vitte_negative",
    "vitte_negative_float", "vitte_arithmetic", "vitte_divide",
    "vitte_remainder", "vitte_multiply", "vitte_signed_compare",
    "vitte_float_compare", "vitte_float_not_equal", "vitte_not",
    "vitte_local_branch", "vitte_if_without_else", "vitte_early_return",
    "vitte_cast_narrow", "vitte_cast_wide", "vitte_cast_float",
    "vitte_cast_float_narrow", "vitte_cast_float_to_i32",
    "vitte_cast_float_to_u8", "vitte_struct_temporary_field",
    "vitte_and_skips_rhs", "vitte_or_skips_rhs",
    "vitte_and_calls_rhs", "vitte_or_calls_rhs",
)

SYMBOL_KIND = {
    "function": 12,
    "type": 5,
    "field": 8,
    "constant": 14,
    "global": 13,
    "variable": 13,
}


def fail(message: str, result: subprocess.CompletedProcess[bytes] | None = None) -> None:
    if result is not None:
        if result.stdout:
            message += "\nstdout:\n" + result.stdout.decode("utf-8", "replace")
        if result.stderr:
            message += "\nstderr:\n" + result.stderr.decode("utf-8", "replace")
    raise SystemExit(message)


def checked(command: list[str], *, env: dict[str, str], timeout: int = 60) -> bytes:
    result = subprocess.run(command, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=timeout, check=False)
    if result.returncode:
        fail(f"command failed ({result.returncode}): {shlex.join(command)}", result)
    return result.stdout


def observed(command: list[str], *, env: dict[str, str], timeout: int = 30) -> tuple[int, bytes, bytes]:
    result = subprocess.run(command, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=timeout, check=False)
    return result.returncode, result.stdout, result.stderr


def frame(message: dict[str, Any]) -> bytes:
    body = json.dumps(message, ensure_ascii=False,
                      separators=(",", ":")).encode("utf-8")
    return f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body


def parse_frames(data: bytes) -> list[dict[str, Any]]:
    messages: list[dict[str, Any]] = []
    offset = 0
    while offset < len(data):
        boundary = data.find(b"\r\n\r\n", offset)
        if boundary < 0:
            raise SystemExit("LSP emitted an incomplete frame header")
        headers = data[offset:boundary].split(b"\r\n")
        lengths = [line.split(b":", 1)[1].strip() for line in headers
                   if line.lower().startswith(b"content-length:")]
        if len(lengths) != 1 or not lengths[0].isdigit():
            raise SystemExit("LSP emitted an invalid Content-Length")
        length = int(lengths[0])
        start = boundary + 4
        end = start + length
        if end > len(data):
            raise SystemExit("LSP emitted a truncated JSON-RPC body")
        try:
            message = json.loads(data[start:end].decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as error:
            raise SystemExit(f"LSP emitted invalid JSON: {error}") from error
        if not isinstance(message, dict):
            raise SystemExit("LSP emitted a non-object JSON-RPC message")
        messages.append(message)
        offset = end
    return messages


def cli_lsp_symbols(compiler: Path, server: Path, source: Path,
                    environment: dict[str, str]) -> None:
    cli = checked([str(compiler), "--editor-json", str(source)], env=environment)
    try:
        analysis = json.loads(cli.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise SystemExit(f"CLI emitted invalid semantic analysis JSON: {error}") from error
    if analysis.get("schema") != "vitte.semantic-analysis" or not analysis.get("complete"):
        raise SystemExit("CLI semantic analysis was not complete")

    uri = source.as_uri()
    requests = [
        {"jsonrpc": "2.0", "id": 1, "method": "initialize",
         "params": {"capabilities": {}}},
        {"jsonrpc": "2.0", "method": "initialized", "params": {}},
        {"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
            "textDocument": {"uri": uri, "languageId": "vitte", "version": 1,
                             "text": source.read_text(encoding="utf-8")}}},
        {"jsonrpc": "2.0", "id": 2, "method": "textDocument/documentSymbol",
         "params": {"textDocument": {"uri": uri}}},
        {"jsonrpc": "2.0", "id": 3, "method": "shutdown", "params": None},
        {"jsonrpc": "2.0", "method": "exit"},
    ]
    wire = b"".join(frame(message) for message in requests)
    cli_symbols: list[tuple[str, int, int, int]] = []
    for symbol in analysis.get("symbols", []):
        location = symbol.get("location", {})
        kind = SYMBOL_KIND.get(symbol.get("kind"))
        if kind is None or location.get("path") != str(source):
            continue
        cli_symbols.append((symbol["name"], kind, location["line"],
                            location["character"]))
    server_commands = (("vitte-lsp", [str(server), "--stdio"]),
                       ("vittec serve", [str(compiler), "serve", "--stdio"]))
    for label, command in server_commands:
        result = subprocess.run(command, input=wire, env=environment,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=30, check=False)
        if result.returncode:
            fail(f"{label} exited with status {result.returncode}", result)
        messages = parse_frames(result.stdout)
        symbol_response = next((message for message in messages
                                if message.get("id") == 2), None)
        if not symbol_response or "error" in symbol_response:
            raise SystemExit(f"{label} documentSymbol request failed: {symbol_response}")
        lsp_symbols = symbol_response.get("result")
        if not isinstance(lsp_symbols, list):
            raise SystemExit(f"{label} documentSymbol result was not an array")
        server_symbols: list[tuple[str, int, int, int]] = []
        for symbol in lsp_symbols:
            try:
                start = symbol["location"]["range"]["start"]
                server_symbols.append((symbol["name"], symbol["kind"],
                                       start["line"], start["character"]))
            except (KeyError, TypeError) as error:
                raise SystemExit(f"{label} returned a malformed document symbol: {symbol}") from error
        if collections.Counter(cli_symbols) != collections.Counter(server_symbols):
            missing = collections.Counter(cli_symbols) - collections.Counter(server_symbols)
            extra = collections.Counter(server_symbols) - collections.Counter(cli_symbols)
            raise SystemExit(f"CLI/{label} symbol divergence; missing={list(missing.elements())[:8]}, "
                             f"extra={list(extra.elements())[:8]}")
        print(f"CLI/{label} document symbols match ({len(cli_symbols)} symbols)")


def main() -> int:
    if len(sys.argv) != 6:
        raise SystemExit("usage: differential-check.py COMPILER SERVER CC LLVM_CONFIG JIT_ENABLED")
    compiler, server = (Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
    cc = shlex.split(sys.argv[3])
    llvm_config = sys.argv[4]
    jit_enabled = sys.argv[5] == "1"
    root = Path(__file__).resolve().parents[2]
    env = dict(os.environ)
    env.update({"VITTE_ROOT": str(root), "VITTE_PATH": str(root / "package"),
                "VITTEC": str(compiler), "VITTEC_COLOR": "never"})
    native_source = root / "tests" / "llvm" / "llvm-native.vit"
    runtime_source = root / "tests" / "llvm" / "differential-runtime.vit"
    triple = subprocess.check_output([llvm_config, "--host-target"], text=True).strip()

    with tempfile.TemporaryDirectory(prefix="vitte-differential-") as temporary:
        work = Path(temporary)
        object_file = work / "llvm-native.o"
        host = work / "llvm-native-host"
        export_args = [argument for name in EXPORTS for argument in ("-e", name)]
        checked([str(compiler), *export_args, f"--target={triple}",
                 "--emit-llvm-obj", "-o", str(object_file), str(native_source)], env=env)
        checked([*cc, "-o", str(host), str(root / "tests" / "llvm" / "native_host.c"),
                 str(object_file)], env=env)
        legacy_baseline = (root / "tests" / "llvm" / "reference-native.stdout").read_bytes()
        status, stdout, stderr = observed([str(host)], env=env)
        if (status, stdout, stderr) != (0, legacy_baseline, b""):
            raise SystemExit("LLVM native behavior differs from the recorded legacy-backend output")
        print("LLVM matches the recorded legacy native behavior")

        observations: list[tuple[str, tuple[int, bytes, bytes]]] = []
        for optimization in ("O0", "O2"):
            executable = work / f"runtime-{optimization}"
            checked([str(compiler), "build", str(runtime_source), "--emit=exe",
                     f"-{optimization}", "-o", str(executable)], env=env)
            outcome = observed([str(executable)], env=env)
            if outcome != (0, b"", b""):
                raise SystemExit(f"AOT {optimization} semantic sentinel failed: {outcome!r}")
            observations.append((optimization, outcome))
        if observations[0][1] != observations[1][1]:
            raise SystemExit("optimized and unoptimized AOT observations differ")
        print("AOT O0/O2 semantic sentinel matches")

        cached = work / "cached-runtime"
        for _ in range(2):
            checked([str(compiler), "build", str(runtime_source), "--emit=exe",
                     "--incremental", "-o", str(cached)], env=env)
            if observed([str(cached)], env=env) != observations[0][1]:
                raise SystemExit("incremental/cache execution differs from full AOT")
        print("cached incremental AOT matches full AOT")

        if jit_enabled and env.get("VITTE_ALLOW_JIT_TEST_EXECUTION") == "1":
            jit = observed([str(compiler), "jit", str(runtime_source)], env=env)
            if jit != observations[0][1]:
                raise SystemExit(f"JIT observation differs from AOT: {jit!r}")
            print("JIT matches AOT semantic sentinel")
        elif not jit_enabled:
            print("SKIP: AOT/JIT execution; this build has no LLVM ORC support")
        else:
            print("SKIP: AOT/JIT execution; set VITTE_ALLOW_JIT_TEST_EXECUTION=1")

        cli_lsp_symbols(compiler, server, native_source, env)

        try:
            runners = json.loads(env.get("VITTE_DIFFERENTIAL_RUNNERS", "{}"))
        except json.JSONDecodeError as error:
            raise SystemExit(f"VITTE_DIFFERENTIAL_RUNNERS is invalid JSON: {error}") from error
        if not isinstance(runners, dict):
            raise SystemExit("VITTE_DIFFERENTIAL_RUNNERS must be a JSON object")
        for target, command in sorted(runners.items()):
            if not isinstance(target, str) or not isinstance(command, list) \
                    or not command or not all(isinstance(part, str) for part in command):
                raise SystemExit("runner map entries must be target triples and command arrays")
            executable = work / ("target-" + target.replace("/", "_").replace("-", "_"))
            checked([str(compiler), "build", str(runtime_source), f"--target={target}",
                     "--emit=exe", "-o", str(executable)], env=env, timeout=120)
            outcome = observed([*command, str(executable)], env=env, timeout=60)
            if outcome != observations[0][1]:
                raise SystemExit(f"target execution differs from host for {target}: {outcome!r}")
            print(f"target execution matches host: {target}")
        if not runners:
            print("SKIP: cross-architecture execution; configure VITTE_DIFFERENTIAL_RUNNERS")

    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, subprocess.SubprocessError, TimeoutError) as error:
        print(f"differential-check: {error}", file=sys.stderr)
        raise SystemExit(1)
