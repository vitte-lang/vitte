#!/bin/sh
set -eu

root=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
cc=${CC:-cc}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/vitte-io-bench.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

case $(uname -s) in
	Darwin|Linux|FreeBSD|OpenBSD|NetBSD) ;;
	*) echo 'This descriptor benchmark currently requires a POSIX host.' >&2; exit 2 ;;
esac


"$cc" -std=c11 -D_XOPEN_SOURCE=700 -DVITTE_IO_BENCHMARK \
	-Wall -Wextra -Werror -pedantic \
	-I"$root/rt" -o "$tmp/io-benchmark" \
	"$root/tests/io/benchmark.c" "$root/rt/vitte_io.c" -lm
"$tmp/io-benchmark"
