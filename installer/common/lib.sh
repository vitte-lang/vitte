#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/


vitte_info() { printf '[vitte-installer] %s\n' "$*"; }
vitte_warn() { printf '[vitte-installer] warning: %s\n' "$*" >&2; }
vitte_error() { printf '[vitte-installer] error: %s\n' "$*" >&2; }
vitte_die() { vitte_error "$*"; exit 1; }

# Keep the public installer entry points small: shared responsibilities live in
# common/{manifest,detection,cleanup,verification}. These modules are also
# copied beside the installed uninstaller by the platform packagers.
vitte_common_dir=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
source "$vitte_common_dir/manifest/manifest.sh"
source "$vitte_common_dir/detection/host.sh"
source "$vitte_common_dir/cleanup/owned-files.sh"
source "$vitte_common_dir/verification/manifest.sh"

vitte_version() {
	local root=$1 value
	value=$(cd "$root" && ./scripts/version 2>/dev/null) || value=
	if [ -z "$value" ]; then
		value=$(cat "$(dirname "${BASH_SOURCE[0]}")/version") || return 1
	fi
	printf '%s\n' "$value"
}

# Apple's pkgbuild and Windows Installer require a numeric three-part version.
# A Vitte calendar release may carry a numeric release iteration after the year;
# this maps 1.0_12.2026_3 to the native metadata version 1.12.2026.
vitte_package_version() {
	local major month year
	if [[ $1 =~ ^([0-9]+)\.[0-9]+_([0-9]+)\.([0-9]+)(_[0-9]+)?$ ]]; then
		major=${BASH_REMATCH[1]} month=${BASH_REMATCH[2]} year=${BASH_REMATCH[3]}
		printf '%s.%s.%s\n' "$major" "$month" "$year"
	elif [[ $1 =~ ^([0-9]+\.[0-9]+\.[0-9]+)([-+].*)?$ ]]; then
		printf '%s\n' "${BASH_REMATCH[1]}"
	else
		return 1
	fi
}

vitte_checksum() {
	local file=$1
	if command -v sha256sum >/dev/null 2>&1; then
		sha256sum "$file" | awk '{print $1}'
	elif command -v shasum >/dev/null 2>&1; then
		shasum -a 256 "$file" | awk '{print $1}'
	else
		return 1
	fi
}

vitte_json_escape() {
	local value=$1
	value=${value//\\/\\\\}
	value=${value//\"/\\\"}
	value=${value//$'\n'/\\n}
	value=${value//$'\r'/\\r}
	value=${value//$'\t'/\\t}
	printf '%s' "$value"
}

vitte_timestamp() {
	if date -u '+%Y-%m-%dT%H:%M:%SZ' >/dev/null 2>&1; then
		date -u '+%Y-%m-%dT%H:%M:%SZ'
	else
		printf 'unknown\n'
	fi
}

vitte_version_compare() {
	awk -v left="$1" -v right="$2" '
	function parse(value, core, parts, n, suffix, calendar, release, date) {
		sub(/^v/, "", value)
		split(value, plus, "+"); value = plus[1]
		if (value ~ /^[0-9]+\.[0-9]+_[0-9]+\.[0-9]+(_[0-9]+)?$/) {
			n = split(value, calendar, "_")
			split(calendar[1], release, ".")
			split(calendar[2], date, ".")
			core[1] = release[1] + 0
			core[2] = release[2] + 0
			core[3] = date[2] + 0
			core[4] = date[1] + 0
			core[5] = (n > 2 ? calendar[3] + 0 : 0)
			return ""
		}
		n = split(value, dash, "-"); suffix = (n > 1 ? dash[2] : "")
		n = split(dash[1], parts, ".")
		for (i = 1; i <= 3; i++) core[i] = (parts[i] ~ /^[0-9]+$/ ? parts[i] + 0 : 0)
		core[4] = 0; core[5] = 0
		return suffix
	}
	BEGIN {
		a_suffix = parse(left, a, ap); b_suffix = parse(right, b, bp)
		for (i = 1; i <= 5; i++) {
			if (a[i] > b[i]) { print 1; exit }
			if (a[i] < b[i]) { print -1; exit }
		}
		if (a_suffix == b_suffix) { print 0; exit }
		if (a_suffix == "") { print 1; exit }
		if (b_suffix == "") { print -1; exit }
		print (a_suffix > b_suffix ? 1 : -1)
	}'
}

vitte_confirm() {
	local prompt=$1 answer
	if [ "${VITTE_YES:-0}" = 1 ]; then return 0; fi
	if [ ! -t 0 ]; then
		vitte_error "$prompt (refusé : utilisez --yes pour autoriser explicitement en mode non interactif)"
		return 1
	fi
	printf '%s [y/N] ' "$prompt" >&2
	IFS= read -r answer || return 1
	case $answer in y|Y|yes|YES|o|O|oui|OUI) return 0 ;; *) return 1 ;; esac
}

vitte_admin() {
	if [ "$(id -u)" -eq 0 ]; then "$@"; return $?; fi
	command -v sudo >/dev/null 2>&1 || { vitte_error 'sudo est nécessaire pour cette opération système'; return 1; }
	if [ "${VITTE_YES:-0}" = 1 ]; then
		sudo -n true >/dev/null 2>&1 || { vitte_error 'mode non interactif : des justificatifs sudo déjà en cache sont requis'; return 1; }
	else
		vitte_confirm 'Autoriser une opération administrateur ?' || return 1
		sudo -v || return 1
	fi
	sudo env PATH="$PATH" "$@"
}

