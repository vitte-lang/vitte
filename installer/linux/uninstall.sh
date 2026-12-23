#!/usr/bin/env bash
set -euo pipefail
case $(uname -s) in Linux) ;; *) printf 'Vitte Linux uninstaller must run on Linux\n' >&2; exit 2 ;; esac
script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
if [[ ${1:-} == --gui ]]; then
	shift
	exec "$script_dir/gui/uninstall/vitte-uninstall-gui.sh" "$@"
fi
exec "$script_dir/../common/uninstall.sh" "$@"
