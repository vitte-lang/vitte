#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu
set -f

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH='' cd -- "$script_dir/.." && pwd)
cc=${CC:-clang}

command -v "$cc" >/dev/null 2>&1 || {
	printf 'shoebill: C compiler not found: %s\n' "$cc" >&2
	exit 1
}
command -v pkg-config >/dev/null 2>&1 || {
	printf 'shoebill: pkg-config is required to locate SDL3, SDL3_ttf, and libpng\n' >&2
	exit 1
}
pkg-config --exists sdl3 sdl3-ttf libpng || {
	printf 'shoebill: install SDL3, SDL3_ttf, and libpng development packages first\n' >&2
	exit 1
}

make -C "$root" .bin/vitte .bin/vittec
mkdir -p "$script_dir/build/bin" "$script_dir/build/share/assets" "$script_dir/build/obj"
cp "$root/assets/logo.png" "$script_dir/build/share/assets/logo.png"

pkg_cflags=$(pkg-config --cflags sdl3 sdl3-ttf libpng)
"$cc" $pkg_cflags -I"$root/rt" -std=c17 -Wall -Wextra -Werror \
	-c "$script_dir/native/common/sdl3_bridge.c" \
	-o "$script_dir/build/obj/sdl3_bridge.o"
"$cc" -I"$root/rt" -std=c17 -Wall -Wextra -Werror \
	-c "$script_dir/native/common/compiler_bridge.c" \
	-o "$script_dir/build/obj/compiler_bridge.o"
"$cc" -I"$root/rt" -std=c17 -Wall -Wextra -Werror \
	-c "$script_dir/native/common/terminal_bridge.c" \
	-o "$script_dir/build/obj/terminal_bridge.o"
"$cc" -I"$root/rt" -std=c17 -Wall -Wextra -Werror \
	-c "$script_dir/native/common/debugger_bridge.c" \
	-o "$script_dir/build/obj/debugger_bridge.o"
"$cc" -I"$root/rt" -std=c17 -Wall -Wextra -Werror \
	-c "$root/vfd-editor/src/platform/arguments.c" \
	-o "$script_dir/build/obj/arguments.o"

"$cc" -DVFD_DOCUMENT_ONLY -I"$root/rt" -std=c17 -Wall -Wextra -Werror \
	-c "$root/vfd-editor/src/platform/native.c" \
	-o "$script_dir/build/obj/document_posix.o"
"$cc" -Wall -Wextra -Werror -c "$script_dir/native/common/launcher.c" \
	-o "$script_dir/build/obj/launcher.o"

sdl3_ttf_prefix=$(pkg-config --variable=prefix sdl3-ttf)
sdl3_prefix=$(pkg-config --variable=prefix sdl3)
png_prefix=$(pkg-config --variable=prefix libpng)
VITTE_ROOT=$root \
VITTEC=$root/.bin/vittec \
VITTE_PATH="$script_dir/src:$root/vfd-editor/src:$root/package${VITTE_PATH:+:$VITTE_PATH}" \
	"$root/.bin/vitte" build "$script_dir/src/main.vit" \
	--main-symbol shoebill_entry \
	--link-file "$script_dir/build/obj/arguments.o" \
	--link-file "$script_dir/build/obj/launcher.o" \
	--link-file "$script_dir/build/obj/document_posix.o" \
	--link-file "$script_dir/build/obj/sdl3_bridge.o" \
	--link-file "$script_dir/build/obj/compiler_bridge.o" \
	--link-file "$script_dir/build/obj/terminal_bridge.o" \
	--link-file "$script_dir/build/obj/debugger_bridge.o" \
	-L "$sdl3_ttf_prefix/lib" --link SDL3_ttf \
	-L "$sdl3_prefix/lib" --link SDL3 \
	-L "$png_prefix/lib" --link png16 \
	-o "$script_dir/build/bin/shoebill"

printf 'Built %s\n' "$script_dir/build/bin/shoebill"

if [ "$(uname -s)" = Darwin ]; then
	app_dir="$script_dir/build/Shoebill Editor.app"
	mkdir -p "$app_dir/Contents/MacOS" "$app_dir/Contents/Resources"
	cp "$script_dir/build/bin/shoebill" "$app_dir/Contents/MacOS/shoebill"
	cp "$root/assets/logo.png" "$app_dir/Contents/Resources/logo.png"
	cat >"$app_dir/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleDevelopmentRegion</key><string>en</string>
	<key>CFBundleExecutable</key><string>shoebill</string>
	<key>CFBundleIdentifier</key><string>org.vitte.shoebill-editor</string>
	<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
	<key>CFBundleName</key><string>Shoebill IDE</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>1.0_12.2026</string>
	<key>CFBundleVersion</key><string>1.0_12.2026</string>
	<key>LSHighResolutionCapable</key><true/>
	<key>CFBundleDocumentTypes</key>
	<array>
		<dict>
			<key>CFBundleTypeExtensions</key>
			<array>
				<string>vit</string>
				<string>vitl</string>
			</array>
			<key>CFBundleTypeName</key>
			<string>Vitte Source</string>
			<key>CFBundleTypeRole</key>
			<string>Editor</string>
		</dict>
	</array>
</dict>
</plist>
PLIST
	chmod +x "$app_dir/Contents/MacOS/shoebill"
	printf 'Built %s\n' "$app_dir"
fi
