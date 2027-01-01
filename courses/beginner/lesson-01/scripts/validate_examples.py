# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
"""Compile, run, and compare the self-contained Lesson 1 programs."""

from __future__ import annotations

import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile


LESSON = pathlib.Path(os.environ["VITTE_LESSON_DIR"]).resolve()
COMPILER = os.environ["VITTE_COMPILER"]


def fail(message: str) -> None:
    print(f"FAIL: {message}", file=sys.stderr)


def check(source: pathlib.Path, workspace: pathlib.Path) -> bool:
    destination = workspace / "source file.vit"
    shutil.copyfile(source, destination)
    result = subprocess.run(
        [COMPILER, "check", str(destination)],
        cwd=workspace,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )
    if result.returncode != 0:
        fail(f"check rejected {source.relative_to(LESSON)}\n{result.stdout}{result.stderr}")
        return False
    return True


def run_and_compare(
    source: pathlib.Path, expected: str, workspace: pathlib.Path, label: str
) -> bool:
    destination = workspace / "source file.vit"
    shutil.copyfile(source, destination)
    result = subprocess.run(
        [COMPILER, "run", str(destination)],
        cwd=workspace,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )
    if result.returncode != 0:
        fail(f"run failed for {label}\n{result.stdout}{result.stderr}")
        return False
    if result.stdout != expected:
        fail(
            f"stdout mismatch for {label}\n"
            f"expected: {expected!r}\nactual:   {result.stdout!r}"
        )
        return False
    return True


def main() -> int:
    try:
        version = subprocess.run(
            [COMPILER, "--version"], text=True, capture_output=True, check=True
        ).stdout.strip()
    except (OSError, subprocess.CalledProcessError) as error:
        fail(f"cannot start compiler {COMPILER!r}: {error}")
        return 2
    print(f"Compiler: {version}")

    passed = 0
    failed = 0
    examples = sorted((LESSON / "examples").glob("*.vit"))
    starters = sorted((LESSON / "exercises").glob("[0-9][0-9]-*.vit"))
    solutions = sorted((LESSON / "solutions").glob("[0-9][0-9]-*.vit"))
    if not examples or not starters or not solutions:
        fail("examples, exercise starters, or solutions are missing")
        return 2

    with tempfile.TemporaryDirectory(prefix="vitte lesson 01 ") as temporary:
        workspace = pathlib.Path(temporary)
        for source in examples:
            expected_path = LESSON / "expected-output" / f"{source.stem}.txt"
            if not expected_path.is_file():
                fail(f"missing expected output: {expected_path.relative_to(LESSON)}")
                failed += 1
                continue
            ok = check(source, workspace)
            if ok:
                ok = run_and_compare(
                    source,
                    expected_path.read_text(encoding="utf-8"),
                    workspace,
                    source.name,
                )
            passed += int(ok)
            failed += int(not ok)

        for source in starters:
            ok = check(source, workspace)
            passed += int(ok)
            failed += int(not ok)

        for source in sorted((LESSON / "negative").glob("*.vit")):
            destination = workspace / "source file.vit"
            shutil.copyfile(source, destination)
            result = subprocess.run(
                [COMPILER, "check", str(destination)],
                cwd=workspace,
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )
            expected_code = (
                "E0103" if source.stem == "unclosed-string" else "E0401"
            )
            output = result.stdout + result.stderr
            ok = result.returncode != 0 and f"error[{expected_code}]" in output
            if not ok:
                fail(
                    f"expected compiler rejection {expected_code} for "
                    f"{source.name}; exit={result.returncode}\n{output}"
                )
            passed += int(ok)
            failed += int(not ok)

        for source in solutions:
            expected_path = LESSON / "expected-output" / f"solutions-{source.stem}.txt"
            if not expected_path.is_file():
                fail(f"missing expected output: {expected_path.relative_to(LESSON)}")
                failed += 1
                continue
            ok = check(source, workspace)
            if ok:
                ok = run_and_compare(
                    source,
                    expected_path.read_text(encoding="utf-8"),
                    workspace,
                    f"solution {source.name}",
                )
            passed += int(ok)
            failed += int(not ok)

        cases = json.loads(
            (LESSON / "exercises" / "boundary-cases.json").read_text(encoding="utf-8")
        )
        for index, case in enumerate(cases, start=1):
            source = LESSON / "solutions" / case["solution"]
            original = source.read_text(encoding="utf-8")
            if original.count(case["needle"]) != 1:
                fail(f"boundary case {index}: replacement marker must occur exactly once")
                failed += 1
                continue
            destination = workspace / "source file.vit"
            destination.write_text(
                original.replace(case["needle"], case["replacement"], 1),
                encoding="utf-8",
            )
            check_result = subprocess.run(
                [COMPILER, "check", str(destination)],
                cwd=workspace,
                text=True,
                capture_output=True,
                check=False,
            )
            if check_result.returncode != 0:
                fail(f"boundary case {index} did not compile\n{check_result.stdout}{check_result.stderr}")
                failed += 1
                continue
            run_result = subprocess.run(
                [COMPILER, "run", str(destination)],
                cwd=workspace,
                text=True,
                capture_output=True,
                check=False,
            )
            if run_result.returncode != 0:
                fail(f"boundary case {index} did not run\n{run_result.stdout}{run_result.stderr}")
                failed += 1
                continue
            if run_result.stdout != case["expected"]:
                fail(
                    f"boundary case {index} stdout mismatch: "
                    f"expected {case['expected']!r}, got {run_result.stdout!r}"
                )
                failed += 1
                continue
            passed += 1

    print(f"Lesson 1 validation: {passed} passed, {failed} failed")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
