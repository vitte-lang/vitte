#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
repo_root=$(CDPATH= cd -- "$script_dir/../../.." && pwd -P)
output_dir=${1:-"$repo_root/out/windows-x64-docker"}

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

image=vitte-windows-cross-x64:ubuntu-24.04
docker build --platform linux/arm64 --tag "$image" --file "$script_dir/Dockerfile" "$script_dir"
docker run --rm --platform linux/arm64 \
	--env "VITTE_VERSION_OVERRIDE=${VITTE_VERSION_OVERRIDE:-}" \
	--workdir /src \
	--mount "type=bind,src=$repo_root,dst=/src,readonly" \
	--mount "type=bind,src=$output_dir,dst=/out" \
	"$image"

printf 'Cross-compiled Windows x86_64 payload: %s\n' "$output_dir"
