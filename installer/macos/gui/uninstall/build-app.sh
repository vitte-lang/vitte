#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
output='' version='' logo=''
while (($#)); do
	case $1 in
		--output) (($# >= 2)) || { printf '%s\n' '--output needs a path' >&2; exit 2; }; output=$2; shift 2 ;;
		--version) (($# >= 2)) || { printf '%s\n' '--version needs a value' >&2; exit 2; }; version=$2; shift 2 ;;
		--logo) (($# >= 2)) || { printf '%s\n' '--logo needs a path' >&2; exit 2; }; logo=$2; shift 2 ;;
		*) printf 'unknown option: %s\n' "$1" >&2; exit 2 ;;
	esac
done
[[ $(uname -s) == Darwin ]] || { printf 'Uninstall Vitte.app must be built on macOS.\n' >&2; exit 2; }
[[ -n $output && -n $version && -f $logo ]] || { printf 'Usage: build-app.sh --output APP --version VERSION --logo PNG\n' >&2; exit 2; }
[[ $version =~ ^([0-9]+)\.[0-9]+_([0-9]+)\.([0-9]+)(_[0-9]+)?$ ]] || { printf 'Unsupported Vitte release label: %s\n' "$version" >&2; exit 2; }
major=${BASH_REMATCH[1]} month=${BASH_REMATCH[2]} year=${BASH_REMATCH[3]}
bundle_version=$major.$month.$year
[[ ! -e $output && ! -L $output ]] || { printf 'Refusing to overwrite an existing app: %s\n' "$output" >&2; exit 1; }
sdk=$(xcrun --sdk macosx --show-sdk-path)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/vitte-uninstaller-app.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/arm64" "$tmp/x86_64"
swiftc -sdk "$sdk" -target arm64-apple-macosx11.0 -O "$here/main.swift" -o "$tmp/arm64/UninstallVitte"
[[ -f "$tmp/arm64/UninstallVitte" && -s "$tmp/arm64/UninstallVitte" ]] || \
	{ printf 'build-app.sh: swiftc arm64 produced no output binary\n' >&2; exit 1; }
swiftc -sdk "$sdk" -target x86_64-apple-macosx11.0 -O "$here/main.swift" -o "$tmp/x86_64/UninstallVitte"
[[ -f "$tmp/x86_64/UninstallVitte" && -s "$tmp/x86_64/UninstallVitte" ]] || \
	{ printf 'build-app.sh: swiftc x86_64 produced no output binary\n' >&2; exit 1; }
mkdir -p "$output/Contents/MacOS" "$output/Contents/Resources"
lipo -create "$tmp/arm64/UninstallVitte" "$tmp/x86_64/UninstallVitte" -output "$output/Contents/MacOS/UninstallVitte"
lipo_info=$(lipo -info "$output/Contents/MacOS/UninstallVitte" 2>&1)
[[ $lipo_info == *arm64* && $lipo_info == *x86_64* ]] || \
	{ printf 'build-app.sh: lipo output missing expected architectures: %s\n' "$lipo_info" >&2; exit 1; }
install -m 644 "$logo" "$output/Contents/Resources/vitte-logo.png"
iconset=$tmp/vitte.iconset
mkdir -p "$iconset"
for size in 16 32 128 256 512; do
	large=$((size * 2))
	sips -z "$size" "$size" "$logo" --out "$iconset/icon_${size}x${size}.png" >/dev/null
	sips -z "$large" "$large" "$logo" --out "$iconset/icon_${size}x${size}@2x.png" >/dev/null
done
iconutil -c icns -o "$output/Contents/Resources/vitte.icns" "$iconset"
cat > "$output/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleDevelopmentRegion</key><string>en</string>
<key>CFBundleExecutable</key><string>UninstallVitte</string>
<key>CFBundleIconFile</key><string>vitte.icns</string>
<key>CFBundleIdentifier</key><string>org.vitte.uninstaller</string>
<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
<key>CFBundleName</key><string>Uninstall Vitte</string>
<key>NSPrincipalClass</key><string>NSApplication</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$bundle_version</string>
<key>CFBundleVersion</key><string>$bundle_version</string>
<key>LSMinimumSystemVersion</key><string>11.0</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
EOF
plutil -lint "$output/Contents/Info.plist"
printf 'Built universal Uninstall Vitte.app (%s; arm64 and x86_64; macOS 11+): %s\n' "$version" "$output"
