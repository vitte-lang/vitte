#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

# Manifest path and ownership helpers shared by Linux and macOS installers.

vitte_safe_relative_path() {
	local path=$1
	case $path in ''|/*|../*|*/../*|*/..|*\\*|*\"*|*$'\n'*) return 1 ;; esac
	local path_re='^[A-Za-z0-9._/-]+( [A-Za-z0-9._/-]+)*$'
	[[ $path =~ $path_re ]] || return 1
	case /$path/ in */./*|*//*) return 1 ;; esac
	return 0
}

vitte_manifest_file=$'^[[:space:]]*\{"path":"([A-Za-z0-9._/-]+( [A-Za-z0-9._/-]+)*)","sha256":"([a-f0-9]{64})"\},?$'

vitte_manifest_entries() {
	local manifest=$1 line entry_path entry_sha
	[[ -f $manifest && ! -L $manifest ]] || return 1
	vitte_manifest_product "$manifest" || return 1
	while IFS= read -r line; do
		if [[ $line =~ $vitte_manifest_file ]]; then
			entry_path=${BASH_REMATCH[1]}
			entry_sha=${BASH_REMATCH[3]}
			vitte_safe_relative_path "$entry_path" || return 1
			printf '%s\t%s\n' "$entry_path" "$entry_sha"
		fi
	done < "$manifest"
}

vitte_manifest_directories() {
	local manifest=$1 array_contents entry
	[[ -f $manifest && ! -L $manifest ]] || return 1
	vitte_manifest_product "$manifest" || return 1
	# Accept both the pretty-printed manifests we generate and valid compact
	# JSON arrays. The path alphabet excludes quotes and commas, so extracting
	# quoted entries within this one array is unambiguous.
	array_contents=$(sed -n '/"installed_directories"[[:space:]]*:[[:space:]]*\[/,/\]/p' "$manifest" |
		sed '1s/.*\[//' | sed '$s/\].*//' |
		grep -oE '"[A-Za-z0-9._/-]+( [A-Za-z0-9._/-]+)*"' || true)
	while IFS= read -r entry; do
		entry=${entry#\"}; entry=${entry%\"}
		[[ -n $entry ]] || continue
		vitte_safe_relative_path "$entry" || return 1
		printf '%s\n' "$entry"
	done <<< "$array_contents"
}

vitte_manifest_product() {
	[[ -f $1 && ! -L $1 ]] && grep -Eq '"product"[[:space:]]*:[[:space:]]*"Vitte"' "$1"
}

vitte_manifest_path() { printf '%s/install-manifest.json\n' "${1%/}/share/vitte"; }

vitte_manifest_version() {
	sed -n 's/^[[:space:]]*"version":[[:space:]]*"\([^"]*\)"[,]\{0,1\}$/\1/p' "$1" | head -n 1
}
