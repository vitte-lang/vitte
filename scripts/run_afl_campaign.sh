#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

if [ "$#" -lt 1 ]; then
	echo "usage: $0 compiler-check|compiler-llvm|lsp" >&2
	exit 2
fi
mode=$1
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
afl_fuzz=${AFL_FUZZ:-afl-fuzz}
target=${VITTE_AFL_TARGET:-}
output_root=${VITTE_AFL_OUTPUT:-"$root/.cache/fuzz/afl"}
export VITTE_ROOT=${VITTE_ROOT:-"$root"}
export VITTE_PATH=${VITTE_PATH:-"$root/package"}

command -v "$afl_fuzz" >/dev/null 2>&1 || {
	echo "AFL++ afl-fuzz was not found: $afl_fuzz" >&2
	exit 2
}
case "$mode" in
	compiler-check|compiler-llvm)
		if [ -z "$target" ]; then target="$root/.bin/vittec"; fi
		[ -x "$target" ] || { echo "compiler target is not executable: $target" >&2; exit 2; }
		corpus="$root/tests/fuzz/corpus/afl-source"
		case "$mode" in
			compiler-check) set -- "$target" --check @@ ;;
			compiler-llvm) set -- "$target" --emit=llvm-ir @@ ;;
		esac
		;;
	lsp)
		if [ -z "$target" ]; then target="$root/.bin/vitte-lsp"; fi
		[ -x "$target" ] || { echo "LSP target is not executable: $target" >&2; exit 2; }
		corpus="$root/tests/fuzz/corpus/afl-jsonrpc"
		set -- "$target" --stdio
		;;
	*) echo "unknown AFL++ campaign: $mode" >&2; exit 2 ;;
esac

output="$output_root/$mode"
mkdir -p "$output_root"
if [ -f "$output/main/fuzzer_stats" ]; then
	input_option=-
else
	input_option=$corpus
fi
exec "$afl_fuzz" -i "$input_option" -o "$output" -M main -- "$@"
