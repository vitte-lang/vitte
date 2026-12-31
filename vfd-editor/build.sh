#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH='' cd -- "$script_dir/.." && pwd)

make -C "$root" .bin/vitte .bin/vittec
mkdir -p "$script_dir/build/bin"
VITTE_ROOT=$root \
VITTEC=$root/.bin/vittec \
VITTE_PATH="$script_dir/src:$root/package${VITTE_PATH:+:$VITTE_PATH}" \
	"$root/.bin/vitte" build "$script_dir/src/main.vit" \
	--main-symbol editor_entry \
	--link-file "$script_dir/src/platform/arguments.c" \
	--link-file "$script_dir/src/platform/launcher.c" \
	--link-file "$script_dir/src/platform/native.c" \
	-o "$script_dir/build/bin/vfd-e"

printf 'Built %s\n' "$script_dir/build/bin/vfd-e"
