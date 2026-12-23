import argparse
from contextlib import redirect_stdout
import io
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from vitte_cli import (  # noqa: E402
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
            process = unittest.mock.Mock()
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


if __name__ == "__main__":
    unittest.main()
