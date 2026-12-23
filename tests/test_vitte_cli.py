import argparse
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from vitte_cli import run_check_all  # noqa: E402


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


if __name__ == "__main__":
    unittest.main()
