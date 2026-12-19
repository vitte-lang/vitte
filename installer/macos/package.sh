#!/usr/bin/env bash
set -euo pipefail

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
root=$(CDPATH= cd -- "$script_dir/../.." && pwd -P)
source "$root/installer/common/lib.sh"

version=$(vitte_version "$root")
[[ $version =~ ^[A-Za-z0-9._+-]+$ ]] || vitte_die "unsafe package version: $version"
package_version=$(vitte_package_version "$version") || vitte_die "version cannot be represented in native package metadata: $version"
machine=$(uname -m)
case $machine in
	arm64|aarch64) host_arch=arm64 ;;
	x86_64|amd64)  host_arch=x86_64 ;;
	*) vitte_die "unsupported build host architecture: $machine" ;;
esac
# Default to the host architecture; --arch overrides for cross-compilation.
arch=$host_arch

output="$root/pkg/Vitte-Core-$version-macOS-$arch.pkg"
signing_identity=
code_signing_identity=
notarization_profile=
skip_tests=0

usage() {
	cat <<'EOF'
Usage: package.sh [--output FILE.pkg] [--arch arm64|x86_64]
                  [--signing-identity DEVELOPER_ID_INSTALLER]
                  [--code-signing-identity DEVELOPER_ID_APPLICATION]
                  [--notarize-profile KEYCHAIN_PROFILE]
                  [--skip-tests]
                  [--help|--version]

Builds a macOS Installer package for the specified architecture (default: host).
--arch arm64   builds a native arm64 package (requires Apple Silicon host).
--arch x86_64  cross-compiles an x86_64 package from an Apple Silicon host
               using --target x86_64-apple-darwin (requires Apple Clang + SDK).
The package installs Vitte under /usr/local and includes the compiler, standard
library, examples, documentation, and a checksum-aware uninstaller. QBE and
Xcode Command Line Tools remain external requirements.
Signing and notarization are optional. Notarization requires both Apple
Developer ID identities and a notarytool keychain profile.
EOF
}

while (($#)); do
	case $1 in
		--help|-h) usage; exit 0 ;;
		--version) printf 'vitte-installer %s\n' "$version"; exit 0 ;;
		--arch)
			(($# >= 2)) || vitte_die '--arch needs arm64 or x86_64'
			case $2 in
				arm64|x86_64) arch=$2 ;;
				*) vitte_die "--arch: unsupported value '$2'; use arm64 or x86_64" ;;
			esac
			# Recompute default output path now that arch is known.
			output="$root/pkg/Vitte-Core-$version-macOS-$arch.pkg"
			shift 2
			;;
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
		--skip-tests)
			skip_tests=1
			shift
			;;
		*) vitte_die "unknown option: $1" ;;
	esac
done

case $(uname -s) in
	Darwin) ;;
	*) vitte_die 'Vitte macOS package builder must run on macOS' ;;
esac
[[ $arch == arm64 || $arch == x86_64 ]] || vitte_die "unsupported macOS architecture: $arch"
# Cross-compiling x86_64 from an x86_64 host is native, not cross.
# Cross-compiling x86_64 from arm64 uses --target x86_64-apple-darwin.
# Cross-compiling arm64 from x86_64 is not supported by the validated toolchain.
if [[ $arch == arm64 && $host_arch == x86_64 ]]; then
	vitte_die 'building an arm64 package requires an Apple Silicon (arm64) host'
fi
[[ $output == *.pkg ]] || vitte_die 'output path must end in .pkg'
[[ -z $notarization_profile || ( -n $signing_identity && -n $code_signing_identity ) ]] ||
	vitte_die 'notarization requires both installer and application signing identities'

for tool in pkgbuild productbuild pkgutil lsbom xattr; do
	command -v "$tool" >/dev/null 2>&1 || vitte_die "required macOS package tool not found: $tool"
done
if [[ -n $code_signing_identity || -n $notarization_profile ]]; then
	command -v codesign >/dev/null 2>&1 || vitte_die 'codesign is required for code signing'
fi
if [[ -n $notarization_profile ]]; then
	command -v xcrun >/dev/null 2>&1 || vitte_die 'xcrun is required for notarization'
fi

qbe=${QBE:-$(command -v qbe || true)}
[[ -n $qbe && -x $qbe ]] || vitte_die 'QBE was not found; run installer/macos/dependencies.sh first'

output_dir=$(dirname -- "$output")
output_name=$(basename -- "$output")
mkdir -p "$output_dir"
output_dir=$(CDPATH= cd -- "$output_dir" && pwd -P)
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

vitte_info "building Vitte $version macOS package for $arch"
vitte_info 'building and verifying the staged compiler and standard library'
source_root=$work/source
mkdir -p "$source_root"
ditto --norsrc --noextattr --noqtn --noacl "$root/." "$source_root/"
# The repository tracks object files and the build embeds the release
# identifier. Rebuild in this disposable copy so the package always matches the
# current source and version without touching the checkout's tracked objects.
rm -rf -- "$source_root/.bin" "$source_root/.cache" "$source_root/dist"
find "$source_root/src" "$source_root/tests" -type f -name '*.o' -exec rm -f -- {} +
install_args=(--prefix "$work/prefix" --no-deps --force)
((skip_tests)) && install_args+=(--skip-tests)
# When cross-compiling x86_64 from an arm64 host, override the make ARCH and
# inject the validated cross-build environment understood by install.sh and the
# vitte driver (--target x86_64-apple-darwin path in scripts/vitte).
if [[ $arch == x86_64 && $host_arch == arm64 ]]; then
	vitte_info "cross-compiling x86_64 package from arm64 host via --target x86_64-apple-darwin"
	VITTE_ROOT= QBE="$qbe" VITTE_INSTALL_LOG="$work/build.log" \
		CC="${CC:-clang}" AS="${AS:-as}" LD="${LD:-clang}" \
		VITTE_TARGET=x86_64 \
		"$source_root/installer/common/install.sh" "${install_args[@]}"
else
	VITTE_ROOT= QBE="$qbe" VITTE_INSTALL_LOG="$work/build.log" \
		CC="${CC:-clang}" AS="${AS:-as}" LD="${LD:-clang}" \
		"$source_root/installer/common/install.sh" "${install_args[@]}"
fi

install_root=$work/package-root/usr/local
mkdir -p "$install_root"
ditto --norsrc --noextattr --noqtn --noacl "$work/prefix/." "$install_root/"
# Remove AppleDouble sidecar files copied as ordinary source files. pkgbuild
# may encode native extended attributes as AppleDouble payload records itself
# (the current macOS host stamps com.apple.provenance on newly written files).
find "$install_root" -type f \( -name '._*' -o -name '.DS_Store' \) -exec rm -f -- {} +

# Keep the packaged product independently uninstallable without retaining the
# source checkout. The manifest is regenerated below to own these helper files.
installer_root=$install_root/share/vitte/installer
mkdir -p "$installer_root/common" "$installer_root/macos" "$installer_root/linux/gui/uninstall"
install -m 644 "$source_root/installer/common/lib.sh" "$installer_root/common/lib.sh"
install -m 644 "$source_root/installer/common/version" "$installer_root/common/version"
install -m 755 "$source_root/installer/common/uninstall.sh" "$installer_root/common/uninstall.sh"
install -m 755 "$source_root/installer/macos/uninstall.sh" "$installer_root/macos/uninstall.sh"
cp -R "$source_root/installer/common/manifest" "$source_root/installer/common/detection" \
	"$source_root/installer/common/cleanup" "$source_root/installer/common/verification" "$installer_root/common/"

app_path=$install_root/share/vitte/Uninstall\ Vitte.app
[[ -d $app_path && -x $app_path/Contents/MacOS/UninstallVitte ]] || vitte_die 'native uninstaller app was not staged'
if [[ -n $code_signing_identity ]]; then
	codesign --force --deep --options runtime --timestamp --sign "$code_signing_identity" "$app_path"
	codesign --verify --deep --strict --verbose=2 "$app_path"
fi

if [[ -n $code_signing_identity ]]; then
	vitte_info 'signing the Vitte compiler and native tool executables'
	for executable in vittec vitte-lsp vitte-fmt vitte-dbg; do
		codesign --force --options runtime --timestamp --sign "$code_signing_identity" \
			"$install_root/bin/$executable"
		codesign --verify --strict --verbose=2 "$install_root/bin/$executable"
	done
fi

manifest=$install_root/share/vitte/install-manifest.json
manifest_tmp=$manifest.tmp.$$
platform_version=$(sw_vers -productVersion)
{
	printf '{\n  "schema_version": 1,\n  "product": "Vitte",\n'
	printf '  "version": "%s",\n' "$(vitte_json_escape "$version")"
	printf '  "installed_at": "%s",\n' "$(vitte_timestamp)"
	printf '  "platform": "macOS macos %s",\n' "$(vitte_json_escape "$platform_version")"
	printf '  "architecture": "%s",\n  "prefix": "/usr/local",\n' "$arch"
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
	done < <(find "$install_root/lib/vitte/package" -type f -name '*.vitl' -print | LC_ALL=C sort)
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

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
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
	script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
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

VITTE_ROOT= QBE="$qbe" "$source_root/installer/common/verify.sh" --prefix "$install_root" --qbe "$qbe" --arch "$arch"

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
sed -e "s/@VERSION@/$version/g" -e "s/@ARCH@/$arch/g" \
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

component=$work/VitteCore-component.pkg
distribution=$work/Distribution.xml
sed -e "s/@VERSION@/$version/g" -e "s/@ARCH@/$arch/g" -e "s/@PKG_VERSION@/$package_version/g" \
	"$resource_source/Distribution.xml.in" > "$distribution"

vitte_info 'building the macOS Installer package'
pkgbuild --root "$work/package-root" --identifier org.vitte.core \
	--version "$package_version" --install-location / --scripts "$package_scripts" \
	--ownership recommended "$component"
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
	'./usr/local/bin/vitte-fmt' \
	'./usr/local/lib/vitte/package/core/types.vitl' \
	'./usr/local/share/doc/vitte/COPYING' \
	'./usr/local/share/doc/vitte/LICENSE' \
	'./usr/local/share/vitte/installer/macos/uninstall.sh' \
	'./usr/local/share/vitte/Uninstall Vitte.app/Contents/MacOS/UninstallVitte'; do
	grep -Fqx "$required" <<< "$payload_listing" || vitte_die "package payload is missing $required"
done
productbuild_args=(--distribution "$distribution" --resources "$resources" --package-path "$work")
if [[ -n $signing_identity ]]; then productbuild_args+=(--sign "$signing_identity"); fi
productbuild "${productbuild_args[@]}" "$temporary_package"
expanded_product=$work/product-expanded
pkgutil --expand "$temporary_package" "$expanded_product"
xmllint --noout "$expanded_product/Distribution"
for page in Welcome.html ReadMe.html License.html Conclusion.html; do
	packaged_page=$expanded_product/Resources/$page
	[[ -f $packaged_page ]] || vitte_die "product archive is missing $page"
	grep -Fq 'color-scheme: light dark' "$packaged_page" || vitte_die "adaptive styling was not embedded in $page"
	if grep -Fq 'VitteInstaller.css' "$packaged_page"; then vitte_die "external stylesheet reference remains in $page"; fi
	if grep -Fq '&#x20;' "$packaged_page"; then vitte_die "visible HTML space entity in packaged $page"; fi
done
if [[ -n $signing_identity ]]; then
	pkgutil --check-signature "$temporary_package"
fi
if [[ -n $notarization_profile ]]; then
	vitte_info 'submitting the signed package for notarization'
	xcrun notarytool submit "$temporary_package" --keychain-profile "$notarization_profile" --wait
	xcrun stapler staple "$temporary_package"
	xcrun stapler validate "$temporary_package"
	spctl --assess --type install --verbose=2 "$temporary_package"
fi

mv -f "$temporary_package" "$output"
vitte_info "created package: $output"
if [[ -z $signing_identity ]]; then
	vitte_warn 'package is unsigned; sign it with a Developer ID Installer identity before external distribution'
fi
