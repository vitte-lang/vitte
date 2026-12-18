#!/usr/bin/env bash
set -euo pipefail

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
root=$(CDPATH= cd -- "$script_dir/../.." && pwd -P)
source "$root/installer/common/lib.sh"

version=$(vitte_version "$root")
[[ $version =~ ^[A-Za-z0-9._+-]+$ ]] || vitte_die "unsafe release version: $version"
case $(uname -s):$(uname -m) in
	Darwin:arm64|Darwin:aarch64) arch=arm64 ;;
	Darwin:x86_64) arch=x86_64 ;;
	*) vitte_die "build the macOS kit on an Intel or Apple Silicon Mac (found $(uname -s)/$(uname -m))" ;;
esac

output_root=$root/dist/macos
skip_tests=0
all_archs=0
package_args=()

usage() {
	cat <<'EOF'
Usage: build-kit.sh [--output-dir DIR] [--skip-tests] [--all-archs]
                    [--code-signing-identity ID]
                    [--signing-identity ID]
                    [--notarize-profile PROFILE]

Builds a macOS release kit containing a native .pkg installer, a universal
Uninstall Vitte.app, the command-line uninstaller, a .zip, a compressed .dmg,
and SHA-256 manifests. Package signing and notarization are optional.
--skip-tests skips the full repository suite but runs the Core and standard
library smoke suites plus staged installation verification.
--all-archs   builds both arm64 and x86_64 kits in a single pass. Requires an
              Apple Silicon (arm64) host. The x86_64 package is cross-compiled
              via --target x86_64-apple-darwin.
EOF
}

while (($#)); do
	case $1 in
		--help|-h) usage; exit 0 ;;
		--skip-tests) skip_tests=1; package_args+=(--skip-tests); shift ;;
		--all-archs) all_archs=1; shift ;;
		--output-dir)
			(($# >= 2)) || vitte_die '--output-dir needs a path'
			output_root=$2
			shift 2
			;;
		--code-signing-identity|--signing-identity|--notarize-profile)
			(($# >= 2)) || vitte_die "$1 needs a value"
			package_args+=("$1" "$2")
			shift 2
			;;
		*) vitte_die "unknown option: $1" ;;
	esac
done

command -v ditto >/dev/null 2>&1 || vitte_die 'ditto is required to build the macOS kit'
command -v hdiutil >/dev/null 2>&1 || vitte_die 'hdiutil is required to build the DMG'
command -v shasum >/dev/null 2>&1 || vitte_die 'shasum is required to generate SHA-256 manifests'

if ((all_archs)); then
	[[ $arch == arm64 ]] || vitte_die '--all-archs requires an Apple Silicon (arm64) host'
	build_archs=(arm64 x86_64)
else
	build_archs=("$arch")
fi

mkdir -p "$output_root"
output_root=$(CDPATH= cd -- "$output_root" && pwd -P)

# Pre-flight: refuse to overwrite any existing output for any arch we will build.
for _ba in "${build_archs[@]}"; do
	_base="Vitte-$version-macOS-$_ba"
	for _t in "$output_root/$_base" "$output_root/$_base.zip" \
	           "$output_root/$_base.dmg" "$output_root/$_base.SHA256SUMS"; do
		[[ ! -e $_t && ! -L $_t ]] || vitte_die "refusing to replace existing release output: $_t"
	done
done
unset _ba _base _t

# Build one kit per requested architecture.
for build_arch in "${build_archs[@]}"; do
	vitte_info "=== building macOS release kit for $build_arch ==="
	base="Vitte-$version-macOS-$build_arch"
	kit_final=$output_root/$base
	zip_final=$output_root/$base.zip
	dmg_final=$output_root/$base.dmg
	sum_final=$output_root/$base.SHA256SUMS

	work=$(mktemp -d "$output_root/.${base}.build.XXXXXX")
	arch_cleanup() { rm -rf -- "$work"; }
	trap arch_cleanup EXIT HUP INT TERM
	staged_kit=$work/$base
	mkdir -p "$staged_kit/tools/installer/common" "$staged_kit/tools/installer/macos"

	package_name="Vitte-Core-$version-macOS-$build_arch.pkg"
	package_path=$staged_kit/$package_name
	"$script_dir/package.sh" "${package_args[@]}" --arch "$build_arch" --output "$package_path"

	"$script_dir/gui/uninstall/build-app.sh" \
		--output "$staged_kit/Uninstall Vitte.app" \
		--version "$version" --logo "$root/assets/logo.png"

	install -m 644 "$root/installer/common/lib.sh" "$staged_kit/tools/installer/common/lib.sh"
	install -m 644 "$root/installer/common/version" "$staged_kit/tools/installer/common/version"
	install -m 755 "$root/installer/common/uninstall.sh" "$staged_kit/tools/installer/common/uninstall.sh"
	install -m 755 "$script_dir/uninstall.sh" "$staged_kit/tools/installer/macos/uninstall.sh"
	cp -R "$root/installer/common/manifest" "$root/installer/common/detection" \
		"$root/installer/common/cleanup" "$root/installer/common/verification" \
		"$staged_kit/tools/installer/common/"

	cat > "$staged_kit/README.txt" <<EOF
Vitte $version — macOS installation kit ($build_arch)

INSTALL
  Open $package_name and follow the macOS Installer steps.
  The package targets macOS $build_arch and installs under /usr/local.

UNINSTALL
  Graphical: open Uninstall Vitte.app or Applications > Uninstall Vitte.
  Command line (system install):
    sudo bash tools/installer/macos/uninstall.sh --system
  Command line (user install):
    bash tools/installer/macos/uninstall.sh --user

The uninstaller checks the install manifest and SHA-256 hashes. It removes
unchanged Vitte-owned files and preserves modified, unowned, or symlinked
paths. QBE and Apple Command Line Tools are external prerequisites and are
left installed when Vitte is removed.

REQUIREMENTS
  Xcode Command Line Tools, a C compiler and QBE are required to compile Vitte.
  Install Apple's tools with: xcode-select --install
  Install/check QBE with: bash installer/macos/dependencies.sh --check

PACKAGE SECURITY
EOF
	if ((skip_tests)); then
		cat >> "$staged_kit/README.txt" <<'EOF'
  This kit was built with --skip-tests. Core and standard-library smoke tests
  and staged installation verification ran; the full repository test suite is
  not green because tests/vitte/io.vit expects buffered IO facade procedures
  that are not implemented in the current source tree.
EOF
	else
		cat >> "$staged_kit/README.txt" <<'EOF'
  The full project test suite ran during package construction.
EOF
	fi
	cat >> "$staged_kit/README.txt" <<EOF
  The package is unsigned unless a Developer ID Installer identity was given.
  For external distribution, sign and notarize the package before release.

SHA-256 checksums for the kit contents are in SHA256SUMS.
EOF

	cat > "$staged_kit/BUILD-INFO.txt" <<EOF
Vitte version: $version
macOS package architecture: $build_arch
Uninstaller app architectures: arm64, x86_64
Build host: $(sw_vers -productVersion) ($(uname -m))
Full suite requested: $((1 - skip_tests))
EOF

	(
		cd "$staged_kit"
		while IFS= read -r file; do
			checksum=$(shasum -a 256 "$file" | awk '{print $1}')
			printf '%s  %s\n' "$checksum" "${file#./}"
		done < <(find . -type f ! -name SHA256SUMS -print | LC_ALL=C sort)
	) > "$staged_kit/SHA256SUMS"

	app_binary=$staged_kit/Uninstall\ Vitte.app/Contents/MacOS/UninstallVitte
	lipo -verify_arch arm64 "$app_binary" >/dev/null || vitte_die 'uninstaller app is missing arm64'
	lipo -verify_arch x86_64 "$app_binary" >/dev/null || vitte_die 'uninstaller app is missing x86_64'
	plutil -lint "$staged_kit/Uninstall Vitte.app/Contents/Info.plist" >/dev/null
	pkgutil --expand "$package_path" "$work/expanded-package" >/dev/null
	xmllint --noout "$work/expanded-package/Distribution"

	ditto -c -k --sequesterRsrc --keepParent "$staged_kit" "$work/$base.zip"
	hdiutil create -quiet -volname "Vitte $version ($build_arch)" -srcfolder "$staged_kit" \
		-format UDZO "$work/$base.dmg"
	hdiutil verify "$work/$base.dmg" >/dev/null

	mv "$staged_kit" "$kit_final"
	mv "$work/$base.zip" "$zip_final"
	mv "$work/$base.dmg" "$dmg_final"
	(
		cd "$output_root"
		shasum -a 256 "$base/$package_name" "$base.zip" "$base.dmg"
	) > "$work/$base.SHA256SUMS"
	mv "$work/$base.SHA256SUMS" "$sum_final"
	rm -rf -- "$work"
	trap - EXIT HUP INT TERM

	vitte_info "macOS kit ($build_arch) created in $kit_final"
	vitte_info "  installer: $kit_final/$package_name"
	vitte_info "  archive:   $zip_final"
	vitte_info "  dmg:       $dmg_final"
	vitte_info "  checksums: $sum_final"
done

if ((all_archs)); then
	vitte_info "=== all-archs build complete: arm64 and x86_64 kits in $output_root ==="
fi
