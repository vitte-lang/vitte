#!/usr/bin/env python3
"""Generate offline Gentoo and Nix recipes from a Vitte source snapshot."""
import argparse
import hashlib
from pathlib import Path
import re
import sys
import tarfile
from urllib.parse import urlparse

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", required=True, type=Path,
                        help="source tar.xz with a single top-level vitte-VERSION directory")
    parser.add_argument("--source-url", required=True,
                        help="HTTPS URL where this exact archive is or will be hosted")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    version = (ROOT / "VERSION").read_text().strip()
    match = re.fullmatch(r"(\d+)\.(\d+)_(\d+)\.(\d+)(?:_(\d+))?", version)
    if not match:
        parser.error("unsupported Vitte version")
    pv = ".".join(str(int(v)) for v in match.groups() if v is not None)
    url = urlparse(args.source_url)
    if url.scheme != "https" or not url.netloc or not re.fullmatch(r"[A-Za-z0-9:/._%+-]+", args.source_url):
        parser.error("source URL must be a plain HTTPS URL")
    with tarfile.open(args.archive, "r:xz") as archive:
        members = archive.getmembers()
        if not members or any(m.name != f"vitte-{version}" and not m.name.startswith(f"vitte-{version}/") for m in members):
            parser.error("archive root must match the Vitte version")
        if any(m.issym() or m.islnk() or ".." in Path(m.name).parts for m in members):
            parser.error("archive links and traversal are not accepted")
    data = args.archive.read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    sha512 = hashlib.sha512(data).hexdigest()
    blake = hashlib.blake2b(data).hexdigest()
    out = args.output or ROOT / "out" / version / "linux" / "recipes"
    out.mkdir(parents=True, exist_ok=True)
    gentoo = out / "gentoo/dev-lang/vitte"
    nix = out / "nix"
    gentoo.mkdir(parents=True, exist_ok=True)
    nix.mkdir(parents=True, exist_ok=True)
    filename = f"vitte-{pv}.tar.xz"
    ebuild = f'''EAPI=8

DESCRIPTION="Vitte compiler and tools"
HOMEPAGE="https://vitte-lang.org/"
SRC_URI="{args.source_url} -> {filename}"
S="${{WORKDIR}}/vitte-{version}"
LICENSE="GPL-3 VITTEFOUNDATION-PUBLIC-LICENSE"
SLOT="0"
KEYWORDS=""
DEPEND=">=sys-devel/llvm-23.1.8:="
RDEPEND="${{DEPEND}} dev-lang/python sys-devel/gcc sys-devel/binutils"
BDEPEND="dev-build/make dev-lang/python"

src_compile() {{
    emake clean LLVM_CONFIG="${{EPREFIX}}/usr/lib/llvm/23/bin/llvm-config"
    emake LLVM_CONFIG="${{EPREFIX}}/usr/lib/llvm/23/bin/llvm-config"
}}

src_install() {{
    emake LLVM_CONFIG="${{EPREFIX}}/usr/lib/llvm/23/bin/llvm-config" PREFIX="${{EPREFIX}}/usr" BINDIR="${{EPREFIX}}/usr/bin" DESTDIR="${{D}}" install
}}
'''
    (gentoo / f"vitte-{pv}.ebuild").write_text(ebuild)
    licenses = out / "gentoo/licenses"
    licenses.mkdir(parents=True, exist_ok=True)
    (licenses / "VITTEFOUNDATION-PUBLIC-LICENSE").write_bytes((ROOT / "LICENSE").read_bytes())
    (gentoo / "Manifest").write_text(f"DIST {filename} {len(data)} BLAKE2B {blake} SHA512 {sha512}\n")
    flake = '''{
  description = "Vitte compiler";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      each = nixpkgs.lib.genAttrs systems;
    in {
      packages = each (system:
        let
          pkgs = import nixpkgs { inherit system; };
          llvm = pkgs.llvmPackages_23 or (throw "LLVM 23 is unavailable in this nixpkgs revision");
        in {
          default = assert pkgs.lib.versionAtLeast llvm.llvm.version "23.1.8"; pkgs.stdenv.mkDerivation {
            pname = "vitte";
            version = "@VERSION@";
            src = builtins.fetchurl { url = "@URL@"; sha256 = "@SHA@"; };
            nativeBuildInputs = [ pkgs.gnumake pkgs.python3 llvm.clang ];
            buildInputs = [ llvm.llvm ];
            LLVM_CONFIG = "${llvm.llvm.dev}/bin/llvm-config";
            CC = "clang";
            CXX = "clang++";
            buildPhase = ''
              runHook preBuild
              make clean
              make
              runHook postBuild
            '';
            installPhase = ''
              runHook preInstall
              make PREFIX="$out" BINDIR="$out/bin" install
              runHook postInstall
            '';
          };
        });
    };
}
'''
    (nix / "flake.nix").write_text(flake.replace("@VERSION@", version)
                                   .replace("@URL@", args.source_url).replace("@SHA@", sha))
    (out / "README.txt").write_text(
        f"Source SHA-256: {sha}\n"
        "The URL must host the exact supplied archive. No upload was performed.\n"
        "Gentoo keywords are intentionally empty until native tests pass.\n"
        "Add the Vitte license text to the overlay's licenses directory.\n"
        "For Nix, generate flake.lock and test each system before release.\n")
    print(out)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, tarfile.TarError) as error:
        print(f"recipe generation failed: {error}", file=sys.stderr)
        sys.exit(1)
