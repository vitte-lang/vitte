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

version=$(vitte_version "$root")
[[ $version =~ ^[A-Za-z0-9._+-]+$ ]] || vitte_die "unsafe package version: $version"
package_version=$(vitte_package_version "$version") || vitte_die "version cannot be represented in native package metadata: $version"
host_arch=$(uname -m)
output="$root/dist/macos/vitte-macos-universal.pkg"
security_mode=adhoc
signing_identity=
code_signing_identity=
notarization_profile=
notarization_keychain=${VITTE_NOTARY_KEYCHAIN:-}
skip_tests=0

select_identity() {
	local identity_type=$1 explicit=$2 records candidates count
	if [[ $identity_type == 'Developer ID Installer:' ]]; then
		records=$(security find-identity -v -p basic 2>/dev/null || true)
	else
		records=$(security find-identity -v -p codesigning 2>/dev/null || true)
	fi
	if [[ -n $explicit ]]; then
		[[ $explicit == "$identity_type"* ]] || vitte_die "identity must be a $identity_type certificate"
		grep -Fq "\"$explicit\"" <<< "$records" || vitte_die "the requested $identity_type identity is not valid in the current keychain: $explicit"
		printf '%s' "$explicit"
		return
	fi
	candidates=$(awk -F '\"' -v prefix="$identity_type" 'index($2, prefix) == 1 { print $2 }' <<< "$records")
	count=$(awk 'NF { n++ } END { print n + 0 }' <<< "$candidates")
	if [[ $count -eq 1 ]]; then
		printf '%s' "$candidates"
	elif [[ $count -eq 0 ]]; then
		vitte_die "no valid $identity_type certificate is available in the macOS keychain"
	else
		vitte_die "multiple valid $identity_type certificates are available; pass the matching identity explicitly"
	fi
}

usage() {
	cat <<'EOF'
Usage: package.sh [--output FILE.pkg] [--adhoc | --production]
                  [--signing-identity DEVELOPER_ID_INSTALLER]
                  [--code-signing-identity DEVELOPER_ID_APPLICATION]
                  [--notarize-profile KEYCHAIN_PROFILE]
                  [--notarize-keychain KEYCHAIN_PATH]
                  [--skip-tests]
                  [--help|--version]

Builds one Universal 2 installer named vitte-macos-universal.pkg.
The package contains the Universal compiler and language server, CLI, package
manager, LLVM runtime libraries, C runtime, editor support files, and graphical
and command-line uninstallers. Package libraries are excluded. Apple Command
Line Tools, LLVM 23.1.8+ for both arm64 and x86_64, and Rosetta 2 are required
to build and verify this package. The package builder uses those local LLVM
installations and does not download LLVM. Homebrew is required to identify the
owners and copy license texts for every non-system dylib bundled with LLVM.
--adhoc       (default) signs local Mach-O files ad hoc; the .pkg is unsigned
              and is not notarized or ready for public distribution.
--production  auto-detects one valid Developer ID Application and Installer
              identity, signs and verifies all Mach-O files and the .pkg, then
              notarizes, staples and assesses it. Set VITTE_NOTARY_PROFILE or
              pass --notarize-profile. No credential is stored in this repo.
EOF
}

while (($#)); do
	case $1 in
		--help|-h) usage; exit 0 ;;
		--version) printf 'vitte-installer %s\n' "$version"; exit 0 ;;
		--adhoc) security_mode=adhoc; shift ;;
		--production) security_mode=production; shift ;;
		--output|-o)
			(($# >= 2)) || vitte_die "$1 needs a file path"
			output=$2
			shift 2
			;;
		--signing-identity)
			(($# >= 2)) || vitte_die '--signing-identity needs an identity'
			signing_identity=$2
			shift 2
			;;
		--code-signing-identity)
			(($# >= 2)) || vitte_die '--code-signing-identity needs an identity'
			code_signing_identity=$2
			shift 2
			;;
		--notarize-profile)
			(($# >= 2)) || vitte_die '--notarize-profile needs a keychain profile'
			notarization_profile=$2
			shift 2
			;;
		--notarize-keychain)
			(($# >= 2)) || vitte_die '--notarize-keychain needs a keychain path'
			notarization_keychain=$2
			shift 2
			;;
		--skip-tests)
			skip_tests=1
			shift
			;;
		--arch) vitte_die 'single-architecture packages are no longer produced; this builder creates Universal 2 packages' ;;
		*) vitte_die "unknown option: $1" ;;
	esac
done

case $(uname -s) in
	Darwin) ;;
	*) vitte_die 'Vitte macOS package builder must run on macOS' ;;
esac
[[ $host_arch == arm64 || $host_arch == aarch64 ]] || vitte_die "Universal 2 packaging requires an Apple Silicon build host with the validated cross-target SDK (found $host_arch)"
[[ $output == *.pkg ]] || vitte_die 'output path must end in .pkg'

for tool in pkgbuild productbuild pkgutil lsbom xattr codesign lipo file security curl tar cpio gzip brew; do
	command -v "$tool" >/dev/null 2>&1 || vitte_die "required macOS package tool not found: $tool"
done
command -v xcrun >/dev/null 2>&1 || vitte_die 'xcrun is required for the macOS SDK and notarization checks'
if ! arch -x86_64 /usr/bin/true >/dev/null 2>&1; then
	vitte_die 'Rosetta 2 is required to execute and test the x86_64 Universal 2 compiler slice on this Apple Silicon build host'
fi
if [[ $security_mode == production ]]; then
	[[ ${VITTE_LICENSE_AUDIT_CONFIRMED:-0} == 1 ]] || vitte_die 'production packaging requires VITTE_LICENSE_AUDIT_CONFIRMED=1 after maintainers resolve the runtime license mismatch recorded in docs/installation/packaging.md'
	((!skip_tests)) || vitte_die '--production cannot be built with --skip-tests; official releases require the full test suite'
	[[ -n $notarization_profile ]] || notarization_profile=${VITTE_NOTARY_PROFILE:-}
	[[ -n $signing_identity ]] || signing_identity=$(select_identity 'Developer ID Installer:' '')
	[[ -n $code_signing_identity ]] || code_signing_identity=$(select_identity 'Developer ID Application:' '')
	[[ -n $notarization_profile ]] || vitte_die 'production signing requires a notarytool keychain profile; set VITTE_NOTARY_PROFILE or pass --notarize-profile'
	[[ -z $notarization_keychain || -f $notarization_keychain ]] || vitte_die "notarytool keychain does not exist: $notarization_keychain"
	[[ $signing_identity == 'Developer ID Installer:'* ]] || vitte_die 'production packages require a Developer ID Installer identity'
	[[ $code_signing_identity == 'Developer ID Application:'* ]] || vitte_die 'Mach-O code requires a Developer ID Application identity'
	command -v xcrun >/dev/null 2>&1 || vitte_die 'xcrun is required for Apple notarization'
else
	[[ -z $signing_identity && -z $code_signing_identity ]] || vitte_die 'Developer ID identities require --production; use --adhoc for local builds'
	[[ -z $notarization_profile ]] || vitte_die 'a notary profile requires --production'
	[[ -z $notarization_keychain ]] || vitte_die 'a notary keychain requires --production'
fi
license_audit_passed=false
[[ ${VITTE_LICENSE_AUDIT_CONFIRMED:-0} == 1 ]] && license_audit_passed=true

output_dir=$(dirname -- "$output")
output_name=$(basename -- "$output")
mkdir -p "$output_dir"
output_dir=$(CDPATH='' cd -- "$output_dir" && pwd -P)
output=$output_dir/$output_name
[[ ! -L $output ]] || vitte_die "refusing to replace a symlink: $output"

work=$(mktemp -d "${TMPDIR:-/tmp}/vitte-package.XXXXXX")
temporary_package=$output_dir/.${output_name%.pkg}.tmp.$$.pkg
cleanup() {
	local status=$?
	trap - EXIT
	[[ -z ${work:-} || ! -d $work ]] || rm -rf -- "$work"
	[[ -z ${temporary_package:-} || ! -e $temporary_package ]] || rm -f -- "$temporary_package"
	exit "$status"
}
trap cleanup EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

vitte_info "building Vitte $version macOS Universal 2 package"
vitte_info 'building and testing independent arm64 and x86_64 LLVM compiler slices'
llvm_config_arm64=${LLVM_CONFIG_ARM64:-$(python3 "$root/scripts/llvm_toolchain.py" --select --minimum 23.1.8)}
llvm_config_x86_64=${LLVM_CONFIG_X86_64:-$(python3 "$root/scripts/llvm_toolchain.py" --select --minimum 23.1.8)}
[[ -x $llvm_config_arm64 ]] || vitte_die "LLVM_CONFIG_ARM64 is not executable: $llvm_config_arm64"
[[ -x $llvm_config_x86_64 ]] || vitte_die "LLVM_CONFIG_X86_64 is not executable: $llvm_config_x86_64"
python3 "$root/scripts/llvm_toolchain.py" --llvm-config "$llvm_config_arm64" \
	--minimum 23.1.8 --link-mode shared >/dev/null || vitte_die 'invalid arm64 LLVM toolchain'
python3 "$root/scripts/llvm_toolchain.py" --llvm-config "$llvm_config_x86_64" \
	--minimum 23.1.8 --link-mode shared >/dev/null || vitte_die 'invalid x86_64 LLVM toolchain'
[[ $($llvm_config_arm64 --host-target) == arm64-* || $($llvm_config_arm64 --host-target) == aarch64-* ]] || \
	vitte_die 'LLVM_CONFIG_ARM64 must name an arm64 or aarch64-host LLVM installation'
[[ $($llvm_config_x86_64 --host-target) == x86_64-* ]] || \
	vitte_die 'LLVM_CONFIG_X86_64 must name an x86_64-host LLVM installation'
llvm_version_arm64=$($llvm_config_arm64 --version)
llvm_version_x86_64=$($llvm_config_x86_64 --version)
[[ $llvm_version_arm64 == "$llvm_version_x86_64" ]] || \
	vitte_die "Universal compiler slices require one LLVM version (found $llvm_version_arm64 and $llvm_version_x86_64)"
source_root=$work/source
mkdir -p "$source_root"
ditto --norsrc --noextattr --noqtn --noacl "$root/." "$source_root/"
# The repository tracks object files and the build embeds the release
# identifier. Rebuild in this disposable copy so the package always matches the
# current source and version without touching the checkout's tracked objects.
rm -rf -- "$source_root/.bin" "$source_root/.cache" "$source_root/dist"
find "$source_root" -type f -name '*.o' -exec rm -f -- {} +
install_args=(--prefix "$work/prefix" --no-deps --force)
((skip_tests)) && install_args+=(--skip-tests)

MACOSX_DEPLOYMENT_TARGET=11.0 VITTE_ROOT='' LLVM_CONFIG="$llvm_config_arm64" \
	VITTE_INSTALL_LOG="$work/arm64-build.log" CC="${CC:-clang}" \
	AS="${AS:-as}" LD="${LD:-clang}" \
	"$source_root/installer/common/install.sh" "${install_args[@]}"

x86_source=$work/x86_64-source
mkdir -p "$x86_source"
ditto --norsrc --noextattr --noqtn --noacl "$root/." "$x86_source/"
rm -rf -- "$x86_source/.bin" "$x86_source/.cache" "$x86_source/dist"
find "$x86_source" -type f -name '*.o' -exec rm -f -- {} +
x86_cflags='-g -std=c11 -D_XOPEN_SOURCE=700 -Iinclude -Wall -Wextra -Werror -pedantic -Wno-unused-parameter -arch x86_64'
MACOSX_DEPLOYMENT_TARGET=11.0 make --no-print-directory -C "$x86_source" \
	-f Makefile -f configs/macos.mk .bin/vittec .bin/vitte-lsp \
CC="${CC:-clang}" AS="${AS:-as}" LD="${LD:-clang}" \
	LLVM_CONFIG="$llvm_config_x86_64" \
	ARCH=x86_64 CFLAGS="$x86_cflags" LDFLAGS='-arch x86_64' >"$work/x86_64-build.log" 2>&1 || {
	cat "$work/x86_64-build.log" >&2
	vitte_die 'x86_64 compiler build failed'
}
x86_vittec=$x86_source/.bin/vittec
x86_lsp=$x86_source/.bin/vitte-lsp
[[ -x $x86_vittec ]] || vitte_die 'x86_64 compiler build produced no executable'
[[ -x $x86_lsp ]] || vitte_die 'x86_64 language-server build produced no executable'
x86_archs=$(lipo -archs "$x86_vittec")
[[ $x86_archs == x86_64 ]] || vitte_die "x86_64 compiler slice has unexpected architectures: $x86_archs"
file "$x86_vittec" | grep 'Mach-O 64-bit executable x86_64' >/dev/null || vitte_die 'file did not identify the compiler slice as an x86_64 Mach-O executable'
arch -x86_64 "$x86_vittec" -v >/dev/null 2>&1 || vitte_die 'the x86_64 compiler slice failed its Rosetta version smoke test'
arch -x86_64 "$x86_lsp" --version >/dev/null 2>&1 || vitte_die 'the x86_64 language-server slice failed its Rosetta version smoke test'

install_root=$work/package-root/usr/local
mkdir -p "$install_root"
ditto --norsrc --noextattr --noqtn --noacl "$work/prefix/." "$install_root/"
lipo "$install_root/bin/vittec" -verify_arch arm64 >/dev/null || vitte_die 'native compiler build is missing arm64'
lipo -create "$install_root/bin/vittec" "$x86_vittec" \
	-output "$work/vittec-universal"
mv -f "$work/vittec-universal" "$install_root/bin/vittec"
universal_archs=$(lipo -archs "$install_root/bin/vittec")
normalised_archs=$(tr ' ' '\n' <<< "$universal_archs" | LC_ALL=C sort | tr '\n' ' ')
[[ $normalised_archs == 'arm64 x86_64 ' ]] || vitte_die "lipo did not produce exactly arm64 and x86_64 slices: $universal_archs"
file "$install_root/bin/vittec" | grep 'Mach-O universal binary' >/dev/null || vitte_die 'file did not identify vittec as a Universal Mach-O binary'
bundle_llvm_runtime() {
	local llvm_config=$1 architecture=$2 compiler_slice=$3 library_dir library_names library_name source_library destination_dir destination_library compiler_llvm_name
	local dependency dependency_name current changed=1
	local -a pending=() next=()
	library_dir=$($llvm_config --link-shared --libdir)
	library_names=$($llvm_config --link-shared --libnames core analysis bitwriter orcjit passes native target nativecodegen)
	read -r library_name _ <<< "$library_names"
	[[ $library_name == libLLVM*.dylib ]] || vitte_die "LLVM $architecture did not provide one shared libLLVM dylib"
	source_library=$library_dir/$library_name
	[[ -f $source_library ]] || vitte_die "LLVM shared library is missing: $source_library"
	destination_dir=$install_root/lib/vitte/llvm/$architecture
	destination_library=$destination_dir/libLLVM.dylib
	mkdir -p "$destination_dir"
	cp -L "$source_library" "$destination_library"
	install_name_tool -id "@rpath/$architecture/libLLVM.dylib" "$destination_library"
	pending=("$destination_library")
	while ((${#pending[@]})); do
		next=()
		for current in "${pending[@]}"; do
			while IFS= read -r dependency; do
				case $dependency in
					/System/Library/*|/usr/lib/*|@*) continue ;;
					/*) ;;
					*) vitte_die "unsupported LLVM runtime dependency '$dependency' in $current" ;;
				esac
				[[ -f $dependency ]] || vitte_die "LLVM runtime dependency is unavailable: $dependency"
				bundle_runtime_dependency_license "$dependency" "$architecture"
				dependency_name=$(basename "$dependency")
				if [[ ! -e $destination_dir/$dependency_name ]]; then
					cp -L "$dependency" "$destination_dir/$dependency_name"
					next+=("$destination_dir/$dependency_name")
				fi
				install_name_tool -change "$dependency" "@loader_path/$dependency_name" "$current"
			done < <(otool -L "$current" | awk 'NR > 1 {print $1}')
		done
		pending=("${next[@]}")
	done
	compiler_llvm_name=$(otool -L "$compiler_slice" | awk 'NR > 1 && $1 ~ /libLLVM/ {print $1; exit}')
	[[ -n $compiler_llvm_name ]] || vitte_die "could not identify the LLVM runtime dependency in $compiler_slice"
	install_name_tool -change "$compiler_llvm_name" "@rpath/$architecture/libLLVM.dylib" \
		-arch "$architecture" "$install_root/bin/vittec"
}
bundled_runtime_formulae=()
bundle_runtime_dependency_license() {
	local dependency=$1 architecture=$2 resolved_dependency formula_candidate candidate_prefix resolved_prefix
	local formula= formula_prefix= license_file relative destination license_count=0 license_root
	resolved_dependency=$(python3 -c 'from pathlib import Path; import sys; print(Path(sys.argv[1]).resolve())' "$dependency") ||
		vitte_die "could not resolve bundled LLVM dependency path: $dependency"
	while IFS= read -r formula_candidate; do
		[[ -n $formula_candidate ]] || continue
		candidate_prefix=$(brew --prefix "$formula_candidate" 2>/dev/null) || continue
		[[ -d $candidate_prefix ]] || continue
		resolved_prefix=$(CDPATH='' cd -- "$candidate_prefix" && pwd -P) || continue
		case $resolved_dependency in
			"$resolved_prefix"/*)
				formula=$formula_candidate
				formula_prefix=$resolved_prefix
				break
				;;
		esac
	done < <(brew list --formula)
	[[ -n $formula && -n $formula_prefix ]] ||
		vitte_die "cannot identify a Homebrew formula for bundled LLVM dependency: $dependency"
	license_root=$install_root/share/doc/vitte/llvm/third-party/$architecture/$formula
	mkdir -p "$license_root"
	while IFS= read -r -d '' license_file; do
		relative=${license_file#"$formula_prefix"/}
		[[ $relative != "$license_file" && $relative != ../* ]] ||
			vitte_die "unsafe runtime license path for Homebrew formula $formula"
		destination=$license_root/$relative
		mkdir -p "$(dirname -- "$destination")"
		install -m 644 "$license_file" "$destination"
		license_count=$((license_count + 1))
	done < <(find "$formula_prefix" -maxdepth 8 -type f \( \
		-iname 'LICENSE' -o -iname 'LICENSE.*' -o -iname 'COPYING' -o \
		-iname 'COPYING.*' -o -iname 'NOTICE' -o -iname 'NOTICE.*' \) -print0)
	((license_count > 0)) || vitte_die "Homebrew formula $formula has no license text for bundled dependency $dependency"
	case " ${bundled_runtime_formulae[*]} " in
		*" $architecture:$formula "*) ;;
		*) bundled_runtime_formulae+=("$architecture:$formula") ;;
	esac
}
bundle_llvm_runtime "$llvm_config_arm64" arm64 "$source_root/.bin/vittec"
bundle_llvm_runtime "$llvm_config_x86_64" x86_64 "$x86_vittec"
install_name_tool -add_rpath '@loader_path/../lib/vitte/llvm' "$install_root/bin/vittec"
arch -arm64 "$install_root/bin/vittec" -v >/dev/null 2>&1 || vitte_die 'bundled arm64 LLVM compiler slice failed its load test'
arch -x86_64 "$install_root/bin/vittec" -v >/dev/null 2>&1 || vitte_die 'bundled x86_64 LLVM compiler slice failed its Rosetta load test'
lipo "$install_root/bin/vitte-lsp" -verify_arch arm64 >/dev/null || vitte_die 'native language-server build is missing arm64'
lipo -create "$install_root/bin/vitte-lsp" "$x86_lsp" -output "$work/vitte-lsp-universal"
mv -f "$work/vitte-lsp-universal" "$install_root/bin/vitte-lsp"
lsp_archs=$(lipo -archs "$install_root/bin/vitte-lsp")
lsp_normalised=$(tr ' ' '\n' <<< "$lsp_archs" | LC_ALL=C sort | tr '\n' ' ')
[[ $lsp_normalised == 'arm64 x86_64 ' ]] || vitte_die "lipo did not produce both language-server slices: $lsp_archs"
file "$install_root/bin/vitte-lsp" | grep 'Mach-O universal binary' >/dev/null || vitte_die 'file did not identify vitte-lsp as a Universal Mach-O binary'

# Keep the compiler, CLI, package manager, runtime, editor integrations and GUI uninstaller.
rm -f "$install_root/bin/vitte-fmt" "$install_root/bin/vitte-dbg"
rm -rf "$install_root/lib/vitte/package" "$install_root/lib/vitte/packages"
find "$install_root" -type f -name '*.vitl' -delete
rm -rf "$install_root/share/vitte/examples" "$install_root/share/vitte/editors/tests" \
	"$install_root/share/vitte/editors/__pycache__"
find "$install_root/share/vitte/editors" -type d \( -name test -o -name tests \) \
	-prune -exec rm -rf -- {} +
find "$install_root/share/vitte/editors" -type f \( -name '*_test.go' -o -name 'smoke-test.js' \
	-o -name 'test_*.py' \) -delete
find "$install_root/share/vitte/editors" -type f \( -name '*.o' -o -name '*.a' -o -name '*.dylib' \
	-o -name '*.so' -o -name '*.dll' -o -name '*.exe' -o -name '*.pyc' \) -delete
if [[ -d $install_root/share/doc/vitte ]]; then
	find "$install_root/share/doc/vitte" -mindepth 1 -maxdepth 1 \
		! -name COPYING ! -name LICENSE ! -name runtime-COPYING ! -name llvm -exec rm -rf -- {} +
fi
llvm_prefix=$($llvm_config_arm64 --prefix)
[[ -f $llvm_prefix/LICENSE.TXT ]] || vitte_die "LLVM license file is missing from $llvm_prefix"
mkdir -p "$install_root/share/doc/vitte/llvm"
install -m 644 "$llvm_prefix/LICENSE.TXT" "$install_root/share/doc/vitte/llvm/LICENSE.TXT"
third_party_license_root=$install_root/share/doc/vitte/llvm/third-party
mkdir -p "$third_party_license_root"
third_party_license_count=$(find "$third_party_license_root" -type f | awk 'END { print NR + 0 }')
third_party_notices=$install_root/share/doc/vitte/llvm/THIRD-PARTY-NOTICES.txt
{
	cat <<'EOF'
Vitte macOS package: bundled LLVM runtime notices

LLVM's license is included in LICENSE.TXT. Each non-system dylib copied with
the LLVM runtime is mapped to its Homebrew formula below. The corresponding
formula license texts are preserved under third-party/<architecture>/<formula>/.
EOF
	for formula_record in "${bundled_runtime_formulae[@]}"; do
		printf '%s\n' "$formula_record"
	done | LC_ALL=C sort
} > "$third_party_notices"
rm -f "$install_root/share/vitte/install-manifest.json"
# Remove AppleDouble sidecar files copied as ordinary source files. pkgbuild
# may encode native extended attributes as AppleDouble payload records itself
# (the current macOS host stamps com.apple.provenance on newly written files).
find "$install_root" -type f \( -name '._*' -o -name '.DS_Store' \) -exec rm -f -- {} +

# Keep the packaged product independently uninstallable without retaining the
# source checkout. The manifest is regenerated below to own these helper files.
installer_root=$install_root/share/vitte/installer
mkdir -p "$installer_root/common" "$installer_root/macos"
install -m 644 "$source_root/installer/common/lib.sh" "$installer_root/common/lib.sh"
install -m 644 "$source_root/installer/common/version" "$installer_root/common/version"
install -m 755 "$source_root/installer/common/uninstall.sh" "$installer_root/common/uninstall.sh"
install -m 755 "$source_root/installer/macos/uninstall.sh" "$installer_root/macos/uninstall.sh"
cp -R "$source_root/installer/common/manifest" "$source_root/installer/common/detection" \
	"$source_root/installer/common/cleanup" "$source_root/installer/common/verification" "$installer_root/common/"

vitte_info "signing Universal Mach-O files ($security_mode)"
while IFS= read -r -d '' candidate; do
	[[ $(file -b "$candidate") == *Mach-O* ]] || continue
	if [[ $security_mode == production ]]; then
		codesign --force --options runtime --timestamp --sign "$code_signing_identity" "$candidate"
	else
		codesign --force --sign - "$candidate"
	fi
	codesign --verify --strict --verbose=2 "$candidate"
done < <(find "$install_root" -type f -print0)
uninstaller_app="$install_root/share/vitte/Uninstall Vitte.app"
uninstaller_binary="$uninstaller_app/Contents/MacOS/UninstallVitte"
app_archs=$(lipo -archs "$uninstaller_binary")
app_normalised=$(tr ' ' '\n' <<< "$app_archs" | LC_ALL=C sort | tr '\n' ' ')
[[ $app_normalised == 'arm64 x86_64 ' ]] || vitte_die "graphical uninstaller is not Universal 2: $app_archs"
file "$uninstaller_binary" | grep 'Mach-O universal binary' >/dev/null || vitte_die 'file did not identify the graphical uninstaller as Universal Mach-O'
if [[ $security_mode == production ]]; then
	codesign --force --options runtime --timestamp --sign "$code_signing_identity" "$uninstaller_app"
else
	codesign --force --sign - "$uninstaller_app"
fi
codesign --verify --deep --strict --verbose=2 "$uninstaller_app"
# Signing and resource generation can cause macOS to attach provenance
# extended attributes. Keep signatures in Mach-O/code-resource data while
# removing those host-local attributes before pkgbuild serializes the payload.
xattr -cr "$work/package-root"
find "$work/package-root" -type f \( -name '._*' -o -name '.DS_Store' \) -exec rm -f -- {} +
codesign --verify --strict "$install_root/bin/vittec"
codesign --verify --strict "$install_root/bin/vitte-lsp"
codesign --verify --deep --strict "$uninstaller_app"
for signed_target in "$install_root/bin/vittec" "$install_root/bin/vitte-lsp" \
	"$uninstaller_app"; do
	case $signed_target in
		*/vittec) signature_name=vittec ;;
		*/vitte-lsp) signature_name=vitte-lsp ;;
		*) signature_name=uninstaller-app ;;
	esac
	codesign -d --verbose=4 "$signed_target" 2>"$work/codesign-$signature_name.txt"
	if [[ $security_mode == production ]]; then
		grep -Fq 'Authority=Developer ID Application:' "$work/codesign-$signature_name.txt" ||
			vitte_die "$signature_name is not signed by a Developer ID Application identity"
	else
		grep -Fq 'Signature=adhoc' "$work/codesign-$signature_name.txt" ||
			vitte_die "$signature_name does not carry an ad-hoc signature"
	fi
done
grep -q 'arm64' < <(lipo -archs "$install_root/bin/vittec") || vitte_die 'signed compiler lost its arm64 architecture'
grep -q 'x86_64' < <(lipo -archs "$install_root/bin/vittec") || vitte_die 'signed compiler lost its x86_64 architecture'
for runtime_arch in arm64 x86_64; do
	[[ -s $install_root/lib/vitte/llvm/$runtime_arch/libLLVM.dylib ]] ||
		vitte_die "bundled LLVM $runtime_arch runtime library is missing"
done

manifest=$install_root/share/vitte/install-manifest.json
manifest_tmp=$manifest.tmp.$$
platform_version=$(sw_vers -productVersion)
{
	printf '{\n  "schema_version": 1,\n  "product": "Vitte",\n'
	printf '  "version": "%s",\n' "$(vitte_json_escape "$version")"
	printf '  "installed_at": "%s",\n' "$(vitte_timestamp)"
	printf '  "platform": "macOS macos %s",\n' "$(vitte_json_escape "$platform_version")"
	printf '  "architecture": "universal2",\n  "prefix": "/usr/local",\n'
	printf '  "files": [\n'
	first=1
	while IFS= read -r file; do
		[[ -n $file ]] || continue
		rel=${file#"$install_root/"}
		vitte_safe_relative_path "$rel" || vitte_die "unsafe package path: $rel"
		sha=$(vitte_checksum "$file") || vitte_die 'SHA-256 tool unavailable'
		((first)) || printf ',\n'
		printf '    {"path":"%s","sha256":"%s"}' "$rel" "$sha"
		first=0
	done < <(find "$install_root" -type f ! -path "$manifest" ! -path "$manifest_tmp" -print | LC_ALL=C sort)
	printf '\n  ],\n  "installed_directories": [\n'
	first=1
	while IFS= read -r directory; do
		[[ $directory == "$install_root" ]] && continue
		rel=${directory#"$install_root/"}
		vitte_safe_relative_path "$rel" || vitte_die "unsafe package directory: $rel"
		((first)) || printf ',\n'
		printf '    "%s"' "$(vitte_json_escape "$rel")"
		first=0
	done < <(find "$install_root" -type d -print | LC_ALL=C sort -r)
	printf '\n  ],\n  "modules": [\n'
	first=1
	while IFS= read -r file; do
		[[ -n $file ]] || continue
		module=${file#"$install_root/lib/vitte/package/"}
		module=${module%.vitl}
		((first)) || printf ',\n'
		printf '    "%s"' "$(vitte_json_escape "$module")"
		first=0
	done < <(if [[ -d $install_root/lib/vitte/package ]]; then
		find "$install_root/lib/vitte/package" -type f -name '*.vitl' -print | LC_ALL=C sort
	fi)
	printf '\n  ],\n  "dependencies": [],\n'
	printf '  "environment": {"modified": false, "recommended_path": "/usr/local/bin"}\n}\n'
} > "$manifest_tmp"
mv -f "$manifest_tmp" "$manifest"
xattr -cr "$work/package-root"

package_scripts=$work/PackageScripts
mkdir -p "$package_scripts"
install -m 644 "$source_root/installer/common/lib.sh" "$package_scripts/lib.sh"
install -m 644 "$manifest" "$package_scripts/package-manifest.json"
cp -R "$source_root/installer/common/manifest" "$source_root/installer/common/detection" \
	"$source_root/installer/common/cleanup" "$source_root/installer/common/verification" "$package_scripts/"
cat > "$package_scripts/preinstall" <<'EOF'
#!/bin/bash
set -euo pipefail

macos_version=$(sw_vers -productVersion 2>/dev/null || true)
macos_major=${macos_version%%.*}
[[ $macos_major =~ ^[0-9]+$ && $macos_major -ge 11 ]] || {
	printf 'Vitte Installer: macOS 11.0 or later is required (found %s).\n' "${macos_version:-unknown}" >&2
	exit 1
}

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
source "$script_dir/lib.sh"
prefix=/usr/local
old_manifest=$(vitte_manifest_path "$prefix")
new_manifest=$script_dir/package-manifest.json
fail() { printf 'Vitte Installer: %s\n' "$*" >&2; exit 1; }
vitte_safe_relative_path 'bin/vitte' || fail 'internal path validation failed'
vitte_manifest_product "$new_manifest" || fail 'the package manifest is invalid'
[[ -z $(vitte_manifest_version "$new_manifest") ]] && fail 'the package version is missing'

work=$(mktemp -d "${TMPDIR:-/tmp}/vitte-package-preflight.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
vitte_manifest_entries "$new_manifest" > "$work/new-entries" || fail 'the package file list is invalid'
new_version=$(vitte_manifest_version "$new_manifest")
old_present=0
legacy_present=0
if [[ -e $old_manifest || -L $old_manifest ]]; then
	[[ -f $old_manifest && ! -L $old_manifest ]] || fail 'an unsafe existing manifest blocks installation'
	vitte_manifest_product "$old_manifest" || fail 'an invalid manifest already exists at /usr/local'
	vitte_manifest_entries "$old_manifest" > "$work/old-entries" || fail 'the existing file list is invalid'
	old_present=1
	old_version=$(vitte_manifest_version "$old_manifest")
	[[ -n $old_version ]] || fail 'the existing manifest has no version'
	comparison=$(vitte_version_compare "$new_version" "$old_version")
	((comparison >= 0)) || fail "installed Vitte $old_version is newer; use the source installer to downgrade"
	while IFS=$'\t' read -r relative expected; do
		[[ -n $relative ]] || continue
		vitte_safe_relative_path "$relative" || fail "unsafe path in existing manifest: $relative"
		case $relative in lib/vitte/package/*) continue ;; esac
		target=$prefix/$relative
		vitte_path_has_symlink "$target" && fail "symlinked installed path: $relative"
		if [[ -e $target ]]; then
			[[ -f $target && ! -L $target ]] || fail "refusing to replace a non-file: $relative"
			actual=$(vitte_checksum "$target") || fail 'SHA-256 tool unavailable'
			[[ $actual == "$expected" ]] || fail "refusing to overwrite a modified Vitte file: $relative"
			grep -Fq -- "$relative"$'\t' "$work/new-entries" ||
				fail "this package no longer contains installed file $relative; update from the source checkout"
		fi
	done < "$work/old-entries"
else
	: > "$work/old-entries"
	: > "$work/legacy-entries"
	if command -v pkgutil >/dev/null 2>&1 && receipt_info=$(pkgutil --pkg-info org.vitte.toolchain 2>/dev/null); then
		legacy_info=$prefix/share/vitte/INSTALLATION.json
		legacy_version_file=$prefix/share/vitte/VERSION
		receipt_version=$(sed -n 's/^version: //p' <<< "$receipt_info")
		legacy_version=
		if [[ -f $legacy_info && ! -L $legacy_info ]]; then
			legacy_version=$(sed -n 's/^[[:space:]]*"version":[[:space:]]*"\([^"]*\)"[,]*$/\1/p' "$legacy_info" | head -n 1)
		fi
		if [[ -f $legacy_info && ! -L $legacy_info && -f $legacy_version_file && ! -L $legacy_version_file ]] &&
			grep -Eq '"schema"[[:space:]]*:[[:space:]]*"org\.vitte\.installation\.v1"' "$legacy_info" &&
			grep -Eq '"name"[[:space:]]*:[[:space:]]*"vitte"' "$legacy_info" &&
			[[ -n $receipt_version && $legacy_version == "$receipt_version" && $(<"$legacy_version_file") == "$legacy_version" ]]; then
			pkgutil --files org.vitte.toolchain > "$work/legacy-raw" || fail 'could not read the previous Vitte package receipt'
			while IFS= read -r installed_path; do
				case $installed_path in usr/local/*) relative=${installed_path#usr/local/} ;; *) continue ;; esac
				case "${relative##*/}" in
				    ._*|.DS_Store) continue ;;
				esac
				vitte_safe_relative_path "$relative" || fail "unsafe path in the previous Vitte package receipt: $installed_path"
				printf '%s\n' "$relative" >> "$work/legacy-entries"
			done < "$work/legacy-raw"
			legacy_present=1
		fi
	fi
fi

while IFS=$'\t' read -r relative ignored; do
	[[ -n $relative ]] || continue
	vitte_safe_relative_path "$relative" || fail "unsafe path in package manifest: $relative"
	target=$prefix/$relative
	vitte_path_has_symlink "$target" && fail "symlinked destination path: $relative"
	legacy_owned=0
	if ((legacy_present)) && grep -Fqx -- "$relative" "$work/legacy-entries"; then legacy_owned=1; fi
	if [[ -e $target ]] &&
		{ { (( ! old_present )) || ! grep -Fq -- "$relative"$'\t' "$work/old-entries"; } && (( ! legacy_owned )); }; then
		fail "refusing to overwrite an unowned file: $target"
	fi
done < "$work/new-entries"

if ((legacy_present)); then
	legacy_backup_root=$prefix/share/vitte-legacy-backups
	vitte_path_has_symlink "$legacy_backup_root" && fail 'symlinked legacy backup path blocks migration'
	[[ ! -e $legacy_backup_root || ( -d $legacy_backup_root && ! -L $legacy_backup_root ) ]] ||
		fail 'legacy backup path is not a real directory'
	mkdir -p "$legacy_backup_root" || fail 'could not create the legacy backup directory'
	legacy_version_safe=${legacy_version//[^A-Za-z0-9._+-]/_}
	legacy_backup=$legacy_backup_root/Vitte-$legacy_version_safe-$(date '+%Y%m%d-%H%M%S')
	[[ ! -e $legacy_backup && ! -L $legacy_backup ]] || fail 'legacy backup destination already exists'
	for relative in share/vitte libexec/vitte bin/vitte bin/vittec bin/vitte-installer-doctor; do
		source_path=$prefix/$relative
		[[ -e $source_path || -L $source_path ]] || continue
		[[ ! -L $source_path ]] || fail "symlinked legacy path blocks migration: $source_path"
		destination=$legacy_backup/usr/local/$relative
		mkdir -p "$(dirname -- "$destination")" || fail 'could not prepare the legacy backup'
		ditto "$source_path" "$destination" || fail "could not back up the previous Vitte files: $relative"
	done
	cat > "$legacy_backup/README.txt" <<LEGACY_README
Vitte legacy installation backup
Previous version: $legacy_version
Created before installing Vitte $new_version.

The original files are stored below usr/local/ and were retained before the
installer replaced files owned by the legacy org.vitte.toolchain package.
Restore individual files from this backup only when needed. The backup is
outside the active Vitte installation and is intentionally not removed by the
Vitte uninstaller.
LEGACY_README
fi
EOF
chmod 755 "$package_scripts/preinstall"
cat > "$package_scripts/postinstall" <<'EOF'
#!/bin/bash
set -euo pipefail

app=/usr/local/share/vitte/Uninstall\ Vitte.app
link=/Applications/Uninstall\ Vitte.app
if [[ -L $link ]]; then
	current=$(readlink "$link")
	[[ $current == "$app" ]] || printf 'Vitte: preserving existing unrelated application link at %s\n' "$link" >&2
elif [[ -e $link ]]; then
	printf 'Vitte: preserving existing application at %s; the bundled uninstaller remains at %s\n' "$link" "$app" >&2
else
	ln -s "$app" "$link"
fi

if command -v pkgutil >/dev/null 2>&1 && pkgutil --pkg-info org.vitte.toolchain >/dev/null 2>&1; then
	script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
	source "$script_dir/lib.sh"
	prefix=/usr/local
	manifest=$(vitte_manifest_path "$prefix")
	work=$(mktemp -d "${TMPDIR:-/tmp}/vitte-legacy-cleanup.XXXXXX")
	trap 'rm -rf -- "$work"' EXIT
	if vitte_manifest_entries "$manifest" > "$work/new-entries" &&
		pkgutil --files org.vitte.toolchain > "$work/legacy-raw"; then
		cleanup_failed=0
		while IFS= read -r installed_path; do
			case $installed_path in usr/local/*) relative=${installed_path#usr/local/} ;; *) continue ;; esac
			vitte_safe_relative_path "$relative" || continue
			case $relative in lib/vitte/package/*) continue ;; esac
			grep -Fq -- "$relative"$'\t' "$work/new-entries" && continue
			target=$prefix/$relative
			if [[ -f $target && ! -L $target ]]; then
				rm -f -- "$target" || cleanup_failed=1
			fi
		done < "$work/legacy-raw"
		while IFS= read -r installed_path; do
			case $installed_path in usr/local/*) relative=${installed_path#usr/local/} ;; *) continue ;; esac
			vitte_safe_relative_path "$relative" || continue
			target=$prefix/$relative
			[[ -d $target && ! -L $target ]] && rmdir "$target" 2>/dev/null || true
		done < <(LC_ALL=C sort -r "$work/legacy-raw")
		if ((cleanup_failed == 0)); then
			pkgutil --forget org.vitte.toolchain >/dev/null 2>&1 ||
				printf 'Vitte: the previous package receipt could not be removed; its files were backed up.\n' >&2
		else
			printf 'Vitte: some obsolete legacy files remain; the previous package receipt was retained.\n' >&2
		fi
		printf 'Vitte: previous Vitte files are preserved under /usr/local/share/vitte-legacy-backups.\n'
	else
		printf 'Vitte: could not finish legacy package cleanup; the backup is preserved.\n' >&2
	fi
fi
exit 0
EOF
chmod 755 "$package_scripts/postinstall"
bash -n "$package_scripts/preinstall" "$package_scripts/postinstall" ||
	vitte_die 'generated package scripts have invalid shell syntax'

VITTE_ROOT='' "$source_root/installer/common/verify.sh" \
	--prefix "$install_root" --arch universal --minimal

resources=$work/Resources
resource_source=$script_dir/resources
mkdir -p "$resources"
install -m 644 "$root/assets/logo.png" "$resources/VitteLogo.png"
html_escape_file() {
	sed -e 's/\&/\&amp;/g' -e 's/</\&lt;/g' -e 's/>/\&gt;/g' "$1"
}
render_html_resource() {
	local template=$1 destination=$2
	{
		while IFS= read -r line || [[ -n $line ]]; do
			case $line in
				*'<link rel="stylesheet" href="VitteInstaller.css">'*)
					printf '<style>\n'
					cat "$resource_source/VitteInstaller.css"
					printf '</style>\n'
					;;
				*'<!-- VITTE_COPYING -->'*) html_escape_file "$root/COPYING" ;;
				*'<!-- VITTE_LICENSE -->'*) html_escape_file "$root/LICENSE" ;;
				*) printf '%s\n' "$line" ;;
			esac
		done < "$template"
	} > "$destination"
}
render_html_resource "$resource_source/Welcome.html.in" "$resources/Welcome.raw.html"
sed -e "s/@VERSION@/$version/g" -e 's/@ARCH@/arm64,x86_64/g' \
	"$resources/Welcome.raw.html" > "$resources/Welcome.html"
rm -f "$resources/Welcome.raw.html"
render_html_resource "$resource_source/ReadMe.html" "$resources/ReadMe.html"
render_html_resource "$resource_source/License.html.in" "$resources/License.html"
render_html_resource "$resource_source/Conclusion.html" "$resources/Conclusion.html"

for page in Welcome.html ReadMe.html License.html Conclusion.html; do
	if grep -Fq '&#x20;' "$resources/$page"; then vitte_die "visible HTML space entity in $page"; fi
	iconv -f UTF-8 -t UTF-8 "$resources/$page" >/dev/null || vitte_die "invalid UTF-8 in $page"
	grep -Fq 'color-scheme: light dark' "$resources/$page" || vitte_die "adaptive styling is missing from $page"
done
grep -Fq 'color-scheme: light dark' "$resource_source/VitteInstaller.css" || vitte_die 'adaptive color scheme is missing'
if grep -Eiq '(^|[;{])[[:space:]]*(color|background(-color)?)[[:space:]]*:' "$resource_source/VitteInstaller.css"; then
	vitte_die 'installer stylesheet forces a foreground or background color'
fi
xattr -cr "$package_scripts" "$resources"
find "$package_scripts" "$resources" -type f \( -name '._*' -o -name '.DS_Store' \) -exec rm -f -- {} +

component=$work/VitteLanguage-component.pkg
distribution=$work/Distribution.xml
sed -e "s/@VERSION@/$version/g" -e 's/@ARCH@/arm64,x86_64/g' -e "s/@PKG_VERSION@/$package_version/g" \
	"$resource_source/Distribution.xml.in" > "$distribution"

vitte_info 'building the macOS Installer package'
pkgbuild_args=(--root "$work/package-root" --identifier org.vitte.core \
	--version "$package_version" --install-location / --scripts "$package_scripts" \
	--ownership recommended)
if [[ $security_mode == production ]]; then
	pkgbuild_args+=(--sign "$signing_identity" --timestamp)
fi
pkgbuild "${pkgbuild_args[@]}" "$component"
expanded_component=$work/component-expanded
pkgutil --expand "$component" "$expanded_component"
payload_listing=$(lsbom -s "$expanded_component/Bom")
if grep -Eq '(^|/)\.DS_Store$' <<< "$payload_listing"; then
	vitte_die 'package payload contains a Finder metadata file'
fi
for required in \
	'./usr/local/bin/vitte' \
	'./usr/local/bin/vittec' \
	'./usr/local/bin/vitte-lsp' \
	'./usr/local/lib/vitte/vitte.c' \
	'./usr/local/lib/vitte/vitte_io.c' \
	'./usr/local/lib/vitte/vitte.h' \
	'./usr/local/lib/vitte/cli/vitte_packages.py' \
	'./usr/local/share/vitte/editors/vim/syntax/vitte.vim' \
	'./usr/local/share/vitte/syntax/grammar.ebnf' \
	'./usr/local/share/vitte/Uninstall Vitte.app/Contents/MacOS/UninstallVitte' \
	'./usr/local/share/doc/vitte/COPYING' \
	'./usr/local/share/doc/vitte/LICENSE' \
	'./usr/local/share/doc/vitte/runtime-COPYING' \
	'./usr/local/share/doc/vitte/llvm/LICENSE.TXT' \
	'./usr/local/share/doc/vitte/llvm/THIRD-PARTY-NOTICES.txt' \
	'./usr/local/lib/vitte/llvm/arm64/libLLVM.dylib' \
	'./usr/local/lib/vitte/llvm/x86_64/libLLVM.dylib' \
	'./usr/local/share/vitte/installer/macos/uninstall.sh'; do
	grep -Fqx "$required" <<< "$payload_listing" || vitte_die "package payload is missing $required"
done
forbidden_payload=$(grep -E '\.vitl$|(^|/)examples/|/bin/vitte-(fmt|dbg)(/|$)|editors/(test|tests)(/|$)|(_test\.go|smoke-test\.js|test_[^/]*\.py)$|\.(o|a|dylib|so|dll|exe|pyc)$' <<< "$payload_listing" || true)
if [[ -n $forbidden_payload ]]; then
	printf 'Forbidden package payload paths:\n%s\n' "$forbidden_payload" >&2
	vitte_die 'compiler installer payload contains a package, editor integration, optional tool, or build artifact'
fi
excluded_products=$(grep -E -i '(^|/)(shoebill(-editor)?|vfd-e|vittesh)(/|$)' <<< "$payload_listing" || true)
if [[ -n $excluded_products ]]; then
	printf 'Excluded product paths found in package:\n%s\n' "$excluded_products" >&2
	vitte_die 'package contains a separately distributed Vitte product'
fi
productbuild_args=(--distribution "$distribution" --resources "$resources" --package-path "$work")
if [[ $security_mode == production ]]; then
	productbuild_args+=(--sign "$signing_identity" --timestamp)
fi
productbuild "${productbuild_args[@]}" "$temporary_package"
expanded_product=$work/product-expanded
pkgutil --expand "$temporary_package" "$expanded_product"
xmllint --noout "$expanded_product/Distribution"
packaged_component=$expanded_product/$(basename "$component")
[[ -e $packaged_component ]] || vitte_die 'product package does not contain its required compiler component'
if [[ -f $packaged_component ]]; then
	product_component_expanded=$work/product-component-expanded
	pkgutil --expand "$packaged_component" "$product_component_expanded"
else
	product_component_expanded=$packaged_component
fi
[[ -f $product_component_expanded/Bom && -f $product_component_expanded/Payload ]] ||
	vitte_die 'the compiler component inside the product package has no payload or BOM'
cmp -s "$expanded_component/Bom" "$product_component_expanded/Bom" ||
	vitte_die 'productbuild changed or omitted the verified compiler component BOM'
product_payload_listing=$(pkgutil --payload-files "$temporary_package")
for required in \
	'usr/local/bin/vittec' \
	'usr/local/bin/vitte' \
	'usr/local/bin/vitte-lsp' \
	'usr/local/lib/vitte/llvm/arm64/libLLVM.dylib' \
	'usr/local/lib/vitte/llvm/x86_64/libLLVM.dylib' \
	'usr/local/share/doc/vitte/llvm/THIRD-PARTY-NOTICES.txt' \
	'usr/local/lib/vitte/cli/vitte_packages.py' \
	'usr/local/share/vitte/Uninstall Vitte.app/Contents/MacOS/UninstallVitte'; do
	grep -Fq "$required" <<< "$product_payload_listing" || vitte_die "final product archive is missing $required"
done
if grep -E '\.vitl$|(^|/)examples/|/bin/vitte-(fmt|dbg)(/|$)|editors/(test|tests)(/|$)|(_test\.go|smoke-test\.js|test_[^/]*\.py)$|\.(o|a|dylib|so|dll|exe|pyc)$' <<< "$product_payload_listing"; then
	vitte_die 'final product archive contains an excluded package, optional tool, editor test, or build artifact'
fi
product_payload_root=$work/final-product-payload
mkdir -p "$product_payload_root"
(cd "$product_payload_root" && gzip -dc "$product_component_expanded/Payload" | cpio -idm) \
	> "$work/product-payload-extract.log" 2>&1 || {
	cat "$work/product-payload-extract.log" >&2
	vitte_die 'could not extract the product payload for final architecture verification'
}
for relative in usr/local/bin/vittec usr/local/bin/vitte-lsp \
	'usr/local/share/vitte/Uninstall Vitte.app/Contents/MacOS/UninstallVitte'; do
	executable=$product_payload_root/$relative
	[[ -f $executable ]] || vitte_die "final product archive could not extract $relative"
	actual_arches=$(lipo -archs "$executable")
	actual_normalised=$(tr ' ' '\n' <<< "$actual_arches" | LC_ALL=C sort | tr '\n' ' ')
	[[ $actual_normalised == 'arm64 x86_64 ' ]] || vitte_die "$relative in the final product is not Universal 2: $actual_arches"
	file "$executable" | grep 'Mach-O universal binary' >/dev/null || vitte_die "file did not identify final payload $relative as Universal Mach-O"
done
for page in Welcome.html ReadMe.html License.html Conclusion.html; do
	packaged_page=$expanded_product/Resources/$page
	[[ -f $packaged_page ]] || vitte_die "product archive is missing $page"
	grep -Fq 'color-scheme: light dark' "$packaged_page" || vitte_die "adaptive styling was not embedded in $page"
	if grep -Fq 'VitteInstaller.css' "$packaged_page"; then vitte_die "external stylesheet reference remains in $page"; fi
	if grep -Fq '&#x20;' "$packaged_page"; then vitte_die "visible HTML space entity in packaged $page"; fi
done
pkg_signature_log=$work/pkgutil-signature.txt
set +e
pkgutil --check-signature "$temporary_package" >"$pkg_signature_log" 2>&1
pkg_signature_status=$?
set -e
if [[ $security_mode == production ]]; then
	[[ $pkg_signature_status -eq 0 ]] || { cat "$pkg_signature_log" >&2; vitte_die 'pkgutil rejected the Developer ID Installer signature'; }
	grep -Fq 'Developer ID Installer:' "$pkg_signature_log" || vitte_die 'pkgutil did not report a Developer ID Installer signature'
	spctl_log=$work/spctl-assess.txt
	vitte_info 'submitting the signed package for notarization'
	notary_json=$work/notary-result.json
	notary_args=(--keychain-profile "$notarization_profile")
	[[ -z $notarization_keychain ]] || notary_args+=(--keychain "$notarization_keychain")
	if ! xcrun notarytool submit "$temporary_package" "${notary_args[@]}" \
		--wait --output-format json >"$notary_json"; then
		cat "$notary_json" >&2 || true
		request_id=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("id", ""))' "$notary_json" 2>/dev/null || true)
		if [[ -n $request_id ]]; then
			xcrun notarytool log "$request_id" "${notary_args[@]}" --output-format json >"$work/notary-log.json" 2>&1 || true
			cat "$work/notary-log.json" >&2 || true
		fi
		vitte_die 'Apple notarization submission failed; the package was not published to the output path'
	fi
	notary_status=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("status", ""))' "$notary_json")
	[[ $notary_status == Accepted ]] || vitte_die "Apple notarization did not return Accepted (status: $notary_status)"
	xcrun stapler staple "$temporary_package"
	xcrun stapler validate "$temporary_package"
	if ! spctl --assess --type install --verbose=2 "$temporary_package" >"$spctl_log" 2>&1; then
		cat "$spctl_log" >&2
		vitte_die 'Gatekeeper rejected the signed and stapled package'
	fi
else
	[[ $pkg_signature_status -ne 0 ]] || vitte_die 'local ad-hoc mode unexpectedly produced a trusted Installer package signature'
fi

if [[ $security_mode == production ]]; then
	pkgutil --check-signature "$temporary_package" >"$pkg_signature_log" 2>&1 || {
		cat "$pkg_signature_log" >&2
		vitte_die 'final pkgutil signature verification failed'
	}
	xcrun stapler validate "$temporary_package"
else
	spctl_log=$work/spctl-assess.txt
	set +e
	spctl --assess --type install --verbose=2 "$temporary_package" >"$spctl_log" 2>&1
	spctl_status=$?
	set -e
fi

sha256=$(shasum -a 256 "$temporary_package" | awk '{print $1}')
signature_label=adhoc-local-unnotarized
notarized=false
gatekeeper_result=not-assessed
if [[ $security_mode == production ]]; then
	signature_label=developer-id-installer
	notarized=true
	gatekeeper_result=accepted
elif [[ ${spctl_status:-1} -eq 0 ]]; then
	gatekeeper_result=accepted-on-build-host-only
else
	gatekeeper_result=rejected-as-expected-for-local-ad-hoc-package
fi
metadata_tmp=$work/metadata.json
python3 - "$metadata_tmp" "$(basename "$output")" "$version" "$package_version" "$sha256" "$signature_label" "$notarized" "$gatekeeper_result" "$skip_tests" "$llvm_version_arm64" "$third_party_license_count" "$license_audit_passed" <<'PY'
import json
import sys
from pathlib import Path

path, artifact, version, package_version, digest, signature, notarized, gatekeeper, skip_tests, llvm_version, third_party_license_count, license_audit_passed = sys.argv[1:]
value = {
    "schemaVersion": 1,
    "product": "Vitte Language macOS installer",
    "version": version,
    "packageVersion": package_version,
    "artifact": artifact,
    "architectures": ["arm64", "x86_64"],
    "minimumMacOS": "11.0",
    "installPrefix": "/usr/local",
    "llvmVersion": llvm_version,
    "thirdPartyRuntimeLicenseFiles": int(third_party_license_count),
    "licenseAuditPassed": license_audit_passed == "true",
    "sha256": digest,
    "machoSignature": "ad-hoc" if signature.startswith("adhoc") else "Developer ID Application",
    "installerSignature": "unsigned" if signature.startswith("adhoc") else "Developer ID Installer",
    "notarized": notarized == "true",
    "gatekeeperAssessment": gatekeeper,
    "distributionReady": signature == "developer-id-installer" and notarized == "true" and gatekeeper == "accepted" and license_audit_passed == "true",
    "tests": {
        "fullProjectSuite": "skipped" if skip_tests == "1" else "passed",
        "arm64CompilerAndRuntime": "passed",
        "x86_64CompilerAndRosettaRuntime": "passed",
        "llvmTargets": ["AArch64", "X86"],
        "payloadAndPackageInspection": "passed",
    },
    "optionalPackagesBundled": [],
    "externalBuildRequirements": ["Apple Command Line Tools", "Rosetta 2 for local Universal 2 build verification"],
}
Path(path).write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")
PY
report_tmp=$work/verification.txt
{
	printf 'Vitte macOS Universal 2 installer verification\n'
	printf 'Version: %s\nPackage version: %s\nArchitectures: %s\n' "$version" "$package_version" "$universal_archs"
	printf 'Security mode: %s\nNotarized: %s\nSHA-256: %s\n' "$security_mode" "$notarized" "$sha256"
	if ((skip_tests)); then
		printf 'Full project suite: skipped explicitly; package and compiler smoke checks passed\n'
	else
		printf 'Full project suite: passed in the clean arm64 source build\n'
	fi
	printf 'x86_64 compile and Rosetta compiler check: passed\nUniversal arm64 and x86_64 LLVM/runtime checks: passed\n'
	printf '\nFull arm64 build and test log:\n'
	cat "$work/arm64-build.log"
	printf '\nIndependent x86_64 compiler and editor-tool build log:\n'
	cat "$work/x86_64-build.log"
	printf '\nMach-O and application signature details:\n'
	cat "$work/codesign-vittec.txt" "$work/codesign-vitte-lsp.txt" "$work/codesign-uninstaller-app.txt"
	printf '\nInstaller package signature verification (pkgutil):\n'
	cat "$pkg_signature_log"
	printf '\nGatekeeper assessment:\n'
	cat "$spctl_log" 2>/dev/null || true
	printf '\nVerified minimal payload paths (lsbom):\n%s\n' "$payload_listing"
	printf '\nFinal product payload paths (pkgutil):\n%s\n' "$product_payload_listing"
	printf '\nLLVM shared runtime version: %s (arm64 and x86_64 payloads verified)\n' "$llvm_version_arm64"
	printf 'Bundled third-party runtime license files: %s\n' "$third_party_license_count"
	printf 'AppleDouble records are generated by pkgbuild from macOS com.apple.provenance metadata; ordinary source-tree sidecars were removed before packaging.\n'
	if [[ -f $work/notary-result.json ]]; then printf '\nApple notarytool result:\n'; cat "$work/notary-result.json"; fi
} > "$report_tmp"
mv -f "$temporary_package" "$output"
cp "$metadata_tmp" "$output.metadata.json"
cp "$report_tmp" "$output.verification.txt"
printf '%s  %s\n' "$sha256" "$(basename "$output")" > "$output.sha256"
vitte_info "created Universal 2 installer: $output"
vitte_info "SHA-256: $sha256"
if [[ $security_mode == adhoc ]]; then
	vitte_warn 'local ad-hoc artifact only: the .pkg is unsigned and not notarized; it is not approved for public distribution'
fi
