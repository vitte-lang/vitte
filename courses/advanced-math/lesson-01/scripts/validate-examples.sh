#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
set -eu

lesson_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
repo_root=$(CDPATH= cd -- "$lesson_dir/../../.." && pwd)
compiler=${VITTE:-$repo_root/.bin/vitte}
export VITTE_PACKAGE_PATH=${VITTE_PACKAGE_PATH:-$repo_root/package}

printf 'Compiler: '
"$compiler" --version
for source in "$lesson_dir"/examples/[0-9][0-9]-*.vit \
	"$lesson_dir"/examples/debugging/wrong-type-fixed.vit \
	"$lesson_dir"/examples/debugging/missing-import-fixed.vit; do
	printf 'Checking %s\n' "${source#"$lesson_dir"/}"
	"$compiler" check "$source"
done

printf 'Running numerical tests\n'
"$compiler" run "$lesson_dir/tests/numerical-tests.vit"
printf 'Running Kepler capstone\n'
"$compiler" run "$lesson_dir/project/vitte-advanced-math/src/main.vit"

expect_diagnostic() {
	file=$1
	code=$2
	log=$(mktemp)
	set +e
	"$compiler" check "$file" >"$log" 2>&1
	status=$?
	set -e
	if [ "$status" -eq 0 ] || ! rg -q "error\\[$code\\]" "$log"; then
		cat "$log" >&2
		rm -f "$log"
		printf 'Expected diagnostic %s from %s\n' "$code" "$file" >&2
		exit 1
	fi
	printf 'Observed expected %s diagnostic: %s\n' "$code" "${file#"$lesson_dir"/}"
	rm -f "$log"
}
expect_diagnostic "$lesson_dir/examples/debugging/wrong-type.vit" E0401
expect_diagnostic "$lesson_dir/examples/debugging/missing-import.vit" E0501
expect_diagnostic "$lesson_dir/examples/debugging/bad-indent.vit" E0106
printf '%s\n' 'Example and diagnostic checks passed.'
