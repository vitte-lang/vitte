#!/usr/bin/env bash
set -euo pipefail
case $(uname -s) in Darwin) ;; *) printf 'Vitte macOS installer must run on macOS\n' >&2; exit 2 ;; esac
script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
exec "$script_dir/../common/install.sh" "$@"
