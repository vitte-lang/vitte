#!/usr/bin/env python3
"""Run Vitte's existing test suites and preserve a machine-readable report.

This deliberately reports suite invocations, not individual assertions hidden
inside shell scripts. The scripts remain the source of truth for their cases.
"""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import os
import platform
import random
import shutil
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from html import escape
from dataclasses import asdict, dataclass, replace
from datetime import datetime, timezone
from pathlib import Path
from typing import Sequence


@dataclass
class Suite:
    name: str
    command: list[str]
    env: dict[str, str]
    requires_qbe: bool = False
    status: str = "PENDING"
    duration_seconds: float = 0.0
    exit_code: int | None = None
    reason: str = ""
    log: str = ""
    expected_failure: bool = False


def classify_returncode(returncode: int) -> str:
    if returncode == 0:
        return "PASS"
    if returncode < 0:
        return "CRASH"
    # Shell scripts encode signal termination as 128 + signal number.
    if 128 < returncode <= 192:
        return "CRASH"
    return "FAIL"


def apply_expected_failure(status: str, expected: bool) -> str:
    if not expected or status == "SKIP":
        return status
    return "XPASS" if status == "PASS" else "XFAIL"


def junit_xml(suites: Sequence[Suite], started: str, duration: float) -> str:
    testsuite = ET.Element(
        "testsuite",
        {
            "name": "Vitte test suites",
            "tests": str(len(suites)),
            "failures": str(sum(s.status in {"FAIL", "CRASH", "TIMEOUT", "ERROR", "XPASS"} for s in suites)),
            "skipped": str(sum(s.status in {"SKIP", "XFAIL"} for s in suites)),
            "time": f"{duration:.3f}",
            "timestamp": started,
        },
    )
    for suite in suites:
        case = ET.SubElement(
            testsuite,
            "testcase",
            {"classname": "vitte.infrastructure", "name": suite.name, "time": f"{suite.duration_seconds:.3f}"},
        )
        if suite.status in {"SKIP", "XFAIL"}:
            message = suite.reason or ("expected failure" if suite.status == "XFAIL" else "not available")
            ET.SubElement(case, "skipped", {"message": message})
        elif suite.status not in {"PASS", "XFAIL"}:
            failure = ET.SubElement(case, "failure", {"message": suite.reason or suite.status, "type": suite.status})
            failure.text = f"exit_code={suite.exit_code}; log={suite.log}"
    return ET.tostring(testsuite, encoding="unicode", xml_declaration=True)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--timeout", type=float, default=float(os.environ.get("VITTE_TEST_TIMEOUT", "600")))
    parser.add_argument("--seed", type=int, default=int(os.environ.get("VITTE_TEST_SEED", "20261217")))
    parser.add_argument("--repeat", type=int, default=1, help="Repeat selected suites this many times")
    parser.add_argument("--random-order", action="store_true", help="Shuffle suite order reproducibly with --seed")
    parser.add_argument("--report-dir", type=Path, default=None)
    parser.add_argument("--format", choices=("text", "markdown", "json", "junit", "html"), default=None)
    parser.add_argument("--filter", default="", help="Run only suite names containing this substring")
    parser.add_argument("--fail-fast", action="store_true", help="Mark later suites skipped after a failure")
    parser.add_argument("--jobs", type=int, default=1, help="Number of independent suites to run concurrently")
    parser.add_argument("--list", action="store_true", help="List suite names without running them")
    parser.add_argument("--quiet", action="store_true", help="Print only the final summary and report location")
    parser.add_argument("--verbose", action="store_true", help="Print captured output for successful suites")
    parser.add_argument("--qbe", default=os.environ.get("QBE", "qbe"))
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    parser.add_argument("--compiler", default=".bin/vittec")
    parser.add_argument("--driver", default=".bin/vitte")
    parser.add_argument("--lexer-test", default=".bin/vitte-lexer-test")
    parser.add_argument("--parser-test", default=".bin/vitte-parser-test")
    parser.add_argument("--runtime-test", default=".bin/vitte-runtime-test")
    parser.add_argument("--memory-runtime-test", default=".bin/vitte-memory-runtime-test")
    parser.add_argument("--lsp", default=".bin/vitte-lsp")
    parser.add_argument("--formatter", default=".bin/vitte-fmt")
    parser.add_argument("--debugger", default=".bin/vitte-dbg")
    parser.add_argument("--build-status", type=int, default=None, help="Exit status of the clean build performed by make check")
    parser.add_argument("--build-log", default=".cache/test-reports/build.log")
    parser.add_argument("paths", nargs="*", help="Optional test subtree: tests/, tests/vitte/, tests/memory/, etc.")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    # Machine-readable stdout contains only the requested document. Suite
    # progress and captured output remain available in the report files.
    if args.format:
        args.quiet = True
    root = args.root.resolve()
    report_dir = (args.report_dir or root / ".cache/test-reports").resolve()
    report_dir.mkdir(parents=True, exist_ok=True)
    log_dir = report_dir / "logs"
    log_dir.mkdir(parents=True, exist_ok=True)

    def path(value: str) -> str:
        candidate = Path(value)
        return str((root / candidate).resolve()) if not candidate.is_absolute() else str(candidate)

    compiler, driver = path(args.compiler), path(args.driver)
    lexer, parser_test = path(args.lexer_test), path(args.parser_test)
    runtime, memory_runtime = path(args.runtime_test), path(args.memory_runtime_test)
    lsp = path(args.lsp)
    formatter = path(args.formatter)
    debugger = path(args.debugger)
    qbe = shutil.which(args.qbe)
    cc = shutil.which(args.cc) or args.cc
    try:
        version_result = subprocess.run([cc, "--version"], capture_output=True, text=True, timeout=5, check=False)
        c_compiler_version = (version_result.stdout or version_result.stderr).splitlines()[0]
    except (OSError, subprocess.TimeoutExpired, IndexError):
        c_compiler_version = "unknown"
    common_env = {
        "VITTE_ROOT": str(root),
        "VITTEC": compiler,
        "QBE": qbe or args.qbe,
        "VITTE_QBE": qbe or args.qbe,
        "CC": cc,
        "UBSAN_OPTIONS": (os.environ.get("UBSAN_OPTIONS", "") + ":halt_on_error=1").lstrip(":"),
    }
    suites = [
        Suite("test-runner", [sys.executable, "tests/infrastructure/test_runner.py"], common_env),
        Suite("cli-python", [sys.executable, "tests/test_vitte_cli.py"], common_env),
        Suite(
            "fuzz-smoke",
            [sys.executable, "tests/infrastructure/fuzz_smoke.py", compiler, "--seed", str(args.seed), "--root", str(root)],
            common_env,
        ),
        Suite("runtime-c", [runtime], {"VITTE_RUNTIME_TEST_ENV": "present", **common_env}),
        Suite("memory-runtime-c", [memory_runtime], common_env),
        Suite("lexer-c", [lexer], common_env),
        Suite("parser", ["sh", "tests/parser/run", parser_test], common_env),
        Suite("diagnostics", ["sh", "tests/diagnostics/run", compiler], common_env),
        Suite("core", ["sh", "tests/core/run", driver], common_env, requires_qbe=True),
        Suite("semantic", ["sh", "tests/semantic/run", compiler], common_env),
        Suite("compiler-language", ["sh", "tests/vitte/run", compiler], common_env),
        Suite("cli", ["sh", "tests/cli/run", compiler], common_env),
        Suite("package-manager", [sys.executable, "tests/package_manager/run.py"], common_env, requires_qbe=True),
        Suite("lsp", [sys.executable, "tests/lsp/run.py", lsp, compiler], common_env),
        Suite("formatter", [sys.executable, "tests/formatter/run.py", formatter, driver], common_env),
        Suite("debugger", [sys.executable, "tests/debugger/run.py", debugger, driver], common_env, requires_qbe=True),
        Suite("editor-tools", [sys.executable, "editors/tests/test_tools.py"], common_env),
        Suite("qbe-native", ["sh", "tests/vitte/native", driver], common_env, requires_qbe=True),
        Suite("ffi", [sys.executable, "tests/ffi/run.py", driver, cc], common_env, requires_qbe=True),
        Suite("stdlib", ["sh", "tests/stdlib/run", driver], common_env, requires_qbe=True),
        Suite("memory-vitte", ["sh", "tests/memory/run", driver], common_env, requires_qbe=True),
    ]
    if args.build_status is not None:
        build_log = Path(args.build_log)
        if not build_log.is_absolute():
            build_log = root / build_log
        suites.insert(
            0,
            Suite(
                "build",
                [],
                {},
                status="PASS" if args.build_status == 0 else "FAIL",
                exit_code=args.build_status,
                reason="" if args.build_status == 0 else f"make build returned {args.build_status}",
                log=str(build_log.relative_to(report_dir)) if build_log.is_relative_to(report_dir) else str(build_log),
            ),
        )
    filter_terms = [item.strip().lower() for item in args.filter.split(",") if item.strip()]
    if filter_terms:
        suites = [suite for suite in suites if any(term in suite.name.lower() for term in filter_terms)]
    if len(args.paths) > 1:
        print("Use at most one test subtree path", file=sys.stderr)
        return 2
    if args.paths:
        requested = Path(args.paths[0]).resolve()
        tests_root = (root / "tests").resolve()
        try:
            relative = requested.relative_to(tests_root)
        except ValueError:
            print(f"Test path must be inside {tests_root}: {requested}", file=sys.stderr)
            return 2
        if not requested.exists() or not (requested.is_dir() or requested.is_file()):
            print(f"Test path does not exist: {requested}", file=sys.stderr)
            return 2
        if relative.parts:
            category = relative.parts[0].lower()
            categories = {
                "infrastructure": "test-runner,fuzz-smoke",
                "lexer": "lexer-c",
                "parser": "parser",
                "diagnostics": "diagnostics",
                "semantic": "semantic",
                "cli": "cli,cli-python",
                "package_manager": "package-manager",
                "lsp": "lsp",
                "formatter": "formatter",
                "debugger": "debugger",
                "memory": "memory-runtime-c,memory-vitte",
                "ffi": "ffi",
                "stdlib": "stdlib",
                "runtime": "runtime-c,memory-runtime-c",
                "vitte": "semantic,compiler-language,qbe-native,stdlib,memory-vitte",
            }
            category_filter = categories.get(category)
            if category_filter:
                terms = [term for term in category_filter.split(",")]
                suites = [suite for suite in suites if any(term == suite.name for term in terms)]
    if not suites:
        print(f"No test suites match filter: {args.filter}", file=sys.stderr)
        return 2
    if args.repeat < 1 or args.timeout <= 0:
        print("--repeat and --timeout must be positive", file=sys.stderr)
        return 2
    if args.repeat > 1:
        build_suites = [suite for suite in suites if suite.name == "build"]
        repeated = [suite for suite in suites if suite.name != "build"]
        suites = build_suites + [
            suite if repeat_index == 1 else replace(suite, name=f"{suite.name} (repeat {repeat_index})")
            for repeat_index in range(1, args.repeat + 1)
            for suite in repeated
        ]
    if args.random_order:
        build_suites = [suite for suite in suites if suite.name == "build"]
        shuffled = [suite for suite in suites if suite.name != "build"]
        random.Random(args.seed).shuffle(shuffled)
        suites = build_suites + shuffled
    if args.jobs < 1:
        print("--jobs must be at least 1", file=sys.stderr)
        return 2
    if args.fail_fast and args.jobs != 1:
        print("--fail-fast requires --jobs 1 so later suites can be reliably withheld", file=sys.stderr)
        return 2
    if args.list:
        for suite in suites:
            print(suite.name)
        return 0
    if args.format:
        args.quiet = True

    started_at = datetime.now(timezone.utc).isoformat(timespec="seconds")
    wall_start = time.monotonic()
    failed = False
    executable_suites: list[tuple[int, Suite, Path]] = []
    for index, suite in enumerate(suites, start=1):
        log_path = log_dir / f"{index:02d}-{suite.name}.log"
        if suite.name != "build":
            suite.log = str(log_path.relative_to(report_dir))
        elif not (report_dir / suite.log).exists():
            suite.status, suite.reason = "ERROR", "build log is missing"
        if suite.status != "PENDING":
            if suite.name == "build" and (report_dir / suite.log).exists():
                print((report_dir / suite.log).read_text(encoding="utf-8", errors="replace"), end="")
            if not args.quiet:
                print(f"{suite.status:5} {suite.name}" + (f": {suite.reason}" if suite.reason else ""))
            if suite.status not in {"PASS", "SKIP", "XFAIL"}:
                failed = True
            continue
        if args.fail_fast and failed:
            suite.status, suite.reason = "SKIP", "not run after --fail-fast failure"
            if not args.quiet:
                print(f"SKIP  {suite.name}: {suite.reason}")
            continue
        if suite.requires_qbe and not qbe:
            suite.status, suite.reason = "SKIP", f"QBE executable not found ({args.qbe})"
            if not args.quiet:
                print(f"SKIP  {suite.name}: {suite.reason}")
            continue
        missing = [command for command in suite.command if command.startswith("/") and not Path(command).exists()]
        if missing:
            suite.status, suite.reason = "ERROR", f"required executable missing: {', '.join(missing)}"
            failed = True
            if not args.quiet:
                print(f"ERROR {suite.name}: {suite.reason}")
            log_path.write_text(suite.reason + "\n", encoding="utf-8")
            failed = True
            continue
        executable_suites.append((index, suite, log_path))

    def execute(suite: Suite, log_path: Path) -> bytes:
        env = os.environ.copy()
        env.update(suite.env)
        before = time.monotonic()
        try:
            completed = subprocess.run(
                suite.command, cwd=root, env=env,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                timeout=args.timeout, check=False,
            )
            suite.exit_code = completed.returncode
            suite.status = apply_expected_failure(classify_returncode(completed.returncode), suite.expected_failure)
            output = completed.stdout
            suite.reason = "" if suite.status == "PASS" else f"process returned {completed.returncode}"
        except subprocess.TimeoutExpired as error:
            suite.status, suite.reason = "TIMEOUT", f"exceeded {args.timeout:g}s timeout"
            suite.exit_code = None
            output = (error.stdout or b"") + (error.stderr or b"")
        except OSError as error:
            suite.status, suite.reason = "ERROR", f"could not start suite: {error}"
            suite.exit_code = None
            output = str(error).encode("utf-8", errors="replace")
        suite.duration_seconds = time.monotonic() - before
        log_path.write_bytes(output)
        return output

    outputs: dict[str, bytes] = {}
    if not args.quiet and args.jobs > 1:
        for _, suite, _ in executable_suites:
            print(f"RUN   {suite.name}")
    if args.jobs == 1:
        for _, suite, log_path in executable_suites:
            if args.fail_fast and failed:
                suite.status, suite.reason = "SKIP", "not run after --fail-fast failure"
                if not args.quiet:
                    print(f"SKIP  {suite.name}: {suite.reason}")
                continue
            if not args.quiet:
                print(f"RUN   {suite.name}")
            outputs[suite.name] = execute(suite, log_path)
            if suite.status not in {"PASS", "SKIP", "XFAIL"}:
                failed = True
    else:
        with ThreadPoolExecutor(max_workers=args.jobs, thread_name_prefix="vitte-test") as pool:
            futures = {pool.submit(execute, suite, log_path): suite for _, suite, log_path in executable_suites}
            for future in as_completed(futures):
                suite = futures[future]
                outputs[suite.name] = future.result()
                if suite.status not in {"PASS", "SKIP", "XFAIL"}:
                    failed = True

    for _, suite, _ in executable_suites:
        output = outputs.get(suite.name, b"")
        if suite.status == "PASS":
            if not args.quiet:
                print(f"PASS  {suite.name} ({suite.duration_seconds:.2f}s)")
            if args.verbose and output:
                print(output.decode("utf-8", errors="replace"))
        elif suite.status == "XFAIL":
            if not args.quiet:
                print(f"XFAIL {suite.name} ({suite.duration_seconds:.2f}s)")
        else:
            if not args.quiet:
                print(f"{suite.status:5} {suite.name}: {suite.reason} (log: {suite.log})")
            if output and not args.quiet:
                print(output.decode("utf-8", errors="replace")[-4000:])

    duration = time.monotonic() - wall_start
    counts = {name: sum(s.status == name for s in suites) for name in ("PASS", "FAIL", "SKIP", "XFAIL", "XPASS", "TIMEOUT", "CRASH", "ERROR")}
    report = {
        "schemaVersion": 1,
        "startedAt": started_at,
        "durationSeconds": round(duration, 3),
        "platform": platform.platform(),
        "system": platform.system(),
        "architecture": platform.machine(),
        "python": platform.python_version(),
        "vitteVersion": (root / "VERSION").read_text(encoding="utf-8").strip() if (root / "VERSION").exists() else "unknown",
        "compiler": compiler,
        "cCompiler": cc,
        "cCompilerVersion": c_compiler_version,
        "qbe": qbe,
        "qbeVersion": None,
        "counts": counts,
        "accountingNote": "Counts are suite invocations; individual assertions inside legacy shell suites are not independently enumerated.",
        "suites": [asdict(suite) for suite in suites],
    }
    (report_dir / "report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    (report_dir / "junit.xml").write_text(junit_xml(suites, started_at, duration) + "\n", encoding="utf-8")
    lines = [
        "# Vitte test report",
        "",
        f"- Started: `{started_at}`",
        f"- Platform: `{report['platform']}` ({report['architecture']})",
        f"- Vitte version: `{report['vitteVersion']}`",
        f"- QBE: `{qbe or 'unavailable'}`",
        f"- Duration: {duration:.2f}s",
        f"- Suite invocations: {len(suites)} (legacy scripts do not expose per-assertion counts)",
        "",
        "| Status | Suites |",
        "| --- | ---: |",
    ]
    lines.extend(f"| {status} | {counts[status]} |" for status in counts)
    lines.extend(["", "| Suite | Status | Duration | Log |", "| --- | --- | ---: | --- |"])
    lines.extend(f"| {s.name} | {s.status} | {s.duration_seconds:.2f}s | `{s.log}` |" for s in suites)
    lines.extend(["", "Skipped suites are not counted as passes. See `report.json` and `junit.xml` for machine-readable details."])
    (report_dir / "report.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    text_report = [
        "Vitte test report",
        f"Started: {started_at}",
        f"Platform: {report['platform']} ({report['architecture']})",
        f"Version: {report['vitteVersion']}",
        f"QBE: {qbe or 'unavailable; version not exposed by the CLI'}",
        f"Duration: {duration:.2f}s",
        f"Suite invocations: {len(suites)}; PASS {counts['PASS']}; FAIL {counts['FAIL']}; SKIP {counts['SKIP']}; XFAIL {counts['XFAIL']}; XPASS {counts['XPASS']}; TIMEOUT {counts['TIMEOUT']}; CRASH {counts['CRASH']}; ERROR {counts['ERROR']}",
        "Individual assertions inside legacy shell suites are not independently enumerated.",
        "",
    ]
    text_report.extend(f"{s.status:7} {s.name} ({s.duration_seconds:.2f}s) {s.reason}".rstrip() for s in suites)
    (report_dir / "report.txt").write_text("\n".join(text_report) + "\n", encoding="utf-8")
    html_rows = "\n".join(
        "<tr><td>{}</td><td class=\"{}\">{}</td><td>{:.2f}s</td><td><a href=\"{}\">log</a></td></tr>".format(
            escape(s.name), escape(s.status.lower()), escape(s.status), s.duration_seconds, escape(s.log)
        )
        for s in suites
    )
    html_report = """<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Vitte test report</title>
<style>body{{font:16px system-ui,sans-serif;max-width:1000px;margin:2rem auto;padding:0 1rem;color:#222}}table{{border-collapse:collapse;width:100%}}th,td{{text-align:left;padding:.55rem;border-bottom:1px solid #ddd}}.pass{{color:#176b32}}.fail,.crash,.timeout,.error{{color:#a11616}}.skip{{color:#805600}}code{{overflow-wrap:anywhere}}</style>
<h1>Vitte test report</h1>
<p>Started: <code>{started}</code> · Platform: <code>{platform}</code> · Architecture: <code>{architecture}</code> · Version: <code>{version}</code> · Duration: {duration:.2f}s</p>
<p>Suite invocations: {suite_count}; PASS {passed}, FAIL {failed}, SKIP {skipped}, XFAIL {xfail}, XPASS {xpass}, TIMEOUT {timeout}, CRASH {crash}, ERROR {error}. Individual shell assertions are not separately counted.</p>
<table><thead><tr><th>Suite</th><th>Status</th><th>Duration</th><th>Log</th></tr></thead><tbody>{rows}</tbody></table>
</html>
""".format(
        started=escape(started_at), platform=escape(report["platform"]), architecture=escape(report["architecture"]),
        version=escape(report["vitteVersion"]), duration=duration, suite_count=len(suites), passed=counts["PASS"],
        failed=counts["FAIL"], skipped=counts["SKIP"], timeout=counts["TIMEOUT"], crash=counts["CRASH"],
        xfail=counts["XFAIL"], xpass=counts["XPASS"], error=counts["ERROR"], rows=html_rows,
    )
    (report_dir / "report.html").write_text(html_report, encoding="utf-8")
    if args.format:
        selected = {
            "text": report_dir / "report.txt",
            "markdown": report_dir / "report.md",
            "json": report_dir / "report.json",
            "junit": report_dir / "junit.xml",
            "html": report_dir / "report.html",
        }[args.format]
        sys.stdout.write(selected.read_text(encoding="utf-8"))
    else:
        print(f"\nSuites: {counts['PASS']} passed, {counts['FAIL']} failed, {counts['SKIP']} skipped, {counts['XFAIL']} expected failures, {counts['XPASS']} unexpected passes, {counts['TIMEOUT']} timed out, {counts['CRASH']} crashed, {counts['ERROR']} errors")
        print(f"Reports: {report_dir}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
