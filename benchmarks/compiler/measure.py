#!/usr/bin/env python3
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


def default_target() -> str:
    machine = platform.machine().lower()
    system = platform.system()
    if system == "Darwin":
        if machine in {"arm64", "aarch64"}:
            return "arm64_apple"
        if machine in {"x86_64", "amd64"}:
            return "amd64_apple"
    if system == "Linux":
        if machine in {"arm64", "aarch64"}:
            return "arm64"
        if machine in {"x86_64", "amd64"}:
            return "amd64_sysv"
    if system in {"FreeBSD", "NetBSD", "OpenBSD", "DragonFly"}:
        if machine in {"arm64", "aarch64"}:
            return "arm64"
        if machine in {"x86_64", "amd64"}:
            return "amd64_sysv"
    fail(f"cannot infer a QBE target for {system}/{machine}; pass --qbe-target")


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


def qbe_package_version(qbe_path: str) -> tuple[str | None, str]:
    binary = Path(qbe_path).resolve()
    brew_prefix = command_output(["brew", "--prefix", "qbe"]) if shutil.which("brew") else None
    if brew_prefix:
        try:
            binary.relative_to(Path(brew_prefix).resolve())
        except ValueError:
            pass
        else:
            output = command_output(["brew", "list", "--versions", "qbe"])
            if output:
                parts = output.split()
                if len(parts) >= 2:
                    return parts[-1], "brew"

    if shutil.which("dpkg-query"):
        owner = command_output(["dpkg-query", "-S", str(binary)])
        if owner and ": " in owner:
            package = owner.split(": ", 1)[0].split(":", 1)[0]
            version = command_output(["dpkg-query", "-W", "-f=${Version}", package])
            if version:
                return version, "dpkg"

    if shutil.which("rpm"):
        version = command_output(["rpm", "-q", "--qf", "%{VERSION}-%{RELEASE}", "-f", str(binary)])
        if version and not version.startswith("file "):
            return version, "rpm"

    if shutil.which("pacman"):
        owner = command_output(["pacman", "-Qo", str(binary)])
        if owner and " is owned by " in owner:
            return owner.rsplit(" is owned by ", 1)[1].split()[-1], "pacman"

    if shutil.which("apk"):
        owner = command_output(["apk", "info", "--who-owns", str(binary)])
        if owner and " is owned by " in owner:
            return owner.rsplit(" is owned by ", 1)[1].strip(), "apk"
    return None, "unavailable; QBE's command-line interface has no version option"


def main() -> int:
    default_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=default_root)
    parser.add_argument("--source", type=Path, default=Path("tests/vitte/native.vit"))
    parser.add_argument("--iterations", type=int, default=11,
                        help="measured repetitions per phase after one warm-up (default: 11)")
    parser.add_argument("--qbe-target", default=None)
    parser.add_argument("--json", type=Path, default=None,
                        help="also write the raw measurements and metadata as JSON")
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
    qbe = os.environ.get("VITTE_QBE", os.environ.get("QBE", "qbe"))
    qbe_path = executable_path(qbe)
    cc_value = os.environ.get("VITTE_CC", os.environ.get("CC", "cc"))
    cc_path = executable_path(cc_value)
    if not compiler:
        fail(f"vittec is not executable: {compiler_value}; build it with make")
    if not driver:
        fail(f"vitte driver is not executable: {driver_value}; build it with make")
    if not qbe_path:
        fail(f"QBE was not found: {qbe}")
    if not cc_path:
        fail(f"C compiler was not found: {cc_value}")
    runtime_dir = root / "rt"
    runtime_sources = [runtime_dir / "vitte.c"]
    if (runtime_dir / "vitte_io.c").is_file():
        runtime_sources.append(runtime_dir / "vitte_io.c")
    if not runtime_sources[0].is_file():
        fail(f"hosted C runtime was not found: {runtime_sources[0]}")
    target = args.qbe_target or os.environ.get("VITTE_QBE_TARGET") or default_target()
    qbe_version, qbe_version_source = qbe_package_version(qbe_path)
    env = dict(os.environ, VITTE_ROOT=str(root))

    with tempfile.TemporaryDirectory(prefix="vitte-compiler-bench-") as temporary:
        work = Path(temporary)
        ir = work / "program.ssa"
        assembly = work / "program.s"
        compiler_samples: dict[str, list[float]] = {
            "frontendCheck": [],
            "frontendEmitQbeIl": [],
            "qbeToAssembly": [],
            "nativeCompileAndLink": [],
            "fullBuild": [],
            "execute": [],
        }

        check_command = [compiler, "--check", "-M", str(root), str(source)]
        emit_command = [compiler, "--emit-ir", "-M", str(root), "-o", str(ir), str(source)]
        qbe_command = [qbe_path, "-t", target, "-o", str(assembly), str(ir)]

        native_assembly = work / "native.s"
        linked_binary = work / "native-linked"

        def prepare_native_assembly() -> None:
            generated = assembly.read_text(encoding="utf-8")
            if platform.system() == "Darwin":
                generated = re.sub(r'^\.section "\.data\.[^"]*"$',
                                   ".section __DATA,__data", generated, flags=re.MULTILINE)
                generated = re.sub(r'^\.section "\.bss\.[^"]*"$',
                                   ".section __DATA,__data", generated, flags=re.MULTILINE)
                generated = re.sub(r'^\.section "\.text\.[^"]*","ax"$',
                                   ".section __TEXT,__text,regular,pure_instructions", generated, flags=re.MULTILINE)
                generated = re.sub(r'^\.section "\.init_array"$',
                                   ".section __DATA,__mod_init_func", generated, flags=re.MULTILINE)
                generated = re.sub(r'^\.section "\.fini_array"$',
                                   ".section __DATA,__mod_term_func", generated, flags=re.MULTILINE)
                generated = re.sub(r'^\.section "\.test_array","aw"$',
                                   ".section __DATA,__vitte_tests", generated, flags=re.MULTILINE)
            native_assembly.write_text(generated, encoding="utf-8")

        def native_link_command() -> list[str]:
            return [cc_path, f"-I{runtime_dir}", str(native_assembly),
                    *(str(path) for path in runtime_sources), "-lm", "-o", str(linked_binary)]

        # Warm the same code paths and filesystem cache before recording samples.
        elapsed(check_command, root, env, args.timeout)
        elapsed(emit_command, root, env, args.timeout)
        elapsed(qbe_command, root, env, args.timeout)
        prepare_native_assembly()
        elapsed(native_link_command(), root, env, args.timeout)
        warm_binary = work / "warmup-program"
        elapsed([driver, "build", "--output", str(warm_binary), str(source)], root, env, args.timeout)
        run([str(warm_binary)], root, env, args.timeout)

        last_binary_size = 0
        for iteration in range(args.iterations):
            compiler_samples["frontendCheck"].append(elapsed(check_command, root, env, args.timeout))
            compiler_samples["frontendEmitQbeIl"].append(elapsed(emit_command, root, env, args.timeout))
            compiler_samples["qbeToAssembly"].append(elapsed(qbe_command, root, env, args.timeout))
            prepare_native_assembly()
            compiler_samples["nativeCompileAndLink"].append(
                elapsed(native_link_command(), root, env, args.timeout)
            )
            binary = work / f"program-{iteration}"
            compiler_samples["fullBuild"].append(
                elapsed([driver, "build", "--output", str(binary), str(source)], root, env, args.timeout)
            )
            last_binary_size = binary.stat().st_size

        # Reuse the same executable for the execution samples. On macOS, the
        # first launch of each newly generated binary can include code-signing
        # and Gatekeeper validation; that is not steady-state runtime cost.
        measured_binary = work / f"program-{args.iterations - 1}"
        run([str(measured_binary)], root, env, args.timeout)
        for _ in range(args.iterations):
            compiler_samples["execute"].append(elapsed([str(measured_binary)], root, env, args.timeout))

        ir_size = ir.stat().st_size
        assembly_size = assembly.stat().st_size

    report = {
        "schemaVersion": 1,
        "mode": "warm filesystem cache; executable warmed once before execution samples; no Vitte optimization level exists yet",
        "host": {
            "system": platform.system(),
            "release": platform.release(),
            "machine": platform.machine(),
            **host_hardware(),
        },
        "toolchain": {
            "vittec": display_path(Path(compiler), root),
            "vittecVersion": compiler_version(compiler, root, env),
            "qbe": qbe_path,
            "qbeTarget": target,
            "qbeVersion": qbe_version,
            "qbeVersionNote": qbe_version_source,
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
        "sizesBytes": {
            "qbeIl": ir_size,
            "qbeAssembly": assembly_size,
            "dynamicallyLinkedExecutable": last_binary_size,
        },
        "limitations": [
            "peak memory per process was not measured",
            "the executable-size measurement is one dynamically linked host build",
            "linker and C compiler phases are not timed separately",
            "no -O0/-O1/-O2/-O3/-Os/-Oz controls exist in the native Vitte driver",
        ],
        "phases": {name: summarize(samples) for name, samples in compiler_samples.items()},
    }

    print("Vitte compiler baseline (warm; no Vitte -O level)")
    print(f"Host: {report['host']['system']} {report['host']['release']} / {report['host']['machine']}")
    print(f"QBE target: {target}; fixture: {source.name} ({report['fixture']['lines']} lines, {report['fixture']['bytes']} bytes)")
    print(f"Iterations: {args.iterations} + 1 warm-up")
    print(f"{'Phase':<24} {'median ms':>12} {'p90 ms':>12} {'min ms':>12} {'max ms':>12}")
    for name, values in report["phases"].items():
        print(f"{name:<24} {values['medianSeconds'] * 1000:12.3f} {values['p90Seconds'] * 1000:12.3f} "
              f"{values['minimumSeconds'] * 1000:12.3f} {values['maximumSeconds'] * 1000:12.3f}")
    print(f"Generated sizes: QBE IL {ir_size} B, assembly {assembly_size} B, executable {last_binary_size} B")
    print("Peak memory and linker-only timings were not measured.")

    if args.json:
        destination = args.json if args.json.is_absolute() else root / args.json
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"JSON report: {destination}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
