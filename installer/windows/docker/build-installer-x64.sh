#!/usr/bin/env bash
set -euo pipefail

readonly source_root=/src
readonly payload_root=/payload
readonly output_root=/out
readonly source_version=$(tr -d '\r\n' < "$source_root/VERSION")
readonly version=${VITTE_VERSION_OVERRIDE:-$source_version}
readonly work_root=$(mktemp -d "$output_root/.vitte-installer.XXXXXX")
readonly stage_root="$work_root/stage"
readonly artifact="$output_root/Vitte-${version}-Setup-x64-Experimental.exe"
readonly license_file="$work_root/Vitte-Licenses.txt"
readonly uninstall_include="$work_root/uninstall-files.nsh"
trap 'rm -rf "$work_root"' EXIT

if [[ ! "$version" =~ ^[0-9][A-Za-z0-9._+-]*$ ]]; then
	printf 'Unsupported Vitte version string: %s\n' "$version" >&2
	exit 2
fi
if [[ -e "$artifact" ]]; then
	printf 'Refusing to overwrite an existing installer output under %s.\n' "$output_root" >&2
	rm -rf "$work_root"
	exit 2
fi

mkdir -p "$stage_root/bin" "$stage_root/lib" "$stage_root/share/vitte" \
	"$stage_root/share/docs" "$stage_root/share/examples" "$stage_root/share/licenses"
cp "$payload_root/bin/vittec.exe" "$payload_root/bin/qbe.exe" \
	"$payload_root/bin/vitte.ps1" "$payload_root/bin/vitte.cmd" "$stage_root/bin/"
cp "$payload_root/lib/libvitte.a" "$stage_root/lib/"
cp "$source_root/README.md" "$source_root/STDLIB.md" "$stage_root/share/vitte/"
cp "$source_root/docs/cli.md" "$source_root/docs/platforms.md" "$stage_root/share/docs/"
cp "$payload_root/tests/hello.vit" "$stage_root/share/examples/hello.vit"
cp "$source_root/LICENSE" "$stage_root/share/licenses/LICENSE"
cp "$source_root/COPYING" "$stage_root/share/licenses/COPYING"
cp "$source_root/rt/COPYING" "$stage_root/share/licenses/runtime-COPYING"
cp "$payload_root/licenses/QBE-LICENSE" "$stage_root/share/licenses/QBE-LICENSE"
printf '%s\n' "$version" > "$stage_root/share/vitte/version"
cat "$stage_root/share/licenses/COPYING" "$stage_root/share/licenses/LICENSE" \
	> "$license_file"
cat > "$stage_root/INSTALL-NOTES.txt" <<EOF
Vitte $version - Windows x64 experimental Docker installer

Included: Vitte compiler, QBE, static Vitte runtime, PowerShell and CMD launchers,
documentation, examples, and licenses.

To compile and run programs, install an x86_64 MinGW-w64 GCC toolchain separately
and ensure gcc.exe is available on PATH. Windows ARM64 is not supported.

This package was built and smoke-tested with Wine in Docker. It has not been
validated on a native Windows installation.
EOF

python3 - "$stage_root" "$uninstall_include" <<'PY'
from pathlib import Path
import sys

root = Path(sys.argv[1])
lines = []
files = sorted((p for p in root.rglob('*') if p.is_file()), key=lambda p: p.as_posix(), reverse=True)
directories = sorted((p for p in root.rglob('*') if p.is_dir()), key=lambda p: len(p.parts), reverse=True)
for path in files:
    rel = path.relative_to(root).as_posix().replace('/', '\\')
    if any(ch in rel for ch in ('"', '$')):
        raise SystemExit(f'Unsupported NSIS uninstall path: {rel}')
    lines.append(f'Delete "$INSTDIR\\{rel}"')
for path in directories:
    rel = path.relative_to(root).as_posix().replace('/', '\\')
    lines.append(f'RMDir "$INSTDIR\\{rel}"')
Path(sys.argv[2]).write_text('\n'.join(lines) + '\n')
PY

makensis -V3 \
	"-DPRODUCT_VERSION=$version" \
	"-DSTAGE_ROOT=$stage_root" \
	"-DOUTPUT_FILE=$artifact" \
	"-DLICENSE_FILE=$license_file" \
	"-DUNINSTALL_INCLUDE=$uninstall_include" \
	"-DSOURCE_ROOT=$source_root" \
	"$source_root/installer/windows/docker/all-in-one-x64.nsi"

test -s "$artifact"
(
	cd "$output_root"
	sha256sum "$(basename "$artifact")" > "$(basename "$artifact").sha256"
)
printf 'Built one-file Vitte Windows x64 installer: %s\n' "$artifact"
