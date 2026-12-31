#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Exercise the native debugger frontend and CLI handoff."""

from __future__ import annotations

import json
import os
import platform
import shutil
import selectors
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def fail(message: str) -> None:
    raise SystemExit(f"debugger test: {message}")


def run(
    command: list[str], env: dict[str, str], expected: int | None = 0
) -> subprocess.CompletedProcess[str]:
    try:
        result = subprocess.run(command, env=env, text=True, capture_output=True, timeout=30, check=False)
    except subprocess.TimeoutExpired as error:
        def partial_text(value: str | bytes | None) -> str:
            if isinstance(value, bytes):
                return value.decode("utf-8", errors="replace")
            return value or ""

        fail(
            f"could not run {command[0]}: timed out after {error.timeout} seconds\n"
            f"partial stdout:\n{partial_text(error.stdout)}\n"
            f"partial stderr:\n{partial_text(error.stderr)}"
        )
    except OSError as error:
        fail(f"could not run {command[0]}: {error}")
    if expected is not None and result.returncode != expected:
        fail(
            f"{command!r} returned {result.returncode}, expected {expected}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return result


def install_fake(directory: Path, name: str) -> None:
    executable = directory / name
    executable.write_text(
        "#!/bin/sh\n"
        "printf '%s\\n' \"$@\" > \"$VITTE_DBG_CAPTURE\"\n"
        "if [ \"${VITTE_DBG_REQUIRE_TARGET:-0}\" = 1 ]; then\n"
        "  [ -f \"$2\" ] || exit 44\n"
        "fi\n",
        encoding="utf-8",
    )
    executable.chmod(0o755)


def read_dap_message(process: subprocess.Popen[bytes], selector: selectors.BaseSelector,
                     buffered: bytearray, timeout: float = 10.0) -> dict:
    deadline = time.monotonic() + timeout
    while True:
        header_end = buffered.find(b"\r\n\r\n")
        if header_end >= 0:
            header = bytes(buffered[:header_end]).decode("ascii", errors="strict")
            content_length = None
            for line in header.split("\r\n"):
                key, separator, value = line.partition(":")
                if separator and key.lower() == "content-length":
                    content_length = int(value.strip())
                    break
            if content_length is None or content_length < 0:
                fail(f"DAP adapter emitted an invalid header: {header!r}")
            body_start = header_end + 4
            if len(buffered) >= body_start + content_length:
                body = bytes(buffered[body_start:body_start + content_length])
                del buffered[:body_start + content_length]
                try:
                    message = json.loads(body)
                except json.JSONDecodeError as error:
                    fail(f"DAP adapter emitted invalid JSON: {error}")
                if not isinstance(message, dict):
                    fail("DAP adapter message is not a JSON object")
                return message
        remaining = deadline - time.monotonic()
        if remaining <= 0 or not selector.select(remaining):
            fail("timed out waiting for an LLDB DAP response")
        assert process.stdout is not None
        chunk = os.read(process.stdout.fileno(), 65536)
        if not chunk:
            stderr = process.stderr.read().decode(errors="replace") if process.stderr else ""
            fail(f"LLDB DAP closed stdout before responding (status {process.poll()}): {stderr}")
        buffered.extend(chunk)


def send_dap_request(process: subprocess.Popen[bytes], sequence: int,
                     command: str, arguments: dict | None = None) -> None:
    assert process.stdin is not None
    body = json.dumps({
        "seq": sequence,
        "type": "request",
        "command": command,
        "arguments": arguments or {},
    }, separators=(",", ":")).encode("utf-8")
    process.stdin.write(f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body)
    process.stdin.flush()


def wait_dap_message(process: subprocess.Popen[bytes], selector: selectors.BaseSelector,
                     buffered: bytearray, queued: list[dict], predicate,
                     description: str) -> dict:
    for index, message in enumerate(queued):
        if predicate(message):
            return queued.pop(index)
    for _ in range(100):
        message = read_dap_message(process, selector, buffered)
        if predicate(message):
            return message
        queued.append(message)
    fail(f"timed out waiting for DAP {description}")


def installed_lldb_dap() -> str | None:
    for name in ("lldb-dap", "lldb-vscode", "lldb-dap-22", "lldb-dap-21",
                 "lldb-dap-20", "lldb-dap-19", "lldb-dap-18", "lldb-dap-17",
                 "lldb-dap-16", "lldb-dap-15", "lldb-dap-14"):
        found = shutil.which(name)
        if found:
            return found
    if platform.system() == "Darwin":
        roots = [os.environ.get("DEVELOPER_DIR"),
                 "/Applications/Xcode.app/Contents/Developer",
                 "/Library/Developer/CommandLineTools"]
        for root in roots:
            if root:
                candidate = Path(root) / "usr/bin/lldb-dap"
                if candidate.is_file() and os.access(candidate, os.X_OK):
                    return str(candidate)
    return None


def verify_real_dap_handshake(env: dict[str, str], adapter: str,
                              program: Path | None = None,
                              source: Path | None = None) -> None:
    dap_env = dict(env)
    process = subprocess.Popen([adapter], env=dap_env,
                               stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE)
    selector = selectors.DefaultSelector()
    assert process.stdout is not None
    selector.register(process.stdout, selectors.EVENT_READ)
    buffered = bytearray()
    queued: list[dict] = []
    try:
        send_dap_request(process, 1, "initialize", {
            "clientID": "vitte-debugger-test",
            "adapterID": "vitte",
            "linesStartAt1": True,
            "columnsStartAt1": True,
            "pathFormat": "path",
        })
        response = wait_dap_message(
            process, selector, buffered, queued,
            lambda message: message.get("type") == "response" and message.get("request_seq") == 1,
            "initialize response",
        )
        if response.get("success") is not True:
            fail(f"LLDB DAP initialize failed: {response!r}")
        if not isinstance(response.get("body", {}).get("supportsConfigurationDoneRequest"), bool):
            fail("LLDB DAP initialize response omitted adapter capabilities")
        next_sequence = 2
        if program is not None and source is not None:
            send_dap_request(process, next_sequence, "launch", {
                "program": str(program.resolve()),
                "cwd": str(program.resolve().parent),
                "args": [],
                "stopOnEntry": False,
            })
            response = wait_dap_message(
                process, selector, buffered, queued,
                lambda message: message.get("type") == "response" and message.get("request_seq") == next_sequence,
                "launch response",
            )
            if response.get("success") is not True:
                fail(f"LLDB DAP launch failed: {response!r}")
            wait_dap_message(
                process, selector, buffered, queued,
                lambda message: message.get("type") == "event" and message.get("event") == "initialized",
                "initialized event",
            )
            next_sequence += 1
            send_dap_request(process, next_sequence, "setBreakpoints", {
                "source": {"name": source.name, "path": str(source)},
                "breakpoints": [{"line": 2}],
                "sourceModified": False,
            })
            response = wait_dap_message(
                process, selector, buffered, queued,
                lambda message: message.get("type") == "response" and message.get("request_seq") == next_sequence,
                "source breakpoint response",
            )
            breakpoints = response.get("body", {}).get("breakpoints", [])
            if response.get("success") is not True or not breakpoints or breakpoints[0].get("verified") is not True:
                fail(f"LLDB DAP did not verify the Vitte source breakpoint: {response!r}")
            next_sequence += 1
            send_dap_request(process, next_sequence, "configurationDone")
            response = wait_dap_message(
                process, selector, buffered, queued,
                lambda message: message.get("type") == "response" and message.get("request_seq") == next_sequence,
                "configurationDone response",
            )
            if response.get("success") is not True:
                fail(f"LLDB DAP configurationDone failed: {response!r}")
            stopped = wait_dap_message(
                process, selector, buffered, queued,
                lambda message: message.get("type") == "event" and message.get("event") == "stopped",
                "breakpoint stop event",
            )
            if stopped.get("body", {}).get("reason") != "breakpoint":
                fail(f"LLDB DAP stopped for an unexpected reason: {stopped!r}")
            next_sequence += 1
            send_dap_request(process, next_sequence, "stackTrace", {
                "threadId": stopped.get("body", {}).get("threadId"),
                "startFrame": 0,
                "levels": 8,
            })
            response = wait_dap_message(
                process, selector, buffered, queued,
                lambda message: message.get("type") == "response" and message.get("request_seq") == next_sequence,
                "stackTrace response",
            )
            frames = response.get("body", {}).get("stackFrames", [])
            if response.get("success") is not True or not frames or frames[0].get("name") != "add":
                fail(f"LLDB DAP did not report the expected Vitte procedure frame: {response!r}")
            next_sequence += 1
            print("LLDB DAP launched a Vitte program, verified a source breakpoint, and reported the add frame")

        send_dap_request(process, next_sequence, "disconnect", {"terminateDebuggee": True})
        response = wait_dap_message(
            process, selector, buffered, queued,
            lambda message: message.get("type") == "response" and message.get("request_seq") == next_sequence,
            "disconnect response",
        )
        if response.get("success") is not True:
            fail(f"LLDB DAP disconnect failed: {response!r}")
        process.stdin.close()
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            # Some LLDB DAP builds acknowledge disconnect but keep their stdio
            # server alive. The protocol is verified; stop the external adapter
            # so the test cannot leak a process into the surrounding suite.
            process.terminate()
            process.wait(timeout=3)
    except (OSError, subprocess.TimeoutExpired) as error:
        fail(f"could not complete LLDB DAP handshake: {error}")
    finally:
        selector.close()
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=3)


def main() -> int:
    if len(sys.argv) != 3:
        fail("usage: run.py VITTE_DBG VITTE")
    debugger = str(Path(sys.argv[1]).resolve())
    driver = str(Path(sys.argv[2]).resolve())

    with tempfile.TemporaryDirectory(prefix="vitte debugger test ") as temporary:
        root = Path(temporary)
        fake_bin = root / "native debuggers"
        fake_bin.mkdir()
        install_fake(fake_bin, "gdb")
        install_fake(fake_bin, "lldb")
        capture = root / "captured arguments.txt"
        env = os.environ.copy()
        env["PATH"] = str(fake_bin) + os.pathsep + env.get("PATH", "")
        env["VITTE_DBG_CAPTURE"] = str(capture)

        dap_adapter = fake_bin / "lldb-dap"
        dap_adapter.write_text(
            "#!/bin/sh\n"
            "printf '%s\\n' \"$@\" > \"$VITTE_DBG_CAPTURE\"\n",
            encoding="utf-8",
        )
        dap_adapter.chmod(0o755)

        help_result = run([debugger, "--help"], env)
        if "native debugger" not in help_result.stdout or "source lines" not in help_result.stdout or "local variables" not in help_result.stdout:
            fail("help does not state the implemented scope")
        backends = run([debugger, "--list-backends"], env)
        if "gdb: " not in backends.stdout or "lldb: " not in backends.stdout:
            fail("backend availability is missing from --list-backends")

        target = root / "native program"
        target.write_text("test target\n", encoding="utf-8")
        run([debugger, "--backend", "lldb", "--", str(target), "argument with spaces"], env)
        got = capture.read_text(encoding="utf-8").splitlines()
        if got != ["--", str(target), "argument with spaces"]:
            fail(f"LLDB arguments were not preserved: {got!r}")

        run([debugger, "--backend=gdb", str(target), "plain-argument"], env)
        got = capture.read_text(encoding="utf-8").splitlines()
        if got != ["--args", str(target), "plain-argument"]:
            fail(f"GDB arguments were not preserved: {got!r}")

        no_backend_env = dict(env)
        no_backend_env["PATH"] = str(root / "empty path")
        missing = run([debugger, "--backend", "gdb", str(target)], no_backend_env, expected=1)
        if "not available in PATH" not in missing.stderr:
            fail("missing debugger did not produce an actionable diagnostic")

        unsupported = run([debugger, "--tui"], env, expected=2)
        if "not implemented" not in unsupported.stderr:
            fail("unsupported TUI mode was not rejected explicitly")

        run([debugger, "--dap"], env)
        if capture.read_text(encoding="utf-8").splitlines() != [""]:
            fail("DAP mode did not start LLDB DAP without altering stdio adapter arguments")
        run([debugger, "--dap", "--connection", "listen://127.0.0.1:0"], env)
        if capture.read_text(encoding="utf-8").splitlines() != [
            "--connection", "listen://127.0.0.1:0"
        ]:
            fail("DAP adapter options were not forwarded intact")
        gdb_dap = run([debugger, "--backend", "gdb", "--dap"], env, expected=2)
        if "requires the LLDB DAP adapter" not in gdb_dap.stderr:
            fail("unsupported GDB DAP selection was not rejected accurately")
        run([driver, "debug", "--dap"], env)
        if capture.read_text(encoding="utf-8").splitlines() != [""]:
            fail("CLI DAP handoff did not start the adapter")

        source = root / "hello source.vit"
        source_text = (
            "proc add(a: i32, b: i32) -> i32\n"
            "    const result = a + b\n"
            "    return result\n\n"
            "proc main()\n"
            "    const answer = add(10, 32)\n"
            "    return\n"
        )
        source.write_text(source_text, encoding="utf-8")
        source_env = dict(env)
        source_env["TMPDIR"] = str(root)
        source_env["VITTE_DBG_REQUIRE_TARGET"] = "1"
        source_result = run([driver, "debug", "--backend", "lldb", str(source), "--", "a runtime argument"], source_env)
        got = capture.read_text(encoding="utf-8").splitlines()
        if len(got) != 3 or got[0] != "--" or got[2] != "a runtime argument":
            fail(f"source build handoff arguments were not preserved: {got!r}")
        if Path(got[1]).exists():
            fail("temporary debug build was not removed after debugger exit")
        if Path(got[1]).parent.exists():
            fail("temporary debug build directory was not removed after debugger exit")
        if "Vitte local-variable and type metadata are not emitted yet" not in source_result.stderr:
            fail("source debug limitation was not reported")
        unsupported_level = run([driver, "build", "-g2", str(source)], env, expected=1)
        if "only source lines and procedure names (-g1)" not in unsupported_level.stderr:
            fail("unsupported higher DWARF level was not rejected accurately")

        mapped_executable = root / "mapped program"
        run([driver, "build", "-g1", "--output", str(mapped_executable), str(source)], env)
        source_map_path = Path(str(mapped_executable) + ".vitte-map.json")
        if not source_map_path.is_file():
            fail("debug build did not produce its Vitte source map")
        try:
            source_map = json.loads(source_map_path.read_text(encoding="utf-8"))
        except (OSError, UnicodeError, json.JSONDecodeError) as error:
            fail(f"debug build produced an invalid source map: {error}")
        if source_map.get("schema") != "vitte.source-map" or source_map.get("schemaVersion") != 1:
            fail("Vitte source map schema is missing or unsupported")
        source_entry = next((item for item in source_map.get("sources", [])
                             if Path(item.get("path", "")).resolve() == source.resolve()), None)
        if source_entry is None:
            fail("Vitte source map omitted its entry source")
        main_entry = next((item for item in source_map.get("procedures", [])
                           if item.get("name") == "main"
                           and item.get("sourceId") == source_entry.get("id")), None)
        if main_entry is None or not any(item.get("line") == 6 for item in main_entry.get("locations", [])):
            fail("Vitte source map omitted source locations for main")

        rejected_source_map = root / "existing source map"
        rejected_source_map.mkdir()
        preserved_marker = rejected_source_map / "preserve.txt"
        preserved_marker.write_text("keep existing destination\n", encoding="utf-8")
        compiler = os.environ.get("VITTEC")
        if not compiler:
            fail("VITTEC was not set for the source-map failure regression")
        failed_map = run(
            [compiler, "--source-map-output", str(rejected_source_map), str(source)],
            env,
            expected=None,
        )
        if failed_map.returncode == 0 or "Unable to write source map" not in failed_map.stderr:
            fail("failed source-map replacement was not reported")
        if preserved_marker.read_text(encoding="utf-8") != "keep existing destination\n":
            fail("failed source-map replacement modified the existing destination")
        if any(root.glob(rejected_source_map.name + ".tmp.*")):
            fail("failed source-map replacement left a temporary file")

        preserved_output = root / "preserved-debug-output"
        preserved_output.write_bytes(b"previous executable\n")
        obstructing_map = Path(f"{preserved_output}.vitte-map.json")
        obstructing_map.mkdir()
        map_marker = obstructing_map / "preserve.txt"
        map_marker.write_text("keep previous map destination\n", encoding="utf-8")
        failed_publish = run(
            [driver, "build", "-g1", "--output", str(preserved_output), str(source)],
            env,
            expected=None,
        )
        if failed_publish.returncode == 0:
            fail("debug build succeeded despite an unpublishable source-map destination")
        if preserved_output.read_bytes() != b"previous executable\n":
            fail("failed debug artifact publication replaced the previous executable")
        if map_marker.read_text(encoding="utf-8") != "keep previous map destination\n":
            fail("failed debug artifact publication modified the previous source-map destination")
        if list(root.glob(".vitte-build.*")):
            fail("failed debug artifact publication left a staging directory")

        gdb_path = shutil.which("gdb")
        if gdb_path:
            with tempfile.TemporaryDirectory(prefix="vitte-gdb-debug-") as gdb_temporary:
                gdb_root = Path(gdb_temporary)
                gdb_source = gdb_root / "gdb-smoke.vit"
                gdb_source.write_text(source_text, encoding="utf-8")
                gdb_program = gdb_root / "gdb-smoke"
                run([driver, "build", "-g1", "--output", str(gdb_program), str(gdb_source)], env)
                gdb_result = run([
                    gdb_path, "--batch", "--quiet",
                    "--ex", f"break {gdb_source}:2",
                    "--ex", "run", "--ex", "bt",
                    "--args", str(gdb_program),
                ], env)
                if "Breakpoint 1, add" not in gdb_result.stdout or "#0  add" not in gdb_result.stdout:
                    fail(f"GDB did not stop in add at the Vitte source line: {gdb_result.stdout}\n{gdb_result.stderr}")
                print("GDB source breakpoint and add backtrace validated")

        debug_executable = None
        if (
            platform.system() == "Darwin"
            and shutil.which("lldb")
            and shutil.which("dsymutil")
            and shutil.which("dwarfdump")
        ):
            debug_executable = root / "native debug program"
            run([driver, "build", "-g1", "--output", str(debug_executable), str(source)], env)
            bundle = Path(str(debug_executable) + ".dSYM")
            if not (bundle / "Contents/Resources/DWARF/native debug program").is_file():
                fail("macOS debug build did not create its dSYM bundle")
            dwarf = run([shutil.which("dwarfdump") or "dwarfdump", "--verify", str(bundle)], env)
            if "No errors." not in dwarf.stdout:
                fail(f"generated dSYM did not pass dwarfdump verification: {dwarf.stdout}")
            lldb = run(
                [
                    shutil.which("lldb"), "--batch",
                    "-o", "breakpoint set --file 'hello source.vit' --line 2",
                    "-o", "run", "-o", "bt", "-o", "process kill",
                    "--", str(debug_executable),
                ],
                env,
            )
            if "at hello source.vit:2:" not in lldb.stdout or "Process " not in lldb.stdout or "stopped" not in lldb.stdout:
                fail(f"LLDB did not stop at the Vitte source line: {lldb.stdout}\n{lldb.stderr}")
            if "add at hello source.vit:2:" not in lldb.stdout:
                fail(f"LLDB backtrace did not include the Vitte procedure: {lldb.stdout}")

        real_adapter = installed_lldb_dap()
        if real_adapter:
            verify_real_dap_handshake(env, real_adapter, debug_executable, source if debug_executable else None)
            print(f"LLDB DAP protocol handshake validated with {real_adapter}")
        else:
            print("skip - no LLDB DAP adapter available for protocol handshake")

        run([driver, "build", "--output", str(mapped_executable), str(source)], env)
        if source_map_path.exists() or source_map_path.is_symlink():
            fail("non-debug build left a stale Vitte source map beside its executable")

    print(f"debugger frontend tests passed ({platform.system()} {platform.machine()})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
