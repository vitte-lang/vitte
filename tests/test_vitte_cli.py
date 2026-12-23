import argparse
from contextlib import redirect_stderr, redirect_stdout
import io
import json
import subprocess
import sys
import tempfile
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
                "id": "tests/smoke.vit",
                "name": "smoke",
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
                    ["--run", "tests/smoke.vit", "--format", "json", "--project-root", str(root)],
                )

            self.assertEqual(result, 0)
            self.assertEqual(popen.call_args.args[0][0], str((root / "tools/vitte").resolve()))
            self.assertIs(popen.call_args.kwargs["stderr"], subprocess.STDOUT)
            payload = json.loads(captured.getvalue())
            self.assertEqual(
                payload["results"][0]["output"]["text"],
                "stdout-1\nstderr-1\nstdout-2\n",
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
