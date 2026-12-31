#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
repo_root=$(CDPATH= cd -- "$script_dir/../../.." && pwd -P)
payload=${1:?usage: test-installer-wine.sh PAYLOAD_DIR INSTALLER_FILE OUTPUT_DIR}
installer=${2:?usage: test-installer-wine.sh PAYLOAD_DIR INSTALLER_FILE OUTPUT_DIR}
output_dir=${3:?usage: test-installer-wine.sh PAYLOAD_DIR INSTALLER_FILE OUTPUT_DIR}

case "$payload" in
	/*) ;;
	*) payload="$repo_root/$payload" ;;
esac
case "$installer" in
	/*) ;;
	*) installer="$repo_root/$installer" ;;
esac
case "$output_dir" in
	/*) ;;
	*) output_dir="$repo_root/$output_dir" ;;
esac

payload=$(CDPATH= cd -- "$payload" && pwd -P)
installer=$(CDPATH= cd -- "$(dirname -- "$installer")" && pwd -P)/$(basename -- "$installer")
output_dir=$(CDPATH= cd -- "$output_dir" && pwd -P)
if [ ! -f "$payload/cross-build.json" ] || [ ! -s "$installer" ]; then
	printf '%s\n' 'Payload report or Windows installer is missing.' >&2
	exit 2
fi

image=vitte-windows-wine-x64:ubuntu-24.04
docker run --rm --platform linux/amd64 \
	--mount "type=bind,src=$payload,dst=/payload,readonly" \
	--mount "type=bind,src=$installer,dst=/installer/Vitte-Setup-x64-Experimental.exe,readonly" \
	--mount "type=bind,src=$output_dir,dst=/release" \
	--entrypoint /usr/local/bin/vitte-test-installer-x64-wine \
	"$image"
