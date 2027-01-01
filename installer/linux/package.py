#!/usr/bin/env python3
"""Package a verified Linux Vitte staging tree using native distribution tools."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# ELF e_machine, ELF class, byte order. These describe payloads, not OS support.
ELF = {
    "i386": (3, 1, 1), "i486": (3, 1, 1), "i586": (3, 1, 1),
    "i686": (3, 1, 1), "amd64": (62, 2, 1), "armv6": (40, 1, 1),
    "armv7": (40, 1, 1), "arm64": (183, 2, 1), "riscv32": (243, 1, 1),
    "riscv64": (243, 2, 1), "powerpc": (20, 1, 2),
    "powerpc64": (21, 2, 2), "powerpc64le": (21, 2, 1),
    "mips": (8, 1, 2), "mipsel": (8, 1, 1), "mips64": (8, 2, 2),
    "mips64el": (8, 2, 1), "sparc": (2, 1, 2), "sparc64": (43, 2, 2),
    "s390x": (22, 2, 2), "loongarch64": (258, 2, 1),
}
# Conservative native distribution mappings. ARMv6 is deliberately excluded
# from Debian's armhf ABI, whose minimum CPU differs from Raspberry Pi OS.
DIST = {
    "deb": {"debian": {"amd64": "amd64", "i386": "i386", "i686": "i386", "arm64": "arm64",
                        "armv7": "armhf", "riscv64": "riscv64",
                        "powerpc64le": "ppc64el", "s390x": "s390x",
                        "mips64el": "mips64el", "loongarch64": "loong64"}},
    "rpm": {"fedora": {"amd64": "x86_64", "arm64": "aarch64",
                        "powerpc64le": "ppc64le", "s390x": "s390x",
                        "riscv64": "riscv64"}},
    "arch": {"arch": {"amd64": "x86_64"}},
    "apk": {"alpine": {"amd64": "x86_64", "i686": "x86",
                        "arm64": "aarch64", "armv7": "armv7",
                        "powerpc64le": "ppc64le", "s390x": "s390x",
                        "riscv64": "riscv64", "loongarch64": "loongarch64"}},
}


def distro_id():
    data = {}
    try:
        for line in Path("/etc/os-release").read_text().splitlines():
            if "=" in line and not line.startswith("#"):
                key, value = line.split("=", 1)
                data[key] = value.strip().strip('"').strip("'")
    except FileNotFoundError:
        pass
    return data.get("ID", "unknown")


def vitte_version():
    value = (ROOT / "VERSION").read_text().strip()
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._+-]*", value):
        raise ValueError("unsafe Vitte version")
    return value


def package_version(value):
    match = re.fullmatch(r"(\d+)\.(\d+)_(\d+)\.(\d+)(?:_(\d+))?", value)
    if match:
        return ".".join(str(int(part)) for part in match.groups() if part is not None)
    if re.fullmatch(r"\d+(?:\.\d+){1,3}", value):
        return value
    raise ValueError("version cannot be represented safely in native packages")


def digest(file):
    h = hashlib.sha256()
    with file.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def validate_stage(stage, arch):
    manifest = stage / "share/vitte/install-manifest.json"
    data = json.loads(manifest.read_text())
    if data.get("product") != "Vitte" or data.get("version") != vitte_version():
        raise ValueError("stage product/version does not match the repository")
    if data.get("prefix") != "/opt/vitte":
        raise ValueError("stage must be built with --prefix /opt/vitte")
    for entry in data["files"]:
        relative = Path(entry["path"])
        if relative.is_absolute() or ".." in relative.parts:
            raise ValueError("unsafe manifest path")
        file = stage / relative
        if not file.is_file() or file.is_symlink() or digest(file) != entry["sha256"]:
            raise ValueError(f"stage checksum mismatch: {relative}")
    if any(p.is_symlink() for p in stage.rglob("*")):
        raise ValueError("symlinks are not accepted in the staged payload")
    expected = {entry["path"] for entry in data["files"]} | {"share/vitte/install-manifest.json"}
    actual = {str(p.relative_to(stage)) for p in stage.rglob("*") if p.is_file()}
    if expected != actual:
        raise ValueError("stage contains files missing from the ownership manifest")
    with (stage / "bin/vittec").open("rb") as stream:
        header = stream.read(20)
    if len(header) < 20 or header[:4] != b"\x7fELF" or header[5] not in (1, 2):
        raise ValueError("vittec is not an ELF binary")
    machine = struct.unpack(("<" if header[5] == 1 else ">") + "H", header[18:20])[0]
    if (machine, header[4], header[5]) != ELF[arch]:
        raise ValueError(f"ELF architecture does not match {arch}")
    return data


def package_arch(fmt, distro, arch, abi):
    if fmt == "deb":
        family = "debian" if distro in {"debian", "ubuntu", "linuxmint", "zorin", "raspbian", "kali", "pop"} else distro
    elif fmt == "rpm":
        family = "fedora" if distro in {"fedora", "rhel", "rocky", "almalinux", "centos"} else distro
        if arch == "riscv64" and distro in {"rhel", "rocky", "almalinux", "centos"}:
            raise ValueError("RISC-V is not an official target of this RPM distribution")
    elif fmt == "arch":
        family = "arch" if distro in {"arch", "manjaro", "endeavouros"} else distro
    else:
        family = distro
    value = DIST[fmt].get(family, {}).get(arch)
    if not value:
        raise ValueError(f"{fmt} mapping unavailable for {distro}/{arch}")
    if fmt == "deb" and arch == "armv7" and abi != "hard-float":
        raise ValueError("Debian armhf requires the hard-float ABI")
    if fmt == "apk" and arch == "armv7" and abi != "hard-float":
        raise ValueError("Alpine armv7 requires the hard-float ABI")
    if fmt == "deb" and arch in {"i386", "i686"} and abi != "i686":
        raise ValueError("Debian i386 requires a compatible i686 baseline; specify --abi i686")
    return value


def run(*args, **kwargs):
    subprocess.run(args, check=True, **kwargs)


def copy_payload(stage, root):
    dest = root / "opt/vitte"
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copytree(stage, dest)


def write_tar(stage, output, mode, arch, version):
    # Include the existing transactional installer and verifier in portable archives.
    with tempfile.TemporaryDirectory(prefix="vitte-linux-tar-") as temp:
        bundle = Path(temp) / f"vitte-{version}-linux-{arch}"
        bundle.mkdir()
        shutil.copytree(stage, bundle / "payload")
        shutil.copytree(ROOT / "installer/common", bundle / "common")
        script = bundle / "install.sh"
        script.write_text(
            '#!/usr/bin/env bash\nset -euo pipefail\n'
            'here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)\n'
            '[[ $(uname -s) == Linux ]] || { echo "Linux required" >&2; exit 2; }\n'
            'cpu=$(uname -m)\n'
            'case $cpu in x86_64|amd64) cpu=amd64 ;; aarch64|arm64) cpu=arm64 ;; '
            'armv6l) cpu=armv6 ;; armv7l) cpu=armv7 ;; mipsel) cpu=mipsel ;; '
            'ppc64) cpu=powerpc64 ;; ppc64le) cpu=powerpc64le ;; ppc) cpu=powerpc ;; esac\n'
            f'[[ $cpu == "{arch}" ]] || {{ echo "Wrong CPU" >&2; exit 2; }}\n'
            '[[ $(id -u) == 0 ]] || { echo "Run with sudo" >&2; exit 2; }\n'
            'exec "$here/common/deploy.sh" deploy "$here/payload" /opt/vitte 0 "$here/common/verify.sh"\n')
        script.chmod(0o755)
        with tarfile.open(output, mode) as archive:
            archive.add(bundle, arcname=bundle.name)


def build(fmt, stage, arch, abi, distro, dependencies, out):
    version = vitte_version()
    native_version = package_version(version)
    validate_stage(stage, arch)
    if fmt in {"tar.gz", "tar.xz"}:
        out.mkdir(parents=True, exist_ok=True)
        result = out / f"vitte-{version}-linux-{arch}.{fmt}"
        if result.exists():
            raise ValueError(f"output exists: {result}")
        write_tar(stage, result, "w:gz" if fmt == "tar.gz" else "w:xz", arch, version)
        return result
    native_arch = package_arch(fmt, distro, arch, abi)
    if not dependencies:
        raise ValueError("native packages require explicit --dependency entries for runtime libraries and tools")
    for dep in dependencies:
        if not re.fullmatch(r"[A-Za-z0-9_+./:=<>~ -]+", dep) or "\n" in dep:
            raise ValueError("invalid dependency")
    tool = {"deb": "dpkg-deb", "rpm": "rpmbuild", "arch": "makepkg", "apk": "abuild"}[fmt]
    if not shutil.which(tool):
        raise ValueError(f"required tool unavailable: {tool}")
    if fmt in {"arch", "apk"} and os.geteuid() == 0:
        raise ValueError(f"run {tool} as a non-root user")
    if fmt == "deb":
        detected = subprocess.check_output(["dpkg", "--print-architecture"], text=True).strip()
    elif fmt == "rpm":
        detected = subprocess.check_output(["rpm", "--eval", "%{_arch}"], text=True).strip()
    elif fmt == "apk":
        detected = subprocess.check_output(["apk", "--print-arch"], text=True).strip()
    else:
        detected = platform.machine().lower()
    if detected != native_arch:
        raise ValueError(f"native package architecture mismatch: {detected} != {native_arch}")
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="vitte-linux-package-") as temp:
        work = Path(temp)
        if fmt == "deb":
            root = work / "root"
            copy_payload(stage, root)
            control = root / "DEBIAN"
            control.mkdir()
            (control / "control").write_text(
                f"Package: vitte\nVersion: {native_version}\nArchitecture: {native_arch}\n"
                "Maintainer: VitteFoundation <contact@vitte-lang.org>\n"
                f"Depends: {', '.join(dependencies)}\n"
                "Description: Vitte compiler and development tools\n")
            run("dpkg-deb", "--build", "--root-owner-group", str(root), str(work / "vitte.deb"))
            result = work / "vitte.deb"
        elif fmt == "rpm":
            top = work / "rpmbuild"
            for folder in ("BUILD", "BUILDROOT", "RPMS", "SOURCES", "SPECS", "SRPMS"):
                (top / folder).mkdir(parents=True)
            spec = top / "SPECS/vitte.spec"
            # The payload is copied unchanged to preserve its ownership manifest.
            shutil.copytree(stage, top / "SOURCES/payload")
            spec.write_text(
                "%global debug_package %{nil}\n%global __os_install_post %{nil}\n"
                f"Name: vitte\nVersion: {native_version}\nRelease: 1\n"
                f"Summary: Vitte compiler and tools\nLicense: GPL-3.0-only AND LicenseRef-VFPL-1.0\n"
                f"BuildArch: {native_arch}\nRequires: {', '.join(dependencies)}\n"
                "%description\nVitte compiler and development tools.\n"
                "%prep\n%build\n%install\n"
                "mkdir -p \"%{buildroot}/opt/vitte\"\n"
                "cp -a \"%{_sourcedir}/payload/.\" \"%{buildroot}/opt/vitte/\"\n"
                "%files\n/opt/vitte\n")
            run("rpmbuild", "--define", f"_topdir {top}", "--target", native_arch, "-bb", str(spec))
            candidates = list((top / "RPMS").rglob("*.rpm"))
            if len(candidates) != 1:
                raise ValueError("expected exactly one RPM")
            result = candidates[0]
        elif fmt == "arch":
            shutil.copytree(stage, work / "payload")
            deps = " ".join("'" + d + "'" for d in dependencies)
            (work / "PKGBUILD").write_text(
                f"pkgname=vitte\npkgver={native_version}\npkgrel=1\n"
                f"pkgdesc='Vitte compiler and development tools'\narch=('{native_arch}')\n"
                f"license=('GPL-3.0-only' 'LicenseRef-VFPL-1.0')\noptions=('!strip' '!debug')\ndepends=({deps})\n"
                'package() {\n  mkdir -p "$pkgdir/opt/vitte"\n'
                '  cp -a "$startdir/payload/." "$pkgdir/opt/vitte/"\n}\n')
            run("makepkg", "--nodeps", "--noconfirm", cwd=work)
            candidates = list(work.glob("*.pkg.tar.*"))
            if len(candidates) != 1:
                raise ValueError("expected exactly one Arch package")
            result = candidates[0]
        else:
            # abuild consumes a local source archive; signing keys remain in the
            # user's abuild configuration and are never copied into the package.
            archive = work / "payload.tar.gz"
            with tarfile.open(archive, "w:gz") as tar:
                tar.add(stage, arcname="payload")
            deps = " ".join(dependencies)
            (work / "APKBUILD").write_text(
                f"pkgname=vitte\npkgver={native_version}\npkgrel=0\n"
                f"pkgdesc='Vitte compiler and tools'\nurl='https://vitte-lang.org'\n"
                f"arch=\"{native_arch}\"\nlicense='GPL-3.0-only LicenseRef-VFPL-1.0'\ndepends=\"{deps}\"\n"
                "source='payload.tar.gz'\noptions='!strip'\n"
                "builddir=\"$srcdir/payload\"\n"
                'package() {\n  mkdir -p "$pkgdir/opt/vitte"\n'
                '  cp -a "$builddir/." "$pkgdir/opt/vitte/"\n}\n'
                f"sha512sums=\"{hashlib.sha512(archive.read_bytes()).hexdigest()}  payload.tar.gz\"\n")
            run("abuild", "-d", "-P", str(work / "packages"), cwd=work)
            candidates = list(work.rglob("*.apk"))
            if len(candidates) != 1:
                raise ValueError("expected exactly one APK")
            result = candidates[0]
        final = out / result.name
        if final.exists():
            raise ValueError(f"output exists: {final}")
        shutil.copy2(result, final)
        return final


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True)
    parser.add_argument("--arch", choices=ELF, required=True)
    parser.add_argument("--abi", default="unknown")
    parser.add_argument("--format", choices=("tar.gz", "tar.xz", *DIST), required=True)
    parser.add_argument("--distro", default=distro_id())
    parser.add_argument("--dependency", action="append", default=[])
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    output = args.output or ROOT / "out" / vitte_version() / "linux" / args.arch / args.format
    try:
        artifact = build(args.format, args.stage.resolve(), args.arch, args.abi,
                         args.distro, args.dependency, output.resolve())
        checksum = digest(artifact)
        artifact.with_name(artifact.name + ".sha256").write_text(f"{checksum}  {artifact.name}\n")
        print(artifact)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        print(f"packaging failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
