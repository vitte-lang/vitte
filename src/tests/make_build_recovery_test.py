#!/usr/bin/env python3
"""Exercise generated dependencies, failed object builds, and stage logs."""

from __future__ import annotations

import os
import shlex
import signal
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
MAKE = shlex.split(os.environ.get("MAKE", "make"))
CC = shlex.split(os.environ.get("CC", "cc"))


def run(command: list[str], *, cwd: Path = ROOT, expected: int = 0) -> subprocess.CompletedProcess[str]:
    environment = os.environ.copy()
    environment["MAKEFLAGS"] = ""
    environment["MFLAGS"] = ""
    result = subprocess.run(
        command,
        cwd=cwd,
        env=environment,
        text=True,
        capture_output=True,
        timeout=180,
    )
    if result.returncode != expected:
        raise AssertionError(
            f"command returned {result.returncode}, expected {expected}: {command!r}\n"
            f"stdout={result.stdout!r}\nstderr={result.stderr!r}"
        )
    return result


def make_command(
    build: Path,
    target: Path,
    compiler: str | None = None,
    *,
    query: bool = False,
) -> list[str]:
    command = [*MAKE, "--no-print-directory", "-j1"]
    if query:
        command.append("-q")
    command.append(f"BUILD={build}")
    if compiler is not None:
        command.append(f"CC={compiler}")
    command.append(str(target))
    return command


def check_make_dependencies(build: Path) -> tuple[Path, bytes]:
    target = build / "obj" / "arena" / "arena.o"
    dependency = build / "dep" / "arena" / "arena.d"
    run(make_command(build, target))
    if not target.is_file() or not dependency.is_file():
        raise AssertionError("object build did not leave both the object and its dependency file")
    dependency_text = dependency.read_text(encoding="utf-8")
    header = ROOT / "src/bootstrap/arena/arena.h"
    if str(header.relative_to(ROOT)) not in dependency_text:
        raise AssertionError("generated dependency file omits arena.h")

    previous_object = target.read_bytes()
    original_stat = header.stat()
    try:
        # A future timestamp forces make to consider the included header while
        # preserving the file contents; restore the exact original times below.
        future = max(time.time_ns(), target.stat().st_mtime_ns) + 2_000_000_000
        os.utime(header, ns=(original_stat.st_atime_ns, future))
        run(make_command(build, target, query=True), expected=1)
        rebuilt = run(make_command(build, target))
        if "[CC] src/bootstrap/arena/arena.c" not in rebuilt.stdout:
            raise AssertionError("header change did not trigger recompilation of arena.c")
    finally:
        os.utime(
            header,
            ns=(original_stat.st_atime_ns, original_stat.st_mtime_ns),
        )
    return target, previous_object


def make_failing_compiler(real_compiler: list[str], path: Path) -> None:
    compiler_command = " ".join(shlex.quote(part) for part in real_compiler)
    path.write_text(
        "#!/bin/sh\n"
        "for argument do\n"
        "  if [ \"$argument\" = -c ]; then\n"
        "    output=\n"
        "    previous=\n"
        "    for item do\n"
        "      if [ \"$previous\" = -o ]; then output=$item; fi\n"
        "      previous=$item\n"
        "    done\n"
        "    printf 'partial object from failed compiler\\n' > \"$output\"\n"
        "    if [ \"${VITTE_TEST_INTERRUPT:-0}\" = 1 ]; then\n"
        "      printf '%s\\n' started > \"$VITTE_TEST_COMPILER_STARTED_FILE\"\n"
        "      while :; do sleep 1; done\n"
        "    fi\n"
        "    printf 'intentional compiler failure for recovery check\\n' >&2\n"
        "    exit 73\n"
        "  fi\n"
        "done\n"
        f"exec {compiler_command} \"$@\"\n",
        encoding="utf-8",
    )
    path.chmod(0o755)


def check_failed_object_recovery(
    build: Path,
    target: Path,
    previous_object: bytes,
    temporary: Path,
) -> None:
    real_compiler = CC or [shutil.which("clang") or "cc"]
    compiler_wrapper = temporary / "failing-cc"
    make_failing_compiler(real_compiler, compiler_wrapper)

    failed = run(
        make_command(build, target, str(compiler_wrapper)),
        expected=2,
    )
    failure_output = failed.stdout + failed.stderr
    if "[CC] src/bootstrap/arena/arena.c" not in failure_output:
        raise AssertionError("failed build did not identify the compiler phase")
    if "intentional compiler failure for recovery check" not in failure_output:
        raise AssertionError("failed build discarded the compiler's diagnostic output")
    if target.read_bytes() != previous_object:
        raise AssertionError("failed compilation replaced the last valid object")
    if list(target.parent.glob(target.name + ".tmp.*")):
        raise AssertionError("failed compilation left a partial object temporary")
    if list((build / "dep" / "arena").glob("arena.d.tmp.*")):
        raise AssertionError("failed compilation left a partial dependency temporary")

    recovered = run(make_command(build, target))
    if "[CC] src/bootstrap/arena/arena.c" not in recovered.stdout:
        raise AssertionError("normal compiler did not recover from the failed build")
    if not target.is_file():
        raise AssertionError("recovered object is missing")


def check_interrupted_object_recovery(
    build: Path,
    target: Path,
    temporary: Path,
) -> None:
    real_compiler = CC or [shutil.which("clang") or "cc"]
    compiler_wrapper = temporary / "interruptible-cc"
    started_file = temporary / "interruptible-cc.started"
    output_file = temporary / "interruptible-make.log"
    make_failing_compiler(real_compiler, compiler_wrapper)
    before_interrupt = target.read_bytes()

    environment = os.environ.copy()
    environment["MAKEFLAGS"] = ""
    environment["MFLAGS"] = ""
    environment["VITTE_TEST_INTERRUPT"] = "1"
    environment["VITTE_TEST_COMPILER_STARTED_FILE"] = str(started_file)
    with output_file.open("w", encoding="utf-8") as output:
        process = subprocess.Popen(
            make_command(build, target, str(compiler_wrapper)),
            cwd=ROOT,
            env=environment,
            text=True,
            stdout=output,
            stderr=subprocess.STDOUT,
            start_new_session=True,
        )
        deadline = time.monotonic() + 30.0
        while not started_file.exists() and process.poll() is None:
            if time.monotonic() >= deadline:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait(timeout=10)
                raise AssertionError("compiler did not reach its interruptible compile phase")
            time.sleep(0.05)

        if not started_file.exists():
            raise AssertionError(
                "make exited before the interruptible compiler started:\n"
                + output_file.read_text(encoding="utf-8")
            )

        os.killpg(process.pid, signal.SIGTERM)
        try:
            process.wait(timeout=15)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait(timeout=10)
            raise AssertionError("interrupted make process did not shut down")

    if process.returncode == 0:
        raise AssertionError("interrupted make command reported success")
    if target.read_bytes() != before_interrupt:
        raise AssertionError("interrupted compilation replaced the last valid object")
    if list(target.parent.glob(target.name + ".tmp.*")):
        raise AssertionError("interrupted compilation left a partial object temporary")
    if list((build / "dep" / "arena").glob("arena.d.tmp.*")):
        raise AssertionError("interrupted compilation left a partial dependency temporary")

    recovered = run(make_command(build, target))
    if "[CC] src/bootstrap/arena/arena.c" not in recovered.stdout:
        raise AssertionError("normal compiler did not resume after an interrupted build")


def check_selfhost_failure_log(temporary: Path) -> None:
    evidence = temporary / "selfhost-evidence"
    result = run(
        [
            str(ROOT / "scripts/run-selfhost-step.sh"),
            "--stage",
            "2",
            "--step",
            "intentional recovery failure",
            "--evidence-dir",
            str(evidence),
            "--reproduce",
            "make bootstrap-stage2",
            "--",
            "sh",
            "-c",
            "printf 'preserved tool diagnostic\\n' >&2; exit 23",
        ],
        expected=23,
    )
    output = result.stdout + result.stderr
    if "Stage 2 failed during intentional recovery failure (exit 23)" not in output:
        raise AssertionError("self-host failure did not report its failing stage and step")
    logs = list(evidence.glob("*.log"))
    manifest = evidence / "intentional-recovery-failure.txt"
    if len(logs) != 1 or "preserved tool diagnostic" not in logs[0].read_text(encoding="utf-8"):
        raise AssertionError("self-host failure did not preserve the tool output log")
    if not manifest.is_file() or "Result: FAILED (exit 23)" not in manifest.read_text(encoding="utf-8"):
        raise AssertionError("self-host failure evidence manifest is incomplete")


def main() -> int:
    if not MAKE or not CC:
        raise SystemExit("MAKE and CC must name installed tools")
    if shutil.which(MAKE[0]) is None or shutil.which(CC[0]) is None:
        raise SystemExit("make and the selected C compiler must be available")

    with tempfile.TemporaryDirectory(prefix="vitte-make-recovery-") as temporary_name:
        temporary = Path(temporary_name)
        build = temporary / "build"
        target, previous_object = check_make_dependencies(build)
        check_failed_object_recovery(build, target, previous_object, temporary)
        check_interrupted_object_recovery(build, target, temporary)
        check_selfhost_failure_log(temporary)

    print("Make dependency, failed-build recovery, and failure-log checks passed.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, subprocess.SubprocessError, AssertionError) as error:
        print(f"[make-build-recovery-test][error] {error}", file=sys.stderr)
        raise SystemExit(1)
