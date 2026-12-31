#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

compiler=${1:-.bin/vittec}
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
case $compiler in /*) ;; *) compiler=$root/$compiler ;; esac
tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/vitte-freestanding.XXXXXX")
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
source_file=$root/tests/llvm/llvm-main.vit

for option in --freestanding --no-stdlib --no-runtime --linker-script \
	--linker-script=kernel.ld --entry --entry=_start; do
	set +e
	"$compiler" build "$source_file" "$option" \
		>"$tmpdir/stdout" 2>"$tmpdir/stderr"
	actual=$?
	set -e
	if [ "$actual" -ne 1 ]; then
		cat "$tmpdir/stderr" >&2
		printf 'Expected %s to be rejected with status 1; received %s\n' \
			"$option" "$actual" >&2
		exit 1
	fi
	grep -F -e "$option is not supported" "$tmpdir/stderr" >/dev/null
done

"$compiler" capabilities | python3 -c 'import json,sys; d=json.load(sys.stdin); expected={"--freestanding","--no-stdlib","--no-runtime","--linker-script","--entry"}; assert expected.issubset(set(d["unavailableOptions"]))'
printf 'Freestanding options rejected explicitly: OK\n'
