#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
repo_root=$(CDPATH= cd -- "$script_dir/../../.." && pwd -P)
payload=${1:-"$repo_root/out/windows-x64-docker"}

case "$payload" in
	/*) ;;
	*) payload="$repo_root/$payload" ;;
esac

payload=$(CDPATH= cd -- "$payload" && pwd -P)
if [ ! -f "$payload/cross-build.json" ]; then
	printf 'Cross-build payload report is missing: %s/cross-build.json\n' "$payload" >&2
	exit 2
fi

image=vitte-windows-wine-x64:ubuntu-24.04
docker build --platform linux/amd64 --tag "$image" \
	--file "$script_dir/Dockerfile.wine-test" "$script_dir"
docker run --rm --platform linux/amd64 \
	--mount "type=bind,src=$payload,dst=/payload" \
	"$image"
