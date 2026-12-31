#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
root=$(CDPATH='' cd -- "$here/../../../../" && pwd -P)
installer=$root/installer/linux/install.sh
log=${VITTE_INSTALL_LOG:-${TMPDIR:-/tmp}/vitte-gui-install-$(date +%Y%m%d-%H%M%S).log}

if [[ -z ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then printf 'No graphical display. Run: %s --user|--system\n' "$installer" >&2; exit 2; fi
if command -v zenity >/dev/null 2>&1; then ui=zenity
elif command -v kdialog >/dev/null 2>&1; then ui=kdialog
else printf 'Install GUI needs an existing zenity or kdialog (no GUI dependency is installed).\n' >&2; exit 2; fi
version=$(cd "$root" && ./scripts/version)
arch=$(uname -m)
distro=Linux
[[ ! -r /etc/os-release ]] || distro=$(. /etc/os-release; printf '%s' "${PRETTY_NAME:-$ID}")
if [[ $ui == zenity ]]; then
	scope=$(zenity --list --radiolist --title='Install Vitte' --text="Vitte $version\n$distro · $arch\n\nChoose installation scope." --column='' --column='Scope' TRUE 'User only (~/.local)' FALSE 'System (/usr/local)' --width=600 --height=300) || exit 1
else
	scope=$(kdialog --radiolist "Choose installation scope for Vitte $version on $distro ($arch)." user 'User only (~/.local)' on system 'System (/usr/local)' off --title='Install Vitte') || exit 1
fi
if [[ $scope == user || $scope == 'User only (~/.local)' ]]; then prefix=${HOME:?HOME is not set}/.local; scope=user
else prefix=/usr/local; scope=system; fi
if [[ $scope == user ]]; then
	if [[ $ui == zenity ]]; then prefix=$(zenity --entry --title='Install location' --text='Absolute prefix:' --entry-text="$prefix") || exit 1
	else prefix=$(kdialog --inputbox 'Absolute install prefix:' "$prefix" --title='Install location') || exit 1; fi
fi
[[ $prefix == /* && $prefix != / && $prefix != *'/../'* && $prefix != */.. ]] || { if [[ $ui == zenity ]]; then zenity --error --text='The prefix must be absolute and contain no parent traversal.'; else kdialog --error 'The prefix must be absolute and contain no parent traversal.'; fi; exit 2; }
summary=$(printf 'Version: %s\nDistribution: %s\nArchitecture: %s\nScope: %s\nDestination: %s\n\nInstalls compiler and CLI, runtime, every discovered .vitl module, documentation, examples, syntax data, bundled editor support, and a checksum-aware uninstaller. Runs repository checks and verifies the live installation. Missing system dependencies may require package manager access. No editor or GUI toolkit is installed by this dialog. System scope requires already-authorized sudo access.' "$version" "$distro" "$arch" "$scope" "$prefix")
if [[ $ui == zenity ]]; then zenity --question --title='Review Vitte installation' --text="$summary" --width=650 --height=380 || exit 1
else kdialog --yesno "$summary" --title='Review Vitte installation' || exit 1; fi
mkdir -p "$(dirname "$log")"
set +e
if [[ $ui == zenity ]]; then
	if [[ $scope == user ]]; then
		"$installer" --prefix "$prefix" --yes --configure-path 2>&1 | while IFS= read -r line; do printf '%s\n' "$line" >> "$log"; printf '# %s\n' "$line"; done | zenity --progress --pulsate --auto-close --no-cancel --title='Installing Vitte' --text='Building, checking, installing and verifying Vitte…'
	else
		"$installer" --prefix "$prefix" --yes 2>&1 | while IFS= read -r line; do printf '%s\n' "$line" >> "$log"; printf '# %s\n' "$line"; done | zenity --progress --pulsate --auto-close --no-cancel --title='Installing Vitte' --text='Building, checking, installing and verifying Vitte…'
	fi
	status=${PIPESTATUS[0]}
else
	if [[ $scope == user ]]; then "$installer" --prefix "$prefix" --yes --configure-path >"$log" 2>&1; else "$installer" --prefix "$prefix" --yes >"$log" 2>&1; fi
	status=$?
fi
set -e
if ((status != 0)); then message="Installation failed with exit code $status. Review the log at $log."; if [[ $ui == zenity ]]; then zenity --error --title='Vitte installation failed' --text="$message" --width=580; else kdialog --error "$message"; fi; exit "$status"; fi
message="Vitte $version was installed and verified at $prefix.\n\nLog: $log\n\nCommands: vitte check file.vit, vitte build file.vit, vitte run file.vit."
if [[ $ui == zenity ]]; then zenity --info --title='Vitte installed' --text="$message" --width=600; else kdialog --msgbox "$message" --title='Vitte installed'; fi
