#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Measure Vitte compiler phases on one reproducible source fixture."""

from __future__ import annotations

import argparse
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
from pathlib import Path


def fail(message: str) -> "NoReturn":
    print(f"vitte bench compiler: {message}", file=sys.stderr)
    raise SystemExit(2)


def run(command: list[str], cwd: Path, env: dict[str, str], timeout: float) -> subprocess.CompletedProcess[bytes]:
    try:
        result = subprocess.run(command, cwd=cwd, env=env, capture_output=True,
                                timeout=timeout, check=False)
    except (OSError, subprocess.TimeoutExpired) as error:
        fail(f"could not run {command[0]}: {error}")
    if result.returncode != 0:
        fail(
            f"command failed ({result.returncode}): {command!r}\n"
            f"stdout:\n{result.stdout.decode(errors='replace')}\n"
            f"stderr:\n{result.stderr.decode(errors='replace')}"
        )
    return result


def elapsed(command: list[str], cwd: Path, env: dict[str, str], timeout: float) -> float:
    started = time.perf_counter_ns()
    run(command, cwd, env, timeout)
    return (time.perf_counter_ns() - started) / 1_000_000_000


def summarize(samples: list[float]) -> dict[str, float | list[float]]:
    ordered = sorted(samples)
    p90 = ordered[max(0, math.ceil(len(ordered) * 0.9) - 1)]
    return {
        "samplesSeconds": samples,
        "medianSeconds": statistics.median(samples),
        "p90Seconds": p90,
        "minimumSeconds": ordered[0],
        "maximumSeconds": ordered[-1],
        "stdevSeconds": statistics.stdev(samples) if len(samples) > 1 else 0.0,
    }


def compiler_version(compiler: str, root: Path, env: dict[str, str]) -> str | None:
    try:
        result = subprocess.run([compiler, "-v"], cwd=root, env=env,
                                capture_output=True, text=True, timeout=5, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return None
    output = (result.stdout + result.stderr).strip()
    return output.splitlines()[0] if output else None


def executable_path(value: str) -> str | None:
    candidate = Path(value).expanduser()
    if candidate.is_file() and os.access(candidate, os.X_OK):
        return str(candidate.resolve())
    return shutil.which(value)


def command_output(command: list[str]) -> str | None:
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=5, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return None
    if result.returncode != 0:
        return None
    value = (result.stdout or result.stderr).strip()
    return value or None


def host_hardware() -> dict[str, str | int | None]:
    processor = platform.processor() or None
    memory_bytes = None
    if platform.system() == "Darwin":
        hardware = command_output(["system_profiler", "SPHardwareDataType"])
        if hardware:
            for line in hardware.splitlines():
                key, separator, value = line.partition(":")
                if separator and key.strip() in {"Chip", "Processor Name"}:
                    processor = value.strip()
                    break
        processor = processor or command_output(["sysctl", "-n", "machdep.cpu.brand_string"])
        memory = command_output(["sysctl", "-n", "hw.memsize"])
        if memory and memory.isdecimal():
            memory_bytes = int(memory)
    elif platform.system() == "Linux":
        try:
            for line in Path("/proc/cpuinfo").read_text(encoding="utf-8").splitlines():
                key, separator, value = line.partition(":")
                if separator and key.strip() in {"model name", "Hardware", "Processor"}:
                    processor = processor or value.strip()
                    if processor:
                        break
            for line in Path("/proc/meminfo").read_text(encoding="ascii").splitlines():
                if line.startswith("MemTotal:"):
                    memory_bytes = int(line.split()[1]) * 1024
                    break
        except (OSError, ValueError, IndexError):
            pass
    return {"processor": processor, "memoryBytes": memory_bytes}


def display_path(path: Path, root: Path) -> str:
    try:
        return str(path.resolve().relative_to(root.resolve()))
    except ValueError:
        return str(path.resolve())


def llvm_version(llvm_config: str | None) -> str | None:
    if not llvm_config:
        return None
    return command_output([llvm_config, "--version"])


def main() -> int:
    default_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=default_root)
    parser.add_argument("--source", type=Path, default=Path("tests/llvm/llvm-main.vit"))
    parser.add_argument("--iterations", type=int, default=11,
                        help="measured repetitions per phase after one warm-up (default: 11)")
    parser.add_argument("--llvm-config", default=os.environ.get("LLVM_CONFIG", "llvm-config"))
    parser.add_argument("--json", type=Path, default=None,
                        help="also write raw measurements and metadata as JSON")
    parser.add_argument("--timeout", type=float, default=120.0)
    args = parser.parse_args()
    if args.iterations < 1 or args.iterations > 1000:
        fail("--iterations must be between 1 and 1000")
    if args.timeout <= 0:
        fail("--timeout must be positive")

    root = args.root.resolve()
    source = args.source if args.source.is_absolute() else root / args.source
    source = source.resolve()
    if not source.is_file() or source.suffix != ".vit":
        fail(f"expected an existing .vit source file: {source}")

    compiler_value = os.environ.get("VITTEC", str(root / ".bin/vittec"))
    driver_value = os.environ.get("VITTE", str(root / ".bin/vitte"))
    compiler = executable_path(compiler_value)
    driver = executable_path(driver_value)
    cc_value = os.environ.get("VITTE_CC", os.environ.get("CC", "cc"))
    cc_path = executable_path(cc_value)
    llvm_config = executable_path(args.llvm_config)
    if not compiler:
        fail(f"vittec is not executable: {compiler_value}; build it with make")
    if not driver:
        fail(f"vitte driver is not executable: {driver_value}; build it with make")
    if not cc_path:
        fail(f"C compiler was not found: {cc_value}")
    runtime_dir = root / "rt"
    runtime_sources = [runtime_dir / "vitte.c"]
    if (runtime_dir / "vitte_io.c").is_file():
        runtime_sources.append(runtime_dir / "vitte_io.c")
    if not runtime_sources[0].is_file():
        fail(f"hosted C runtime was not found: {runtime_sources[0]}")
    env = dict(os.environ, VITTE_ROOT=str(root))

    with tempfile.TemporaryDirectory(prefix="vitte-compiler-bench-") as temporary:
        work = Path(temporary)
        ir = work / "program.ll"
        obj = work / "program.o"
        linked_binary = work / "native-linked"
        compiler_samples: dict[str, list[float]] = {
            "frontendCheck": [],
            "frontendEmitLlvmIr": [],
            "llvmObjectEmission": [],
            "nativeLink": [],
            "fullBuild": [],
            "execute": [],
        }
        check_command = [compiler, "--check", "-M", str(root), str(source)]
        emit_command = [compiler, "--emit-llvm-ir", "-M", str(root), "-o", str(ir), str(source)]
        object_command = [compiler, "--emit-llvm-obj", "--entry-wrapper", "-M", str(root), "-o", str(obj), str(source)]

        def native_link_command(destination: Path) -> list[str]:
            return [cc_path, f"-I{runtime_dir}", str(obj),
                    *(str(path) for path in runtime_sources), "-lm", "-o", str(destination)]

        elapsed(check_command, root, env, args.timeout)
        elapsed(emit_command, root, env, args.timeout)
        elapsed(object_command, root, env, args.timeout)
        elapsed(native_link_command(linked_binary), root, env, args.timeout)
        warm_binary = work / "warmup-program"
        elapsed([driver, "build", "--output", str(warm_binary), str(source)], root, env, args.timeout)
        run([str(warm_binary)], root, env, args.timeout)

        last_binary_size = 0
        for iteration in range(args.iterations):
            compiler_samples["frontendCheck"].append(elapsed(check_command, root, env, args.timeout))
            compiler_samples["frontendEmitLlvmIr"].append(elapsed(emit_command, root, env, args.timeout))
            compiler_samples["llvmObjectEmission"].append(elapsed(object_command, root, env, args.timeout))
            compiler_samples["nativeLink"].append(elapsed(native_link_command(work / f"linked-{iteration}"), root, env, args.timeout))
            binary = work / f"program-{iteration}"
            compiler_samples["fullBuild"].append(
                elapsed([driver, "build", "--output", str(binary), str(source)], root, env, args.timeout)
            )
            last_binary_size = binary.stat().st_size

        measured_binary = work / f"program-{args.iterations - 1}"
        run([str(measured_binary)], root, env, args.timeout)
        for _ in range(args.iterations):
            compiler_samples["execute"].append(elapsed([str(measured_binary)], root, env, args.timeout))

        ir_size = ir.stat().st_size
        object_size = obj.stat().st_size

    report = {
        "schemaVersion": 1,
        "mode": "warm filesystem cache; supported LLVM fixture; executable warmed once before execution samples",
        "host": {
            "system": platform.system(),
            "release": platform.release(),
            "machine": platform.machine(),
            **host_hardware(),
        },
        "toolchain": {
            "vittec": display_path(Path(compiler), root),
            "vittecVersion": compiler_version(compiler, root, env),
            "llvmConfig": llvm_config,
            "llvmVersion": llvm_version(llvm_config),
            "cCompiler": cc_path,
            "cCompilerVersion": compiler_version(cc_path, root, env),
        },
        "fixture": {
            "path": display_path(source, root),
            "bytes": source.stat().st_size,
            "lines": len(source.read_text(encoding="utf-8").splitlines()),
        },
        "iterations": args.iterations,
        "warmupIterations": 1,
        "sizesBytes": {"llvmIr": ir_size, "llvmObject": object_size, "nativeExecutable": last_binary_size},
        "limitations": [
            "peak memory per process was not measured",
            "the fixture covers the current scalar/control-flow LLVM slice, not broad language conformance",
            "the native linker and runtime source compilation are measured together",
        ],
        "phases": {name: summarize(samples) for name, samples in compiler_samples.items()},
    }

    print("Vitte LLVM compiler baseline (warm; supported LLVM fixture)")
    print(f"Host: {report['host']['system']} {report['host']['release']} / {report['host']['machine']}")
    print(f"LLVM: {report['toolchain']['llvmVersion'] or 'not detected'}; fixture: {source.name} ({report['fixture']['lines']} lines, {report['fixture']['bytes']} bytes)")
    print(f"Iterations: {args.iterations} + 1 warm-up")
    print(f"{'Phase':<24} {'median ms':>12} {'p90 ms':>12} {'min ms':>12} {'max ms':>12}")
    for name, values in report["phases"].items():
        print(f"{name:<24} {values['medianSeconds'] * 1000:12.3f} {values['p90Seconds'] * 1000:12.3f} "
              f"{values['minimumSeconds'] * 1000:12.3f} {values['maximumSeconds'] * 1000:12.3f}")
    print(f"Generated sizes: LLVM IR {ir_size} B, LLVM object {object_size} B, executable {last_binary_size} B")
    print("Peak memory was not measured.")

    if args.json:
        destination = args.json if args.json.is_absolute() else root / args.json
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"JSON report: {destination}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
