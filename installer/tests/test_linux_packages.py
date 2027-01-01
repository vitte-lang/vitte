import importlib.util
import json
from pathlib import Path
import struct
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("linux_package", ROOT / "installer/linux/package.py")
pkg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pkg)


class LinuxPackages(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.stage = self.root / "stage"
        (self.stage / "bin").mkdir(parents=True)
        elf = bytearray(64)
        elf[:6] = b"\x7fELF\x02\x01"
        elf[18:20] = struct.pack("<H", 62)
        (self.stage / "bin/vittec").write_bytes(elf)
        manifest = self.stage / "share/vitte/install-manifest.json"
        manifest.parent.mkdir(parents=True)
        self.manifest = manifest
        manifest.write_text(json.dumps({
            "product": "Vitte", "version": pkg.vitte_version(), "prefix": "/opt/vitte",
            "files": [{"path": "bin/vittec", "sha256": pkg.digest(self.stage / "bin/vittec")}]
        }))

    def test_version(self):
        self.assertEqual(pkg.package_version("2.1_01.2026"), "2.1.1.2026")
        with self.assertRaises(ValueError):
            pkg.package_version("../../bad")

    def test_stage_and_archive(self):
        pkg.validate_stage(self.stage, "amd64")
        result = pkg.build("tar.gz", self.stage, "amd64", "unknown", "debian", [], self.root / "out")
        with tarfile.open(result) as archive:
            names = archive.getnames()
        self.assertTrue(any(n.endswith("/payload/bin/vittec") for n in names))
        self.assertTrue(any(n.endswith("/common/deploy.sh") for n in names))
        with self.assertRaises(ValueError):
            pkg.build("tar.gz", self.stage, "amd64", "unknown", "debian", [], self.root / "out")

    def test_tampering(self):
        (self.stage / "bin/vittec").write_bytes(b"modified")
        with self.assertRaises(ValueError):
            pkg.validate_stage(self.stage, "amd64")

    def test_architecture(self):
        with self.assertRaises(ValueError):
            pkg.validate_stage(self.stage, "arm64")
        with self.assertRaises(ValueError):
            pkg.package_arch("deb", "debian", "armv7", "soft-float")
        with self.assertRaises(ValueError):
            pkg.package_arch("deb", "raspbian", "armv6", "hard-float")
        with self.assertRaises(ValueError):
            pkg.package_arch("rpm", "rocky", "riscv64", "unknown")
        self.assertEqual(pkg.package_arch("deb", "ubuntu", "armv7", "hard-float"), "armhf")

    def test_extra_file(self):
        (self.stage / "unexpected").write_text("extra")
        with self.assertRaises(ValueError):
            pkg.validate_stage(self.stage, "amd64")


if __name__ == "__main__":
    unittest.main()
