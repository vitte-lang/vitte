#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

# Read-only macOS toolchain diagnostic for Vitte's LLVM backend.
set -euo pipefail
case $(uname -s) in Darwin) ;; *) printf 'diagnose.sh: macOS only\n' >&2; exit 2 ;; esac
script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
root=$(CDPATH='' cd -- "$script_dir/../.." && pwd -P)

if [[ ${1:-} == --help || ${1:-} == -h ]]; then
	cat <<'HELP'
Usage: diagnose.sh [--help]

Checks the local macOS architecture, Apple Command Line Tools, LLVM toolchain,
Swift packaging tools, and installer dry-run. It makes no persistent changes.
HELP
	exit 0
fi

failures=0
ok()   { printf '[OK]   %s\n' "$*"; }
fail() { printf '[FAIL] %s\n' "$*" >&2; failures=$((failures + 1)); }
skip() { printf '[SKIP] %s\n' "$*"; }
info() { printf '[INFO] %s\n' "$*"; }

case $(uname -m) in
	arm64|aarch64) ok "architecture: Apple Silicon ($(uname -m))" ;;
	x86_64) ok 'architecture: Intel x86_64' ;;
	*) fail "unsupported architecture: $(uname -m)" ;;
esac

if xcode-select -p >/dev/null 2>&1; then ok "Xcode CLT: $(xcode-select -p)"; else fail 'Xcode CLT missing (run xcode-select --install)'; fi

if command -v python3 >/dev/null 2>&1 && python3 "$root/scripts/llvm_toolchain.py" --select --minimum 23.1.8 >/dev/null 2>&1; then
	llvm_config=$(python3 "$root/scripts/llvm_toolchain.py" --select --minimum 23.1.8)
	ok "LLVM toolchain: $llvm_config ($($llvm_config --version))"
else
	fail 'LLVM 23.1.8 or newer with required components was not found'
fi

if command -v xcrun >/dev/null 2>&1; then
	sdk_path=$(xcrun --sdk macosx --show-sdk-path 2>/dev/null || true)
	if [[ -n $sdk_path && -d $sdk_path ]]; then ok "macOS SDK: $sdk_path"; else fail 'macOS SDK could not be located'; fi
else
	fail 'xcrun is missing (install Xcode CLT)'
fi

if command -v swiftc >/dev/null 2>&1; then ok "swiftc: $(command -v swiftc)"; else skip 'swiftc unavailable; graphical uninstaller cannot be built'; fi
if command -v lipo >/dev/null 2>&1; then ok "lipo: $(command -v lipo)"; else fail 'lipo is missing'; fi

if [[ -n ${llvm_config:-} ]]; then
	if make --no-print-directory -C "$root" LLVM_CONFIG="$llvm_config" llvm-native-check; then
		ok 'LLVM native smoke suite passed'
	else
		fail 'LLVM native smoke suite failed'
	fi
fi

dryrun_output=$(bash "$root/installer/common/install.sh" --dry-run --no-deps --prefix "/tmp/vitte-diagnose-dryrun-$$" 2>&1) && dryrun_exit=0 || dryrun_exit=$?
if ((dryrun_exit == 0)); then
	ok 'installer dry-run passed'
	info "dry-run output: $(printf '%s' "$dryrun_output" | head -3 | tr '\n' '|')"
else
	fail "installer dry-run exited $dryrun_exit"
	printf '%s\n' "$dryrun_output" | head -20 >&2 || true
fi

if ((failures == 0)); then printf '\n[PASS] All checked items passed or were skipped.\n'; exit 0; fi
printf '\n[FAIL] %d diagnostic check(s) failed.\n' "$failures" >&2
exit 1
