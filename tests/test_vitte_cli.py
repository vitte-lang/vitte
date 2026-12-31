# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

import argparse
from contextlib import redirect_stderr, redirect_stdout
from concurrent.futures import ThreadPoolExecutor
import io
import json
import os
import subprocess
import sys
import tempfile
import threading
from types import SimpleNamespace
import unittest
from pathlib import Path
from unittest.mock import Mock, patch


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from vitte_cli import (  # noqa: E402
    _TestProcessTerminationError,
    _terminate_windows_test_process_tree,
    command_test,
    command_project_test,
    publish_build_artifacts,
    run_check_all,
)


class VitteCliTests(unittest.TestCase):
    def test_lint_accepts_source_paths_from_argparse(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            root = Path(temporary_directory)
            source = root / "geometry.vitl"
            source.write_text("proc geometry()\n    return\n", encoding="utf-8")
            args = argparse.Namespace(root=root, driver="vittec", paths=[str(source)])
            resolved_source = source.resolve()
            resolved_root = root.resolve()

            with patch("vitte_cli.subprocess.run", return_value=subprocess.CompletedProcess(["vittec"], 0)) as run:
                self.assertEqual(run_check_all(args), 0)

            self.assertEqual(run.call_args.args[0], ["vittec", "check", str(resolved_source)])
            self.assertEqual(run.call_args.kwargs["cwd"], resolved_root)

    def test_project_test_preserves_interleaved_output(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            root = Path(temporary_directory)
            source = root / "tests" / "smoke.vit"
            source.parent.mkdir()
            source.write_text("proc main()\n    return\n", encoding="utf-8")
            source_uri = source.resolve().as_uri()
            descriptor = {
                "id": "tests/smoke.vit#test_smoke",
                "fileId": "tests/smoke.vit",
                "name": "test_smoke",
                "entry": "test_smoke",
                "uri": source_uri,
                "location": {"uri": source_uri, "line": 0, "character": 0},
            }
            process = Mock()
            process.stdout = io.BytesIO(b"stdout-1\nstderr-1\nstdout-2\n")
            process.wait.return_value = 0
            captured = io.StringIO()

            with (
                patch("vitte_cli.discover_project_tests", return_value=([descriptor], True)),
                patch("vitte_cli._project_test_context", return_value=(root / "nested", {})),
                patch("vitte_cli.subprocess.Popen", return_value=process) as popen,
                patch("vitte_cli.Path.cwd", return_value=root),
                redirect_stdout(captured),
            ):
                result = command_project_test(
                    "./tools/vitte",
                    ["--run", "tests/smoke.vit#test_smoke", "--format", "json", "--project-root", str(root)],
                )

            self.assertEqual(result, 0)
            self.assertEqual(popen.call_args.args[0][0], str((root / "tools/vitte").resolve()))
            invocation = popen.call_args.args[0]
            self.assertEqual(invocation[1:4], ["run", "--main-symbol", "test_smoke"])
            self.assertEqual(invocation[4], "--link-file")
            self.assertTrue(invocation[5].endswith("/test-main.c"))
            self.assertEqual(invocation[6], str(source.resolve()))
            self.assertFalse(popen.call_args.kwargs["shell"])
            self.assertIs(popen.call_args.kwargs["stderr"], subprocess.STDOUT)
            payload = json.loads(captured.getvalue())
            self.assertEqual(
                payload["results"][0]["output"]["text"],
                "stdout-1\nstderr-1\nstdout-2\n",
            )

    def test_project_test_discovers_individual_zero_argument_test_procedures(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            root = Path(temporary_directory)
            test_directory = root / "tests"
            test_directory.mkdir()
            (test_directory / "math.vit").write_text(
                "proc main()\n    return\n\n"
                "proc test_add() -> Unit\n    return\n\n"
                "proc test_subtract()\n    return\n\n"
                "proc test_helper(value: i32)\n    return\n",
                encoding="utf-8",
            )

            from vitte_cli import discover_project_tests

            descriptors, complete = discover_project_tests(root)

            self.assertTrue(complete)
            self.assertEqual(
                [item["id"] for item in descriptors],
                ["tests/math.vit#test_add", "tests/math.vit#test_subtract"],
            )
            self.assertEqual([item["entry"] for item in descriptors], ["test_add", "test_subtract"])
            self.assertEqual([item["location"]["line"] for item in descriptors], [3, 6])

    def test_project_test_reports_output_capture_failure(self):
        class FailingStream:
            def __init__(self):
                self.read_count = 0

            def read(self, _size):
                self.read_count += 1
                if self.read_count == 1:
                    return b"partial output"
                raise OSError("pipe read failed")

        with tempfile.TemporaryDirectory() as temporary_directory:
            root = Path(temporary_directory)
            source = root / "tests" / "smoke.vit"
            source.parent.mkdir()
            source.write_text("proc main()\n    return\n", encoding="utf-8")
            source_uri = source.resolve().as_uri()
            descriptor = {
                "id": "tests/smoke.vit",
                "name": "smoke",
                "uri": source_uri,
                "location": {"uri": source_uri, "line": 0, "character": 0},
            }
            process = Mock()
            process.stdout = FailingStream()
            process.wait.return_value = 0
            captured = io.StringIO()

            with (
                patch("vitte_cli.discover_project_tests", return_value=([descriptor], True)),
                patch("vitte_cli._project_test_context", return_value=(root, {})),
                patch("vitte_cli.subprocess.Popen", return_value=process),
                patch("vitte_cli.Path.cwd", return_value=root),
                redirect_stdout(captured),
            ):
                result = command_project_test(
                    "./tools/vitte",
                    ["--run", "tests/smoke.vit", "--format", "json", "--project-root", str(root)],
                )

            payload = json.loads(captured.getvalue())
            test_result = payload["results"][0]
            self.assertEqual(result, 1)
            self.assertEqual(test_result["state"], "errored")
            self.assertIn("pipe read failed", test_result["message"])
            self.assertEqual(test_result["output"]["text"], "partial output")
            self.assertTrue(test_result["output"]["truncated"])

    def test_project_test_returns_structured_error_for_missing_root(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            root = Path(temporary_directory) / "missing"
            captured = io.StringIO()

            with redirect_stdout(captured):
                result = command_project_test(
                    "vitte",
                    ["--discover", "--format", "json", "--project-root", str(root)],
                )

            payload = json.loads(captured.getvalue())
            self.assertEqual(result, 2)
            self.assertFalse(payload["complete"])
            self.assertEqual(payload["tests"], [])
            self.assertIn("Could not access project root", payload["error"])

    def test_project_test_returns_structured_result_for_missing_root(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            root = Path(temporary_directory) / "missing"
            captured = io.StringIO()

            with redirect_stdout(captured):
                result = command_project_test(
                    "vitte",
                    ["--run", "tests/smoke.vit", "--format", "json", "--project-root", str(root)],
                )

            payload = json.loads(captured.getvalue())
            self.assertEqual(result, 2)
            self.assertEqual(payload["results"][0]["state"], "errored")
            self.assertIn("Could not access project root", payload["results"][0]["message"])

    def test_build_artifact_publish_rolls_back_matching_pair_on_failure(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            root = Path(temporary_directory)
            output = root / "program"
            source_map = Path(f"{output}.vitte-map.json")
            staged_output = root / "staged-program"
            staged_map = root / "staged-map.json"
            output.write_text("old executable", encoding="utf-8")
            source_map.write_text("old map", encoding="utf-8")
            staged_output.write_text("new executable", encoding="utf-8")
            staged_map.write_text("new map", encoding="utf-8")
            original_replace = os.replace

            def fail_map_publish(source, destination):
                if Path(source) == staged_map and Path(destination) == source_map:
                    raise OSError("map publication failed")
                original_replace(source, destination)

            with patch("vitte_cli.os.replace", side_effect=fail_map_publish):
                with self.assertRaisesRegex(OSError, "map publication failed"):
                    publish_build_artifacts(output, staged_output, staged_map, None)

            self.assertEqual(output.read_text(encoding="utf-8"), "old executable")
            self.assertEqual(source_map.read_text(encoding="utf-8"), "old map")

    def test_concurrent_build_artifact_publication_keeps_output_and_map_paired(self):
        with tempfile.TemporaryDirectory() as temporary_directory:
            root = Path(temporary_directory)
            output = root / "program"
            barrier = threading.Barrier(2)

            def publish_pair(name):
                staged_output = root / f"{name}-program"
                staged_map = root / f"{name}-map.json"
                staged_output.write_text(name, encoding="utf-8")
                staged_map.write_text(name, encoding="utf-8")
                barrier.wait()
                publish_build_artifacts(output, staged_output, staged_map, None)

            with ThreadPoolExecutor(max_workers=2) as executor:
                list(executor.map(publish_pair, ("first", "second")))

            self.assertEqual(
                output.read_text(encoding="utf-8"),
                Path(f"{output}.vitte-map.json").read_text(encoding="utf-8"),
            )

    def test_equals_form_project_test_is_dispatched(self):
        args = argparse.Namespace(
            test_args=["--run=tests/smoke.vit"],
            driver="vitte",
            root=Path.cwd(),
            compiler=None,
        )
        with patch("vitte_cli.command_project_test", return_value=0) as run_project_test:
            self.assertEqual(command_test(args), 0)
        run_project_test.assert_called_once_with("vitte", ["--run=tests/smoke.vit"])

    def test_windows_tree_kill_falls_back_when_taskkill_fails_after_parent_exit(self):
        kernel32 = Mock()

        def set_system_directory(buffer, _length):
            buffer.value = "/Windows/System32"
            return len(buffer.value)

        kernel32.GetSystemDirectoryW.side_effect = set_system_directory
        process = Mock(pid=1234)
        process.poll.return_value = 0
        process.kill.side_effect = OSError("process already exited")
        captured = io.StringIO()

        with (
            patch("ctypes.windll", SimpleNamespace(kernel32=kernel32), create=True),
            patch(
                "vitte_cli.subprocess.run",
                return_value=subprocess.CompletedProcess([], 1),
            ),
            patch("vitte_cli._terminate_windows_descendants") as terminate_descendants,
            redirect_stderr(captured),
        ):
            _terminate_windows_test_process_tree(process)

        terminate_descendants.assert_called_once_with(1234)
        process.kill.assert_called_once_with()
        self.assertIn("process-tree fallback completed", captured.getvalue())

    def test_windows_tree_kill_surfaces_failed_fallback(self):
        kernel32 = Mock()
        kernel32.GetSystemDirectoryW.side_effect = lambda buffer, _length: (
            setattr(buffer, "value", "/Windows/System32") or len(buffer.value)
        )
        process = Mock(pid=1234)
        process.poll.return_value = 0
        process.kill.side_effect = OSError("process already exited")

        with (
            patch("ctypes.windll", SimpleNamespace(kernel32=kernel32), create=True),
            patch(
                "vitte_cli.subprocess.run",
                return_value=subprocess.CompletedProcess([], 1),
            ),
            patch(
                "vitte_cli._terminate_windows_descendants",
                side_effect=OSError("process snapshot failed"),
            ),
        ):
            with self.assertRaisesRegex(_TestProcessTerminationError, "snapshot failed"):
                _terminate_windows_test_process_tree(process)

    def test_windows_tree_kill_checks_descendants_after_parent_exit(self):
        kernel32 = Mock()
        kernel32.GetSystemDirectoryW.side_effect = lambda buffer, _length: (
            setattr(buffer, "value", "/Windows/System32") or len(buffer.value)
        )
        process = Mock(pid=1234)
        process.poll.return_value = 0

        with (
            patch("ctypes.windll", SimpleNamespace(kernel32=kernel32), create=True),
            patch(
                "vitte_cli.subprocess.run",
                return_value=subprocess.CompletedProcess([], 0),
            ),
            patch("vitte_cli._terminate_windows_descendants") as terminate_descendants,
        ):
            _terminate_windows_test_process_tree(process)

        terminate_descendants.assert_called_once_with(1234)
        process.kill.assert_not_called()


if __name__ == "__main__":
    unittest.main()
