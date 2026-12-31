#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
repo_root=$(CDPATH= cd -- "$script_dir/../../.." && pwd -P)
output_dir=${1:-"$repo_root/out/windows-all-in-one"}

case "$output_dir" in
	/*) ;;
	*) output_dir="$repo_root/$output_dir" ;;
esac
mkdir -p -- "$output_dir"
output_dir=$(CDPATH= cd -- "$output_dir" && pwd -P)
if [ -n "$(find "$output_dir" -mindepth 1 -maxdepth 1 -print -quit)" ]; then
	printf '%s\n' "Refusing to overwrite a non-empty output directory: $output_dir" >&2
	exit 2
fi

temp_root=$(mktemp -d "${TMPDIR:-/tmp}/vitte-windows-installer.XXXXXX")
trap 'rm -rf "$temp_root"' EXIT HUP INT TERM
payload="$temp_root/payload"
source_version=$(tr -d '\r\n' < "$repo_root/VERSION")
version=${VITTE_VERSION_OVERRIDE:-$source_version}
if ! printf '%s\n' "$version" | grep -Eq '^[0-9][A-Za-z0-9._+-]*$'; then
	printf 'Unsupported Vitte version string: %s\n' "$version" >&2
	exit 2
fi
artifact="Vitte-${version}-Setup-x64-Experimental.exe"
version_source="VERSION ($source_version)"
if [ -n "${VITTE_VERSION_OVERRIDE:-}" ]; then
	version_source="VITTE_VERSION_OVERRIDE=$version; checkout VERSION=$source_version"
fi

"$script_dir/build.sh" "$payload"
"$script_dir/test-wine.sh" "$payload"

docker build --platform linux/arm64 --tag vitte-windows-installer-x64:ubuntu-24.04 \
	--file "$script_dir/Dockerfile.installer" "$script_dir"
docker run --rm --platform linux/arm64 \
	--env "VITTE_VERSION_OVERRIDE=$version" \
	--mount "type=bind,src=$repo_root,dst=/src,readonly" \
	--mount "type=bind,src=$payload,dst=/payload,readonly" \
	--mount "type=bind,src=$output_dir,dst=/out" \
	vitte-windows-installer-x64:ubuntu-24.04

"$script_dir/test-installer-wine.sh" "$payload" "$output_dir/$artifact" "$output_dir"
cp "$payload/cross-build.json" "$output_dir/cross-build.json"
cp "$payload/wine-test.json" "$output_dir/wine-test.json"
(
	cd "$output_dir"
	sha256sum --check "$artifact.sha256"
)
cat > "$output_dir/BUILD-INFO.txt" <<EOF
Vitte $version Windows x64 experimental single-file installer

Artifact: $artifact
Version source: $version_source
Architecture: x86_64 Windows
Build: Docker on macOS, with a Linux cross-compiler container
Execution checks: Wine in Docker; no native Windows machine was used
Installer lifecycle: not validated; Wine could not load the 32-bit NSIS setup (status c0000018)
Windows LLVM and native PE/COFF support have not been validated; no Windows payload is produced
MinGW-w64 x86_64 GCC: required separately to compile Vitte programs
EOF

printf '\nInstaller and validation reports: %s\n' "$output_dir"
