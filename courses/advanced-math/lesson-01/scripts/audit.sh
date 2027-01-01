#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
lesson_dir=$(CDPATH= cd -- "$script_dir/.." && pwd)
repo_root=$(CDPATH= cd -- "$lesson_dir/../../.." && pwd)
compiler=${VITTE:-$repo_root/.bin/vitte}

printf '%s\n' '=== Compiler selected for this audit ==='
"$compiler" --version
printf '%s\n' '=== Registry metadata ==='
"$compiler" search math
"$compiler" info math
printf '%s\n' '=== Real package install attempt in a disposable project ==='
set +e
"$script_dir/install-math.sh"
install_status=$?
set -e
if [ "$install_status" -ne 0 ]; then
	printf 'The registry install is currently blocked (exit %s); local source checks continue.\n' "$install_status"
fi
printf '%s\n' '=== Math source package tests ==='
(
	cd "$repo_root/package/math"
	VITTE_PACKAGE_PATH="$repo_root/package" "$compiler" package test
)
printf '%s\n' '=== Lesson examples, tests, and real diagnostics ==='
"$script_dir/validate-examples.sh"
