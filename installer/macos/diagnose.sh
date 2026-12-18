#!/usr/bin/env bash
# installer/macos/diagnose.sh — read-only macOS installation environment diagnostic.
# Reports [OK] / [FAIL] / [SKIP] for each component required by the arm64
# and x86_64 Vitte installation paths. Makes no persistent changes.
set -euo pipefail
case $(uname -s) in Darwin) ;; *) printf 'diagnose.sh: macOS only\n' >&2; exit 2 ;; esac
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
root=$(CDPATH= cd -- "$script_dir/../.." && pwd -P)

if [[ ${1:-} == --help || ${1:-} == -h ]]; then
	cat <<'EOF'
Usage: diagnose.sh [--help]

Read-only diagnostic for the Vitte macOS installation environment.
Reports each required component with [OK], [FAIL], or [SKIP].
Makes no persistent changes; all temp files are cleaned on exit.
Exit code 0 if every checked item passes or is skipped, 1 if any fail.
EOF
	exit 0
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/vitte-diagnose.XXXXXX")
cleanup() { rm -rf -- "$tmp"; }
trap cleanup EXIT HUP INT TERM

failures=0
ok()   { printf '[OK]   %s\n' "$*"; }
fail() { printf '[FAIL] %s\n' "$*" >&2; failures=$((failures + 1)); }
skip() { printf '[SKIP] %s\n' "$*"; }
info() { printf '[INFO] %s\n' "$*"; }

# --- 1. Architecture ---
host_os=$(uname -s)
host_arch=$(uname -m)
info "uname -s : $host_os"
info "uname -m : $host_arch"
case $host_arch in
	arm64|aarch64) ok "architecture: Apple Silicon ($host_arch)" ;;
	x86_64)        ok "architecture: Intel x86_64 ($host_arch)" ;;
	*)             fail "architecture: unrecognised ($host_arch)" ;;
esac

# --- 2. Xcode Command Line Tools ---
if xcode-select -p >/dev/null 2>&1; then
	clt_path=$(xcode-select -p)
	ok "Xcode CLT: $clt_path"
else
	fail "Xcode CLT: not installed (run: xcode-select --install)"
fi

# --- 3. QBE available ---
if command -v qbe >/dev/null 2>&1; then
	qbe_path=$(command -v qbe)
	ok "QBE: $qbe_path"
	qbe_available=1
else
	fail "QBE: not found (run: brew install qbe)"
	qbe_available=0
fi

# --- 4 & 5. QBE backends ---
if ((qbe_available)); then
	qbe_help=$(qbe -h 2>&1 || true)
	if printf '%s\n' "$qbe_help" | grep -q 'arm64_apple'; then
		ok "QBE backend arm64_apple: present"
		qbe_arm64=1
	else
		fail "QBE backend arm64_apple: not reported by qbe -h"
		qbe_arm64=0
	fi
	if printf '%s\n' "$qbe_help" | grep -q 'amd64_apple'; then
		ok "QBE backend amd64_apple: present"
		qbe_amd64=1
	else
		fail "QBE backend amd64_apple: not reported by qbe -h"
		qbe_amd64=0
	fi
else
	skip "QBE backend arm64_apple: QBE unavailable"
	skip "QBE backend amd64_apple: QBE unavailable"
	qbe_arm64=0; qbe_amd64=0
fi

# --- 6. QBE arm64_apple code generation smoke ---
if ((qbe_arm64)); then
	cat > "$tmp/smoke.ssa" <<'SSA'
export function w $main() {
@start
	ret 0
}
SSA
	if qbe -t arm64_apple -o "$tmp/smoke_arm64.s" "$tmp/smoke.ssa" 2>"$tmp/qbe_arm64.err" \
			&& [[ -s "$tmp/smoke_arm64.s" ]]; then
		ok "QBE arm64_apple code generation: produced $(wc -l < "$tmp/smoke_arm64.s") lines"
	else
		fail "QBE arm64_apple code generation failed"
		[[ -f "$tmp/qbe_arm64.err" ]] && cat "$tmp/qbe_arm64.err" >&2 || true
	fi
else
	skip "QBE arm64_apple code generation: backend unavailable"
fi

# --- 7. Mach-O section rewriting ---
# Apply the exact sed from scripts/vitte to a synthetic QBE .s file and verify
# every ELF-style section name is translated to its Mach-O counterpart.
cat > "$tmp/elf_sections.s" <<'ASM'
.section ".data.foo"
.section ".bss.bar"
.section ".text.main","ax"
.section ".init_array"
.section ".fini_array"
.section ".test_array","aw"
ASM
sed -E \
	-e 's/^\.section "\.data\.[^"]*"$/.section __DATA,__data/' \
	-e 's/^\.section "\.bss\.[^"]*"$/.section __DATA,__data/' \
	-e 's/^\.section "\.text\.[^"]*","ax"$/.section __TEXT,__text,regular,pure_instructions/' \
	-e 's/^\.section "\.init_array"$/.section __DATA,__mod_init_func/' \
	-e 's/^\.section "\.fini_array"$/.section __DATA,__mod_term_func/' \
	-e 's/^\.section "\.test_array","aw"$/.section __DATA,__vitte_tests/' \
	"$tmp/elf_sections.s" > "$tmp/macho_sections.s"
rewrite_ok=1
grep -q '__TEXT,__text' "$tmp/macho_sections.s" || { fail 'section rewriting: .text not translated'; rewrite_ok=0; }
grep -q '__DATA,__data' "$tmp/macho_sections.s" || { fail 'section rewriting: .data not translated'; rewrite_ok=0; }
grep -q '__DATA,__mod_init_func' "$tmp/macho_sections.s" || { fail 'section rewriting: .init_array not translated'; rewrite_ok=0; }
grep -q '__DATA,__mod_term_func' "$tmp/macho_sections.s" || { fail 'section rewriting: .fini_array not translated'; rewrite_ok=0; }
grep -q '__DATA,__vitte_tests' "$tmp/macho_sections.s" || { fail 'section rewriting: .test_array not translated'; rewrite_ok=0; }
if grep -qE '\.section "\.' "$tmp/macho_sections.s"; then
	fail "section rewriting: untranslated ELF sections remain in output"
	rewrite_ok=0
fi
((rewrite_ok)) && ok "Mach-O section rewriting: all 6 patterns correctly translated"

# --- 8. Swift compiler ---
if command -v swiftc >/dev/null 2>&1; then
	swiftc_path=$(command -v swiftc)
	ok "swiftc: $swiftc_path"
	swiftc_available=1
else
	skip "swiftc: not found (install Xcode or Xcode CLT)"
	swiftc_available=0
fi

# --- 9. macOS SDK path ---
if command -v xcrun >/dev/null 2>&1; then
	sdk_path=$(xcrun --sdk macosx --show-sdk-path 2>/dev/null || true)
	if [[ -n $sdk_path && -d $sdk_path ]]; then
		ok "macOS SDK: $sdk_path"
		sdk_available=1
	else
		fail "macOS SDK: xcrun --sdk macosx --show-sdk-path returned empty or non-existent path"
		sdk_available=0
	fi
else
	fail "xcrun: not found (install Xcode CLT)"
	sdk_available=0
fi

# --- 10 & 11. swiftc arm64 and x86_64 targets ---
if ((swiftc_available && sdk_available)); then
	cat > "$tmp/hello.swift" <<'SWIFT'
import Foundation
print("ok")
SWIFT
	swift_arm64_ok=0
	swift_x86_64_ok=0
	if swiftc -sdk "$sdk_path" -target arm64-apple-macosx11.0 \
			"$tmp/hello.swift" -o "$tmp/hello_arm64" \
			>"$tmp/swiftc_arm64.out" 2>&1 \
			&& [[ -f "$tmp/hello_arm64" && -s "$tmp/hello_arm64" ]]; then
		ok "swiftc -target arm64-apple-macosx11.0: binary produced"
		swift_arm64_ok=1
	else
		fail "swiftc -target arm64-apple-macosx11.0: compilation failed"
		cat "$tmp/swiftc_arm64.out" >&2 || true
	fi
	if swiftc -sdk "$sdk_path" -target x86_64-apple-macosx11.0 \
			"$tmp/hello.swift" -o "$tmp/hello_x86_64" \
			>"$tmp/swiftc_x86_64.out" 2>&1 \
			&& [[ -f "$tmp/hello_x86_64" && -s "$tmp/hello_x86_64" ]]; then
		ok "swiftc -target x86_64-apple-macosx11.0: binary produced"
		swift_x86_64_ok=1
	else
		fail "swiftc -target x86_64-apple-macosx11.0: compilation failed"
		cat "$tmp/swiftc_x86_64.out" >&2 || true
	fi

	# --- 12. lipo universal binary ---
	if ((swift_arm64_ok && swift_x86_64_ok)); then
		if lipo -create "$tmp/hello_arm64" "$tmp/hello_x86_64" \
				-output "$tmp/hello_universal" 2>"$tmp/lipo.err" \
				&& [[ -f "$tmp/hello_universal" ]]; then
			lipo_info=$(lipo -info "$tmp/hello_universal" 2>&1)
			if [[ $lipo_info == *arm64* && $lipo_info == *x86_64* ]]; then
				ok "lipo universal binary: arm64 + x86_64 confirmed"
			else
				fail "lipo universal binary: unexpected architectures: $lipo_info"
			fi
			lipo -verify_arch arm64 "$tmp/hello_universal" \
				|| fail "lipo -verify_arch arm64 failed"
			lipo -verify_arch x86_64 "$tmp/hello_universal" \
				|| fail "lipo -verify_arch x86_64 failed"
		else
			fail "lipo -create failed"
			cat "$tmp/lipo.err" >&2 || true
		fi
	else
		skip "lipo universal binary: one or both swiftc targets failed"
	fi
else
	skip "swiftc -target arm64-apple-macosx11.0: swiftc/SDK unavailable"
	skip "swiftc -target x86_64-apple-macosx11.0: swiftc/SDK unavailable"
	skip "lipo universal binary: swiftc/SDK unavailable"
fi

# --- 13. Clang available ---
if command -v clang >/dev/null 2>&1; then
	clang_path=$(command -v clang)
	ok "Clang: $clang_path"
else
	fail "Clang: not found (install Xcode CLT)"
fi

# --- 14. vitte_detect_host result ---
if [[ -f "$root/installer/common/lib.sh" ]]; then
	detect_result=$(bash -c '
		source "'"$root"'/installer/common/lib.sh"
		vitte_detect_host
		printf "VITTE_OS=%s VITTE_ARCH=%s VITTE_MANAGER=%s\n" \
			"$VITTE_OS" "$VITTE_ARCH" "$VITTE_MANAGER"
	' 2>/dev/null || true)
	if [[ -n $detect_result ]]; then
		ok "vitte_detect_host: $detect_result"
		# Validate VITTE_ARCH is normalised (arm64 not aarch64)
		if [[ $detect_result == *VITTE_ARCH=aarch64* ]]; then
			fail "vitte_detect_host: VITTE_ARCH is aarch64 instead of normalised arm64"
		fi
	else
		fail "vitte_detect_host: lib.sh sourcing or detection failed"
	fi
else
	skip "vitte_detect_host: lib.sh not found at $root/installer/common/lib.sh"
fi

# --- 15. install.sh --dry-run ---
dryrun_prefix="/tmp/vitte-diagnose-dryrun-$$"
if [[ -f "$root/installer/common/install.sh" ]]; then
	dryrun_output=$(bash "$root/installer/common/install.sh" \
		--dry-run --no-deps --prefix "$dryrun_prefix" 2>&1) && dryrun_exit=0 || dryrun_exit=$?
	if ((dryrun_exit == 0)); then
		ok "install.sh --dry-run: exited 0"
		info "dry-run output: $(printf '%s' "$dryrun_output" | head -3 | tr '\n' '|')"
	else
		fail "install.sh --dry-run: exited $dryrun_exit"
		printf '%s\n' "$dryrun_output" | head -20 >&2 || true
	fi
else
	skip "install.sh --dry-run: install.sh not found"
fi

# --- Summary ---
printf '\n'
if ((failures == 0)); then
	printf '[PASS] All diagnostic checks passed or skipped.\n'
	exit 0
else
	printf '[FAIL] %d diagnostic check(s) failed.\n' "$failures" >&2
	exit 1
fi
