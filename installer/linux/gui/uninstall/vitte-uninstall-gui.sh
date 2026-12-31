#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
uninstaller=$(CDPATH='' cd -- "$here/../.." && pwd -P)/uninstall.sh
log=${VITTE_UNINSTALL_LOG:-${TMPDIR:-/tmp}/vitte-gui-uninstall-$(date +%Y%m%d-%H%M%S).log}
if [[ -z ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then printf 'No graphical display. CLI: %s --prefix DIR\n' "$uninstaller" >&2; exit 2; fi
if command -v zenity >/dev/null 2>&1; then ui=zenity
elif command -v kdialog >/dev/null 2>&1; then ui=kdialog
else printf 'Uninstall GUI needs an existing zenity or kdialog.\n' >&2; exit 2; fi
notify_error() { if [[ $ui == zenity ]]; then zenity --error --title='Uninstall Vitte' --text="$1" --width=600; else kdialog --error "$1" --title='Uninstall Vitte'; fi; }
notify_info() { if [[ $ui == zenity ]]; then zenity --info --title='Uninstall Vitte' --text="$1" --width=600; else kdialog --msgbox "$1" --title='Uninstall Vitte'; fi; }
prefixes=("${HOME:?HOME is not set}/.local" /usr/local /opt/vitte)
found=()
for prefix in "${prefixes[@]}"; do
	manifest=$prefix/share/vitte/install-manifest.json
	if [[ -f $manifest && ! -L $manifest ]] && grep -Eq '"product"[[:space:]]*:[[:space:]]*"Vitte"' "$manifest"; then found+=("$prefix"); fi
done
if ((${#found[@]} == 0)); then notify_info 'No manifest-tracked Vitte installation found in ~/.local, /usr/local, or /opt/vitte.'; exit 0; fi
if ((${#found[@]} == 1)); then selected=${found[0]}; else
	if [[ $ui == zenity ]]; then selected=$(printf '%s\n' "${found[@]}" | zenity --list --title='Select installation' --text='Select exactly one installation to remove.' --column='Vitte prefix' --width=580 --height=320) || exit 1
	else
		options=()
		for item in "${found[@]}"; do options+=("$item" "$item"); done
		selected=$(kdialog --menu 'Select exactly one installation to remove.' "${options[@]}" --title='Select installation') || exit 1
	fi
fi
is_found=0
for item in "${found[@]}"; do [[ $item == "$selected" ]] && is_found=1; done
((is_found == 1)) || { notify_error 'Selected prefix was not detected.'; exit 2; }
version=$(sed -n 's/^[[:space:]]*"version":[[:space:]]*"\([^"]*\)"[,]\{0,1\}$/\1/p' "$selected/share/vitte/install-manifest.json" | head -n 1)
size=$(du -sh "$selected" 2>/dev/null | awk '{print $1}')
summary=$(printf 'Version: %s\nPrefix: %s\nEstimated size: %s\n\nOnly manifest-listed Vitte files with matching SHA-256 checksums will be removed. Modified files, symlinks, personal projects, shared dependencies and general editor settings are preserved. Vitte-created PATH blocks will be removed.' "$version" "$selected" "${size:-unknown}")
if [[ $ui == zenity ]]; then zenity --question --title='Review Vitte removal' --text="$summary" --width=650 --height=370 || exit 1; else kdialog --yesno "$summary" --title='Review Vitte removal' || exit 1; fi
args=(--prefix "$selected" --yes)
if [[ $selected == "${HOME}/.local" ]]; then
	if [[ $ui == zenity ]]; then zenity --question --title='Remove personal state?' --text="Also remove this user's ~/.config/vitte and ~/.local/state/vitte directories? They may contain personal Vitte settings or state." --width=600 && args+=(--complete) || true
	else kdialog --yesno "Also remove this user's ~/.config/vitte and ~/.local/state/vitte directories? They may contain personal Vitte settings or state." --title='Remove personal state?' && args+=(--complete) || true; fi
fi
mkdir -p "$(dirname "$log")"
status=0
if [[ $selected == /usr/local || $selected == /opt/vitte ]]; then
	if command -v pkexec >/dev/null 2>&1; then pkexec "$uninstaller" "${args[@]}" >"$log" 2>&1 || status=$?
	else notify_error "System uninstall requires pkexec for a native authorization prompt. It is unavailable; no files were removed.\n\nRun: sudo $uninstaller --prefix '$selected' --yes"; exit 3; fi
else "$uninstaller" "${args[@]}" >"$log" 2>&1 || status=$?
fi
if ((status != 0)); then notify_error "Uninstall did not complete (exit $status). Review $log"; exit "$status"; fi
notify_info "Vitte removal finished. Modified and unrelated files were preserved.\n\nLog: $log"
