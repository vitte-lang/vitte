#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Reproducible, phase-aware compiler and persistent LSP benchmark suite.

No third-party Python packages are required. The compiler emits internal phase
timings only when VITTE_PROFILE_METRICS=1; this runner keeps those raw values
separate from process-level wall and CPU time.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import platform
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

try:
    import resource
except ImportError:  # Windows
    resource = None  # type: ignore[assignment]


PROFILE_RE = re.compile(
    rb"^vittec-profile: ([a-z0-9-]+)-(seconds|bytes)=([0-9.]+)$", re.MULTILINE,
)
PERCENTILES = (0.50, 0.95, 0.99)


class BenchmarkError(RuntimeError):
    pass


def fail(message: str) -> "NoReturn":
    raise BenchmarkError(message)


def executable(value: str) -> str | None:
    candidate = Path(value).expanduser()
    if candidate.is_file() and os.access(candidate, os.X_OK):
        return str(candidate.resolve())
    return shutil.which(value)


def default_llvm_config(root: Path) -> str:
    configured = os.environ.get("VITTE_LLVM_CONFIG", os.environ.get("LLVM_CONFIG"))
    if configured:
        return configured
    installed = shutil.which("llvm-config")
    if installed:
        return installed
    selector = root / "scripts/llvm_toolchain.py"
    if selector.is_file():
        try:
            selected = subprocess.run(
                [sys.executable, str(selector), "--select"],
                capture_output=True, text=True, timeout=10, check=False,
            )
            candidate = selected.stdout.strip()
            if selected.returncode == 0 and candidate and candidate != "llvm-config":
                return candidate
        except (OSError, subprocess.TimeoutExpired):
            pass
    return "llvm-config"


def digest(path: Path) -> str:
    hasher = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            hasher.update(block)
    return hasher.hexdigest()


def nearest_rank(values: list[float], percentile: float) -> float:
    ordered = sorted(values)
    index = max(0, math.ceil(percentile * len(ordered)) - 1)
    return ordered[index]


def summary(values: list[float], unit: str) -> dict[str, Any]:
    ordered = sorted(values)
    return {
        "unit": unit,
        "sampleCount": len(values),
        "samples": values,
        "mean": statistics.fmean(values),
        "stdev": statistics.stdev(values) if len(values) > 1 else 0.0,
        "minimum": ordered[0],
        "maximum": ordered[-1],
        "p50": nearest_rank(values, 0.50),
        "p95": nearest_rank(values, 0.95),
        "p99": nearest_rank(values, 0.99),
        "percentileMethod": "nearest-rank empirical quantile",
    }


def child_cpu_seconds() -> float | None:
    if resource is None:
        return None
    usage = resource.getrusage(resource.RUSAGE_CHILDREN)
    return usage.ru_utime + usage.ru_stime


def parse_metrics(stderr: bytes) -> dict[str, float]:
    result: dict[str, float] = {}
    for match in PROFILE_RE.finditer(stderr):
        key = match.group(1).decode("ascii")
        field = match.group(2).decode("ascii")
        value = float(match.group(3))
        result[f"{key}-{field}"] = value
    return result


def invoke(command: list[str], cwd: Path, env: dict[str, str], timeout: float,
           require_success: bool = True) -> dict[str, Any]:
    started = time.perf_counter_ns()
    cpu_before = child_cpu_seconds()
    try:
        result = subprocess.run(command, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=timeout, check=False)
    except (OSError, subprocess.TimeoutExpired) as error:
        fail(f"could not run {command[0]!r}: {error}")
    wall = (time.perf_counter_ns() - started) / 1_000_000_000
    cpu_after = child_cpu_seconds()
    cpu = cpu_after - cpu_before if cpu_before is not None and cpu_after is not None else None
    if require_success and result.returncode != 0:
        fail(
            f"command returned {result.returncode}: {command!r}\n"
            f"stdout:\n{result.stdout.decode(errors='replace')}\n"
            f"stderr:\n{result.stderr.decode(errors='replace')}"
        )
    return {
        "wallSeconds": wall,
        "cpuSeconds": cpu,
        "returnCode": result.returncode,
        "stdout": result.stdout,
        "stderr": result.stderr,
        "profile": parse_metrics(result.stderr),
    }


def collect_phase(samples: dict[str, list[float]], name: str, values: dict[str, Any],
                  key: str) -> None:
    if key in values:
        samples.setdefault(name, []).append(float(values[key]))


def command_samples(command_factory, iterations: int, warmups: int, cwd: Path,
                    env: dict[str, str], timeout: float, phases: dict[str, list[float]],
                    cpu_phases: dict[str, list[float]], label: str,
                    profile_map: dict[str, str] | None = None,
                    expected_stdout: bytes | None = None) -> list[dict[str, Any]]:
    for warmup in range(warmups):
        item = invoke(command_factory(f"warm-{warmup}"), cwd, env, timeout)
        if expected_stdout is not None and item["stdout"].strip() != expected_stdout:
            fail(f"warm-up {label} produced unexpected output {item['stdout']!r}")
    results: list[dict[str, Any]] = []
    for iteration in range(iterations):
        item = invoke(command_factory(str(iteration)), cwd, env, timeout)
        if expected_stdout is not None and item["stdout"].strip() != expected_stdout:
            fail(f"{label} produced unexpected output {item['stdout']!r}")
        phases.setdefault(label, []).append(item["wallSeconds"])
        if item["cpuSeconds"] is not None:
            cpu_phases.setdefault(label, []).append(item["cpuSeconds"])
        if profile_map:
            for metric, phase_name in profile_map.items():
                collect_phase(phases, phase_name, item["profile"], metric)
        results.append(item)
    return results


def machine_metadata() -> dict[str, Any]:
    result: dict[str, Any] = {
        "system": platform.system(),
        "release": platform.release(),
        "machine": platform.machine(),
        "processor": platform.processor() or None,
        "logicalCpuCount": os.cpu_count(),
    }
    if platform.system() == "Darwin":
        for key, command in (("cpuModel", ["sysctl", "-n", "machdep.cpu.brand_string"]),
                             ("physicalMemoryBytes", ["sysctl", "-n", "hw.memsize"])):
            try:
                output = subprocess.run(command, capture_output=True, text=True,
                                         timeout=5, check=False)
                if output.returncode == 0:
                    value = output.stdout.strip()
                    result[key] = int(value) if value.isdecimal() else value
            except (OSError, subprocess.TimeoutExpired):
                result[key] = None
    elif platform.system() == "Linux":
        try:
            for line in Path("/proc/cpuinfo").read_text(encoding="utf-8").splitlines():
                label, separator, value = line.partition(":")
                if separator and label.strip() in {"model name", "Hardware", "Processor"}:
                    result["cpuModel"] = value.strip()
                    break
            for line in Path("/proc/meminfo").read_text(encoding="ascii").splitlines():
                if line.startswith("MemTotal:"):
                    result["physicalMemoryBytes"] = int(line.split()[1]) * 1024
                    break
        except (OSError, ValueError, IndexError):
            pass
    return result


def command_text(command: list[str], timeout: float = 10.0) -> str | None:
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=timeout,
                                check=False)
    except (OSError, subprocess.TimeoutExpired):
        return None
    if result.returncode != 0:
        return None
    text = (result.stdout or result.stderr).strip()
    return text or None


def command_template(value: Any, temporary: Path) -> Any:
    if isinstance(value, dict):
        return {key: command_template(item, temporary) for key, item in value.items()}
    if isinstance(value, list):
        return [command_template(item, temporary) for item in value]
    if isinstance(value, str):
        return value.replace(str(temporary), "<benchmark-temp>")
    return value


class LspSession:
    def __init__(self, command: list[str], cwd: Path, env: dict[str, str], timeout: float):
        self.timeout = timeout
        self.process = subprocess.Popen(command, cwd=cwd, env=env,
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE, bufsize=0)
        self.buffer = bytearray()

    def send(self, message: dict[str, Any]) -> None:
        assert self.process.stdin is not None
        body = json.dumps(message, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        self.process.stdin.write(f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body)

    def receive(self) -> dict[str, Any]:
        assert self.process.stdout is not None
        deadline = time.monotonic() + self.timeout
        while True:
            separator = self.buffer.find(b"\r\n\r\n")
            if separator >= 0:
                header = bytes(self.buffer[:separator]).split(b"\r\n")
                length_fields = [line.split(b":", 1)[1].strip() for line in header
                                 if line.lower().startswith(b"content-length:")]
                if len(length_fields) != 1:
                    fail("LSP response had no unique Content-Length")
                length = int(length_fields[0])
                end = separator + 4 + length
                if len(self.buffer) >= end:
                    body = bytes(self.buffer[separator + 4:end])
                    del self.buffer[:end]
                    try:
                        value = json.loads(body.decode("utf-8"))
                    except (UnicodeDecodeError, json.JSONDecodeError) as error:
                        fail(f"invalid JSON in LSP response body {body!r}: {error}")
                    if not isinstance(value, dict):
                        fail("LSP response JSON was not an object")
                    return value
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                fail("timed out waiting for an LSP response")
            import select
            ready, _, _ = select.select([self.process.stdout], [], [], remaining)
            if not ready:
                fail("timed out waiting for an LSP response")
            chunk = os.read(self.process.stdout.fileno(), 65536)
            if not chunk:
                stderr = b""
                if self.process.stderr:
                    stderr = self.process.stderr.read()
                fail(f"LSP exited before a response (status {self.process.poll()}): "
                     f"{stderr.decode(errors='replace')}")
            self.buffer.extend(chunk)

    def response(self, request_id: int) -> dict[str, Any]:
        while True:
            message = self.receive()
            if message.get("id") == request_id:
                if "error" in message:
                    fail(f"LSP request {request_id} failed: {message['error']}")
                return message

    def notification(self, method: str, uri: str | None = None,
                     version: int | None = None) -> dict[str, Any]:
        while True:
            message = self.receive()
            if message.get("method") != method:
                continue
            params = message.get("params", {})
            if uri is not None and params.get("uri") != uri:
                continue
            if version is not None and params.get("version") != version:
                continue
            return message

    def close(self) -> None:
        if self.process.poll() is not None:
            return
        try:
            self.send({"jsonrpc": "2.0", "id": 900001, "method": "shutdown", "params": None})
            self.response(900001)
            self.send({"jsonrpc": "2.0", "method": "exit"})
            if self.process.stdin:
                self.process.stdin.close()
            status = self.process.wait(timeout=self.timeout)
        except (OSError, subprocess.SubprocessError, BenchmarkError):
            self.process.kill()
            status = self.process.wait()
        if status != 0:
            fail(f"LSP did not shut down cleanly (status {status})")


def initialize_lsp(session: LspSession, root_uri: str) -> None:
    session.send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
        "rootUri": root_uri,
        "capabilities": {"general": {"positionEncodings": ["utf-16"]}},
    }})
    result = session.response(1).get("result", {})
    if not isinstance(result, dict) or not isinstance(result.get("capabilities"), dict):
        fail("LSP initialization returned an invalid result")
    session.send({"jsonrpc": "2.0", "method": "initialized", "params": {}})


def lsp_statistics(session: LspSession, request_id: int) -> dict[str, Any]:
    session.send({"jsonrpc": "2.0", "id": request_id, "method": "vitte/statistics",
                  "params": {}})
    result = session.response(request_id).get("result")
    if (not isinstance(result, dict)
            or result.get("schema") != "vitte.server-statistics"
            or result.get("schemaVersion") != 1
            or not isinstance(result.get("analysisRuns"), int)
            or not isinstance(result.get("semanticRequests"), int)):
        fail(f"LSP returned invalid semantic-server statistics: {result!r}")
    return result


def benchmark_lsp(command: list[str], root: Path, env: dict[str, str], timeout: float,
                  iterations: int, warmups: int, phases: dict[str, list[float]]) -> dict[str, int]:
    startup_samples: list[float] = []
    with tempfile.TemporaryDirectory(prefix="vitte-lsp-benchmark-") as temporary:
        workspace = Path(temporary)
        root_uri = workspace.as_uri()
        for _ in range(warmups + iterations):
            started = time.perf_counter_ns()
            session = LspSession(command, root, env, timeout)
            initialize_lsp(session, root_uri)
            elapsed = (time.perf_counter_ns() - started) / 1_000_000_000
            startup_samples.append(elapsed)
            session.close()
        phases["lspStartupAndInitialize"] = startup_samples[warmups:]

        session = LspSession(command, root, env, timeout)
        try:
            initialize_lsp(session, root_uri)
            uri = (workspace / "benchmark.vit").as_uri()
            text = "proc main()\n    const answer: i32 = 42\n    println(answer)\n"
            session.send({"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {
                "textDocument": {"uri": uri, "languageId": "vitte", "version": 1,
                                 "text": text},
            }})
            session.notification("textDocument/publishDiagnostics", uri=uri, version=1)
            stats_before = lsp_statistics(session, 8)
            for index in range(warmups + iterations):
                started = time.perf_counter_ns()
                request_id = index + 10
                session.send({"jsonrpc": "2.0", "id": request_id,
                              "method": "textDocument/hover", "params": {
                                  "textDocument": {"uri": uri},
                                  "position": {"line": 2, "character": 14},
                              }})
                response = session.response(request_id)
                hover = response.get("result")
                contents = hover.get("contents") if isinstance(hover, dict) else None
                if (not isinstance(contents, dict)
                        or "answer : i32" not in str(contents.get("value", ""))
                        or hover.get("range", {}).get("start")
                            != {"line": 2, "character": 12}):
                    fail(f"LSP hover response did not resolve the benchmark symbol: {hover!r}")
                elapsed = (time.perf_counter_ns() - started) / 1_000_000_000
                if index >= warmups:
                    phases.setdefault("lspHover", []).append(elapsed)

            for index in range(warmups + iterations):
                started = time.perf_counter_ns()
                request_id = index + 1000
                session.send({"jsonrpc": "2.0", "id": request_id,
                              "method": "textDocument/completion", "params": {
                                  "textDocument": {"uri": uri},
                                  "position": {"line": 2, "character": 14},
                              }})
                response = session.response(request_id)
                completion = response.get("result")
                items = completion.get("items") if isinstance(completion, dict) else None
                if (not isinstance(items, list)
                        or not any(isinstance(item, dict)
                                   and item.get("label") == "answer" for item in items)):
                    fail("LSP completion did not resolve the benchmark symbol: "
                         f"{completion!r}")
                elapsed = (time.perf_counter_ns() - started) / 1_000_000_000
                if index >= warmups:
                    phases.setdefault("lspCompletion", []).append(elapsed)

            stats_after = lsp_statistics(session, 2000)
            if stats_after["analysisRuns"] != stats_before["analysisRuns"]:
                fail("hover/completion triggered compiler analysis in the persistent LSP: "
                     f"before={stats_before!r}, after={stats_after!r}")
            expected_semantic_requests = 2 * (warmups + iterations)
            if (stats_after["semanticRequests"] - stats_before["semanticRequests"]
                    != expected_semantic_requests):
                fail("LSP statistics did not count each hover/completion request exactly once: "
                     f"before={stats_before!r}, after={stats_after!r}")
            semantic_query_check = {
                "analysisRunsBefore": stats_before["analysisRuns"],
                "analysisRunsAfter": stats_after["analysisRuns"],
                "semanticRequestsBefore": stats_before["semanticRequests"],
                "semanticRequestsAfter": stats_after["semanticRequests"],
                "hoverAndCompletionRequests": expected_semantic_requests,
                "passed": True,
            }

            for index in range(warmups + iterations):
                version = index + 2
                changed = "proc main()\n    const answer: i32 = " + ("43" if index % 2 else "42") + "\n    println(answer)\n"
                started = time.perf_counter_ns()
                session.send({"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {
                    "textDocument": {"uri": uri, "version": version},
                    "contentChanges": [{"text": changed}],
                }})
                session.notification("textDocument/publishDiagnostics", uri=uri,
                                     version=version)
                elapsed = (time.perf_counter_ns() - started) / 1_000_000_000
                if index >= warmups:
                    phases.setdefault("lspChangeAndDiagnostics", []).append(elapsed)
        finally:
            session.close()
    return semantic_query_check


def git_metadata(root: Path) -> dict[str, Any]:
    revision = command_text(["git", "rev-parse", "HEAD"], timeout=5)
    status = command_text(["git", "status", "--porcelain"], timeout=5)
    return {"revision": revision, "workingTreeDirty": bool(status)}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    root_default = Path(__file__).resolve().parents[2]
    parser.add_argument("--root", type=Path, default=root_default)
    parser.add_argument("--source", type=Path, default=Path("benchmarks/compiler/workload.vit"),
                        help="supported LLVM code-generation and execution workload")
    parser.add_argument("--frontend-source", type=Path, default=Path("tests/vitte/native.vit"),
                        help="stable source used for parsing and semantic measurements")
    parser.add_argument("--compiler", default=os.environ.get("VITTEC", ".bin/vittec"))
    parser.add_argument("--server", default=os.environ.get("VITTE_LSP", ""),
                        help="persistent LSP command; defaults to vittec serve --stdio")
    parser.add_argument("--cc", default=os.environ.get("VITTE_CC", os.environ.get("CC", "cc")))
    parser.add_argument("--llvm-config", default=default_llvm_config(root_default))
    parser.add_argument("--optimization", choices=("O0", "O1", "O2", "O3", "Os", "Oz"),
                        default="O2")
    parser.add_argument("--iterations", type=int, default=101,
                        help="measured repetitions; use at least 100 for useful P99s")
    parser.add_argument("--warmups", type=int, default=3)
    parser.add_argument("--timeout", type=float, default=120.0)
    parser.add_argument("--json", type=Path, default=None)
    args = parser.parse_args()
    if not 1 <= args.iterations <= 10000 or not 0 <= args.warmups <= 1000:
        fail("iterations must be 1..10000 and warmups 0..1000")
    if args.timeout <= 0:
        fail("timeout must be positive")

    root = args.root.resolve()
    compiler_value = args.compiler
    compiler_path = Path(compiler_value)
    compiler_path = compiler_path if compiler_path.is_absolute() else root / compiler_path
    compiler = executable(str(compiler_path))
    cc = executable(args.cc)
    llvm_config = executable(args.llvm_config)
    if not compiler:
        fail(f"compiler is not executable: {compiler_path}")
    if not cc:
        fail(f"C compiler not found: {args.cc}")
    if not llvm_config:
        fail(f"llvm-config not found: {args.llvm_config}")

    workload = args.source if args.source.is_absolute() else root / args.source
    frontend = args.frontend_source if args.frontend_source.is_absolute() else root / args.frontend_source
    workload, frontend = workload.resolve(), frontend.resolve()
    for fixture in (workload, frontend):
        if not fixture.is_file() or fixture.suffix != ".vit":
            fail(f"expected an existing .vit source fixture: {fixture}")
    if not (root / "rt/vitte.c").is_file() or not (root / "rt/vitte_io.c").is_file():
        fail("the hosted Vitte C runtime sources are required for link measurements")

    environment = dict(os.environ)
    environment["VITTE_ROOT"] = str(root)
    environment["VITTE_PATH"] = str(root / "package")
    environment["VITTE_PROFILE_METRICS"] = "1"
    environment.pop("VITTE_HARDWARE_PROFILE", None)
    environment.pop("VITTE_INCREMENTAL_TRACE", None)
    plain_environment = dict(environment)
    plain_environment.pop("VITTE_PROFILE_METRICS", None)
    compiler_profile = {
        "parse-and-lex-seconds": "parseAndLex",
        "semantic-check-seconds": "semanticAnalysis",
        "hir-build-seconds": "hirConstruction",
    }
    llvm_profile = {
        "mir-build-seconds": "mirConstruction",
        "llvm-ir-generation-seconds": "llvmIrGeneration",
        "llvm-optimization-pipeline-seconds": "llvmOptimizationPipeline",
        "llvm-verification-seconds": "llvmVerification",
    }
    cpu_phases: dict[str, list[float]] = {}
    phases: dict[str, list[float]] = {}
    memory: dict[str, list[float]] = {}
    commands: dict[str, list[str]] = {}

    with tempfile.TemporaryDirectory(prefix="vitte-industrial-benchmark-") as temporary:
        work = Path(temporary)

        commands["processStartup"] = [compiler, "-v"]
        command_samples(lambda _: [compiler, "-v"], args.iterations, args.warmups,
                        root, environment, args.timeout, phases, cpu_phases,
                        "processStartup")

        frontend_command = [compiler, "--check", "-M", str(root), str(frontend)]
        commands["frontendCheck"] = frontend_command
        command_samples(
            lambda _: frontend_command, args.iterations, args.warmups, root,
            plain_environment, args.timeout, phases, cpu_phases, "frontendCheck",
        )
        commands["frontendPhaseProbe"] = frontend_command
        frontend_profile_results = command_samples(
            lambda _: frontend_command, args.iterations, args.warmups, root,
            environment, args.timeout, phases, cpu_phases, "frontendPhaseProbe",
            compiler_profile,
        )
        for item in frontend_profile_results:
            collect_phase(memory, "frontendCheckPeakRssBytes", item["profile"],
                          "frontend-through-hir-peak-rss-bytes")

        ir_path = work / "workload.ll"
        ir_command = [compiler, f"-{args.optimization}", "--emit=llvm-ir", "-o",
                      str(ir_path), str(workload)]
        commands["llvmIr"] = ir_command
        ir_results = command_samples(
            lambda _: ir_command, args.iterations, args.warmups, root,
            environment, args.timeout, phases, cpu_phases, "llvmIrEmission",
            llvm_profile,
        )
        for item in ir_results:
            collect_phase(memory, "llvmIrFrontendPeakRssBytes", item["profile"],
                          "frontend-before-llvm-peak-rss-bytes")
            collect_phase(memory, "llvmIrAdditionalPeakRssBytes", item["profile"],
                          "llvm-phase-additional-peak-rss-bytes")
            collect_phase(memory, "llvmIrProcessPeakRssBytes", item["profile"],
                          "process-total-peak-rss-bytes")

        object_command = [compiler, f"-{args.optimization}",
                          "--relocation-model=pic", "--emit=obj",
                          "--entry-wrapper", "-o", str(work / "generated.o"),
                          str(workload)]
        commands["nativeObject"] = object_command
        object_results = command_samples(
            lambda _: object_command, args.iterations, args.warmups, root,
            environment, args.timeout, phases, cpu_phases, "nativeObjectEmission",
            {"llvm-native-code-generation-seconds": "nativeCodeGeneration"},
        )
        for item in object_results:
            collect_phase(memory, "nativeObjectFrontendPeakRssBytes", item["profile"],
                          "frontend-before-llvm-peak-rss-bytes")
            collect_phase(memory, "nativeObjectAdditionalPeakRssBytes", item["profile"],
                          "llvm-phase-additional-peak-rss-bytes")
            collect_phase(memory, "nativeObjectProcessPeakRssBytes", item["profile"],
                          "process-total-peak-rss-bytes")

        runtime_objects: list[str] = []
        runtime_compile_commands: list[list[str]] = []
        for name in ("vitte.c", "vitte_io.c"):
            object_file = work / f"runtime-{name}.o"
            runtime_compile = [cc, f"-I{root / 'rt'}", "-c",
                               str(root / "rt" / name), "-o", str(object_file)]
            runtime_compile_commands.append(runtime_compile)
            result = invoke(runtime_compile, root, environment, args.timeout)
            if result["returnCode"] != 0:
                fail(f"runtime compilation failed for {name}: "
                     f"{result['stderr'].decode(errors='replace')}")
            runtime_objects.append(str(object_file))
        commands["runtimeObjectCompilation"] = runtime_compile_commands
        linked_object = work / "generated.o"
        link_path = work / "link-only"

        def link_factory(_: str) -> list[str]:
            return [cc, str(linked_object), *runtime_objects, "-lm", "-o", str(link_path)]

        commands["nativeLink"] = link_factory("0")
        command_samples(link_factory, args.iterations, args.warmups, root,
                        environment, args.timeout, phases, cpu_phases, "nativeLink")

        build_output = work / "full-build"
        build_command = [compiler, f"-{args.optimization}", "--emit=exe", "-o",
                         str(build_output), str(workload)]
        commands["fullCompile"] = build_command
        build_results = command_samples(
            lambda tag: [compiler, f"-{args.optimization}", "--emit=exe", "-o",
                         str(work / f"full-build-{tag}"), str(workload)],
            args.iterations, args.warmups, root, environment, args.timeout,
            phases, cpu_phases, "fullCompile",
            {"target-link-driver-seconds": "targetLinkDriver"},
        )
        for item in build_results:
            collect_phase(memory, "fullBuildFrontendPeakRssBytes", item["profile"],
                          "frontend-before-llvm-peak-rss-bytes")
            collect_phase(memory, "fullBuildAdditionalPeakRssBytes", item["profile"],
                          "llvm-phase-additional-peak-rss-bytes")
            collect_phase(memory, "fullBuildProcessPeakRssBytes", item["profile"],
                          "process-total-peak-rss-bytes")

        executable_path = work / f"full-build-{args.iterations - 1}"
        commands["execution"] = [str(executable_path)]
        command_samples(lambda _: [str(executable_path)], args.iterations, args.warmups,
                        root, environment, args.timeout, phases, cpu_phases,
                        "execution", expected_stdout=b"benchmark-ok")

        incremental_source = work / "incremental.vit"
        original_text = workload.read_text(encoding="utf-8")
        edit_text = original_text.replace("checksum(200000)", "checksum(200001)")
        if edit_text == original_text:
            fail("incremental workload does not contain the expected local edit anchor")
        incremental_source.write_text(original_text, encoding="utf-8")
        incremental_output = work / "incremental.o"
        incremental_command = [compiler, f"-{args.optimization}", "--incremental",
                               "--emit=obj", "--entry-wrapper", "-o",
                               str(incremental_output), str(incremental_source)]
        incremental_env = dict(environment, VITTEC_INCREMENTAL_TRACE="1")
        commands["incrementalNoChange"] = incremental_command
        invoke(incremental_command, root, incremental_env, args.timeout)
        for _ in range(args.warmups):
            item = invoke(incremental_command, root, incremental_env, args.timeout)
            if b"incremental artifact cache hit" not in item["stderr"]:
                fail("incremental warm-up did not report an artifact cache hit")
        for _ in range(args.iterations):
            item = invoke(incremental_command, root, incremental_env, args.timeout)
            if b"incremental artifact cache hit" not in item["stderr"]:
                fail("incremental no-change sample was not a cache hit")
            phases.setdefault("incrementalNoChange", []).append(item["wallSeconds"])
            if item["cpuSeconds"] is not None:
                cpu_phases.setdefault("incrementalNoChange", []).append(item["cpuSeconds"])

        commands["incrementalLocalEdit"] = incremental_command
        incremental_source.write_text(original_text, encoding="utf-8")
        invoke(incremental_command, root, incremental_env, args.timeout)
        for iteration in range(args.warmups + args.iterations):
            text = edit_text if iteration % 2 == 0 else original_text
            incremental_source.write_text(text, encoding="utf-8")
            item = invoke(incremental_command, root, incremental_env, args.timeout)
            if b"incremental artifact cache hit" in item["stderr"]:
                fail("local source edit unexpectedly reused a stale artifact")
            if iteration >= args.warmups:
                phases.setdefault("incrementalLocalEdit", []).append(item["wallSeconds"])
                if item["cpuSeconds"] is not None:
                    cpu_phases.setdefault("incrementalLocalEdit", []).append(item["cpuSeconds"])

        server_value = args.server
        if server_value:
            server_candidate = Path(server_value)
            if not server_candidate.is_absolute() and (root / server_candidate).is_file():
                server_candidate = root / server_candidate
            server_path = executable(str(server_candidate))
            if not server_path:
                fail(f"LSP server is not executable: {server_value}")
            server_command = [server_path, "--stdio"]
            if Path(server_path).resolve() == Path(compiler).resolve():
                server_command = [server_path, "serve", "--stdio"]
        else:
            server_command = [compiler, "serve", "--stdio"]
        lsp_env = dict(environment, VITTE_PATH=str(root / "package"), VITTEC=compiler)
        commands["lspStartupAndInitialize"] = server_command
        lsp_semantic_query_check = benchmark_lsp(
            server_command, root, lsp_env, args.timeout, args.iterations,
            args.warmups, phases,
        )

        sizes = {
            "sourceBytes": workload.stat().st_size,
            "llvmIrBytes": ir_path.stat().st_size,
            "nativeObjectBytes": linked_object.stat().st_size,
            "linkedExecutableBytes": executable_path.stat().st_size,
        }

    summarized_phases = {name: summary(values, "seconds")
                         for name, values in sorted(phases.items()) if values}
    summarized_cpu = {name: summary(values, "seconds")
                      for name, values in sorted(cpu_phases.items()) if values}
    cpu_utilization: dict[str, dict[str, Any]] = {}
    for name in set(phases) & set(cpu_phases):
        if len(phases[name]) == len(cpu_phases[name]):
            cpu_utilization[name] = summary(
                [100.0 * cpu / wall if wall else 0.0
                 for cpu, wall in zip(cpu_phases[name], phases[name])], "percent",
            )

    try:
        target = command_text([llvm_config, "--host-target"])
    except OSError:
        target = None
    report: dict[str, Any] = {
        "schema": "vitte-industrial-benchmark",
        "schemaVersion": 1,
        "recordedAtUtc": datetime.now(timezone.utc).isoformat(),
        "method": {
            "iterations": args.iterations,
            "warmupIterations": args.warmups,
            "filesystemCache": "warm after the declared warm-up; no privileged cache flush was attempted",
            "percentiles": "nearest-rank empirical P50/P95/P99; raw samples are retained",
            "cpu": "OS child user+system CPU accounting when Python resource is available",
            "compilerPhaseMetrics": "VITTE_PROFILE_METRICS=1 opt-in monotonic timers emitted by vittec",
        },
        "host": machine_metadata(),
        "toolchain": {
            "compilerPath": compiler,
            "compilerVersion": command_text([compiler, "-v"]),
            "compilerSha256": digest(Path(compiler)),
            "cCompilerPath": cc,
            "cCompilerVersion": command_text([cc, "--version"]),
            "llvmConfigPath": llvm_config,
            "llvmVersion": command_text([llvm_config, "--version"]),
            "targetTriple": target,
            "git": git_metadata(root),
        },
        "fixtures": {
            "frontend": {"path": str(frontend.relative_to(root)), "bytes": frontend.stat().st_size,
                         "lines": len(frontend.read_text(encoding="utf-8").splitlines()),
                         "sha256": digest(frontend)},
            "backend": {"path": str(workload.relative_to(root)), "bytes": workload.stat().st_size,
                        "lines": len(workload.read_text(encoding="utf-8").splitlines()),
                        "sha256": digest(workload)},
        },
        "optimization": args.optimization,
        "commands": command_template(commands, work),
        "phases": summarized_phases,
        "lspSemanticQueryCheck": lsp_semantic_query_check,
        "cpu": {"phases": summarized_cpu, "utilization": cpu_utilization,
                "available": resource is not None,
                "limitations": [
                    "CPU time for each individual request in the persistent LSP process is not sampled",
                ]},
        "peakMemory": {
            "compilerProfileSamples": {
                name: summary(values, "bytes")
                for name, values in sorted(memory.items()) if values
            },
            "limitations": [
                "frontend and whole compiler process peak RSS are process high-water marks",
                "LLVM additional peak RSS is the increase in that high-water mark, not isolated live memory",
                "RSS is unavailable when the compiler platform API reports no value",
                "LSP process RSS and link-driver child RSS are not sampled by this runner",
            ],
        },
        "artifactSizesBytes": sizes,
        "limitations": [
            "parse-and-lex is the frontend production call, where lexer work is integrated with parsing",
            "LLVM optimization timing includes pass-manager setup and verification around the optimization pipeline",
            "the link-only phase links a prebuilt Vitte object and prebuilt runtime objects with the host C driver",
            "execution timings include process startup and runtime output for the fixed workload",
            "cross-architecture execution is not attempted by this host benchmark",
        ],
    }

    print("Vitte industrial benchmark (raw samples retained)")
    print(f"Host: {report['host']['system']} {report['host']['release']} "
          f"{report['host']['machine']} / {report['host'].get('cpuModel', report['host'].get('processor'))}")
    print(f"Compiler: {report['toolchain']['compilerVersion']}; LLVM: "
          f"{report['toolchain']['llvmVersion']}; target: {target}")
    print(f"Samples: {args.iterations}; warm-ups: {args.warmups}; "
          f"optimization: -{args.optimization}")
    print(f"{'Phase':<34} {'P50 ms':>12} {'P95 ms':>12} {'P99 ms':>12}")
    for name, values in summarized_phases.items():
        print(f"{name:<34} {values['p50'] * 1000:12.3f} "
              f"{values['p95'] * 1000:12.3f} {values['p99'] * 1000:12.3f}")
    print("Artifact sizes (bytes): " + json.dumps(sizes, sort_keys=True))
    cpu_values = summarized_cpu.get("fullCompile")
    if cpu_values:
        print(f"Full-build child CPU time: P50={cpu_values['p50'] * 1000:.3f} ms, "
              f"P95={cpu_values['p95'] * 1000:.3f} ms, "
              f"P99={cpu_values['p99'] * 1000:.3f} ms")
    else:
        print("Child CPU time: unavailable on this host")
    print("Peak memory: " + (", ".join(
        f"{name} P99={values['p99']:.0f} B"
        for name, values in report["peakMemory"]["compilerProfileSamples"].items()
    ) or "unavailable"))
    if args.iterations < 100:
        print("P99 has fewer than 100 measured samples; treat it as low-confidence.")

    if args.json:
        destination = args.json if args.json.is_absolute() else root / args.json
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n",
                               encoding="utf-8")
        print(f"JSON report: {destination}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except BenchmarkError as error:
        print(f"vitte industrial benchmark: {error}", file=sys.stderr)
        raise SystemExit(2)
