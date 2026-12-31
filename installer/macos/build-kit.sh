#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
root=$(CDPATH='' cd -- "$script_dir/../.." && pwd -P)
source "$root/installer/common/lib.sh"

output="$root/dist/macos/vitte-macos-universal.pkg"
package_args=()

usage() {
	cat <<'EOF'
Usage: build-kit.sh [--output FILE.pkg] [--output-dir DIR]
                    [--adhoc | --production] [--skip-tests]
                    [--signing-identity ID] [--code-signing-identity ID]
                    [--notarize-profile PROFILE] [--notarize-keychain FILE]
                    [--help|--version]

Builds one macOS Universal 2 installer named vitte-macos-universal.pkg.
It also writes SHA-256, metadata and verification report sidecars.
The default --adhoc mode is for local testing only. Official release builds
must use --production with valid Developer ID identities and a notarytool
keychain profile. Production builds fail closed if signing, notarization,
stapling or Gatekeeper assessment fails.
EOF
}

while (($#)); do
	case $1 in
		--help|-h) usage; exit 0 ;;
		--version) printf 'vitte-installer %s\n' "$(vitte_version "$root")"; exit 0 ;;
		--output) (($# >= 2)) || vitte_die '--output needs a file path'; output=$2; shift 2 ;;
		--output-dir) (($# >= 2)) || vitte_die '--output-dir needs a directory'; output=$2/vitte-macos-universal.pkg; shift 2 ;;
		--skip-tests|--adhoc|--production) package_args+=("$1"); shift ;;
		--signing-identity|--code-signing-identity|--notarize-profile|--notarize-keychain)
			(($# >= 2)) || vitte_die "$1 needs a value"
			package_args+=("$1" "$2")
			shift 2
			;;
		--all-archs) vitte_die '--all-archs was replaced by the single Universal 2 installer' ;;
		*) vitte_die "unknown option: $1" ;;
	esac
done

exec "$script_dir/package.sh" "${package_args[@]}" --output "$output"
