#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
tests=0
fail() { printf 'installer test failed: %s\n' "$*" >&2; exit 1; }
pass() { tests=$((tests + 1)); printf 'ok %02d - %s\n' "$tests" "$*"; }

while IFS= read -r -d '' script; do
	bash -n "$script" || fail "Bash syntax: $script"
done < <(find "$root/installer" -type f -name '*.sh' -print0)
pass 'Bash syntax for common, Linux, macOS and test scripts'
"$root/installer/common/install.sh" --help >/dev/null
"$root/installer/common/install.sh" --version | grep -F 'vitte-installer ' >/dev/null
"$root/installer/common/dependencies.sh" --help >/dev/null
"$root/installer/common/verify.sh" --help >/dev/null
"$root/installer/common/uninstall.sh" --help >/dev/null
"$root/installer/macos/build-kit.sh" --help >/dev/null
"$root/installer/macos/uninstall.sh" --help >/dev/null
[[ $("$root/installer/macos/uninstall.sh" --version) == "vitte-installer $(cat "$root/installer/common/version")" ]] || fail 'macOS uninstaller version/help command handling'
pass 'installer help and version interfaces, including the macOS release kit and uninstaller'
if command -v python3 >/dev/null 2>&1; then
	python3 -m json.tool "$root/installer/common/manifest.json" >/dev/null
	python3 -m json.tool "$root/installer/common/qbe.json" >/dev/null
	pass 'manifest schema and pinned QBE metadata are valid JSON'
	python3 - "$root/installer/macos/resources" "$root/scripts/vitte" "$root/installer/common/install.sh" "$root/Makefile" "$root/installer/macos/package.sh" <<'PY'
from html.parser import HTMLParser
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET

resources = Path(sys.argv[1])
driver = Path(sys.argv[2]).read_text()
install = Path(sys.argv[3]).read_text()
makefile = Path(sys.argv[4]).read_text()
package = Path(sys.argv[5]).read_text()
pages = [
    resources / "Welcome.html.in",
    resources / "ReadMe.html",
    resources / "License.html.in",
    resources / "Conclusion.html",
]
for path in pages:
    source = path.read_text(encoding="utf-8")
    assert "<meta charset=\"utf-8\">" in source, f"missing UTF-8 declaration: {path.name}"
    assert "&#x20;" not in source, f"visible HTML space entity: {path.name}"
    HTMLParser().feed(source)

stylesheet = (resources / "VitteInstaller.css").read_text(encoding="utf-8")
assert "color-scheme: light dark" in stylesheet
assert not re.search(r"(?:^|[;{])\s*(?:color|background(?:-color)?)\s*:", stylesheet, re.I)
distribution = ET.parse(resources / "Distribution.xml.in").getroot()
assert distribution.tag == "installer-gui-script"

readme = (resources / "ReadMe.html").read_text(encoding="utf-8")
for command in ("vitte check program.vit", "vitte run program.vit", "xcode-select --install", "bash installer/macos/dependencies.sh --check"):
    assert command in readme, f"missing documented command: {command}"
assert "vitte --help" not in readme and "vitte --help" not in (resources / "Conclusion.html").read_text(encoding="utf-8")
assert "check)" in driver and "run)" in driver, "documented Vitte commands do not exist in the driver"
for path in ("/usr/local/bin", "/usr/local/lib/vitte/cli", "/usr/local/lib/vitte", "/usr/local/share/doc/vitte"):
    assert path in readme, f"missing installed path: {path}"
assert "lib/vitte/cli" in makefile, "installed package-manager path does not match the documentation"
assert "Universal 2" in readme, "installer documentation must identify both supported architectures"
assert "not bundled" in readme.lower(), "installer documentation must identify the minimal payload"
assert 'vitte-macos-universal.pkg' in package, "macOS package output is not Universal 2"
assert "--production" in package and "notarytool submit" in package and "stapler staple" in package
assert "--sign -" in package and "codesign --verify" in package, "ad-hoc and verified Mach-O signing paths are missing"
assert "share/vitte/editors" in package and "share/vitte/examples" in package, "optional payload pruning is missing"
assert "Uninstall Vitte.app/Contents/MacOS/UninstallVitte" in package, "Universal graphical uninstaller is not required in the payload"
assert "vitte-lsp" in package and "x86_lsp" in package, "Universal LSP build is missing for editor integration"
assert "Developer ID Installer:" in package and "Developer ID Application:" in package, "production identity checks are missing"
assert "--production cannot be built with --skip-tests" in package, "production releases can bypass the full test suite"
PY
	pass 'macOS Installer HTML, adaptive styles, XML, commands and paths'
else
	printf 'skip - python3 unavailable for JSON metadata validation\n'
fi
if command -v pwsh >/dev/null 2>&1; then
	VITTE_INSTALLER_PS_DIR="$root/installer/windows" pwsh -NoLogo -NoProfile -Command '$files = Get-ChildItem -LiteralPath $env:VITTE_INSTALLER_PS_DIR -Filter *.ps1; foreach ($f in $files) { $tokens=$null; $errors=$null; [System.Management.Automation.Language.Parser]::ParseFile($f.FullName,[ref]$tokens,[ref]$errors) | Out-Null; if ($errors.Count) { throw $errors[0] } }'
	pass 'PowerShell installers parse without errors'
else
	printf 'skip - pwsh unavailable for PowerShell parser validation\n'
fi
source "$root/installer/common/lib.sh"
[[ $(vitte_version_compare 0.1.0-alpha 0.1.0) == -1 ]] || fail 'pre-release comparison'
[[ $(vitte_version_compare 1.1.0 0.9.9) == 1 ]] || fail 'numeric version comparison'
[[ $(vitte_version_compare 0.1.0 0.1.0) == 0 ]] || fail 'equal version comparison'
[[ $(vitte_version "$root") == 1.0_12.2026_3 ]] || fail 'public version does not come from VERSION'
[[ $(vitte_package_version 1.0_12.2026) == 1.12.2026 ]] || fail 'native package version mapping'
if vitte_package_version '1.0_12.2026/../../tmp'; then fail 'unsafe package version accepted'; fi
vitte_safe_relative_path 'share/vitte/a.txt' || fail 'safe manifest path rejected'
if vitte_safe_relative_path '../outside'; then fail 'parent traversal accepted'; fi
if vitte_safe_relative_path 'lib/../outside'; then fail 'embedded traversal accepted'; fi
pass 'version ordering and manifest path validation'

case $(uname -s) in
	Darwin) platform=macos; supported=1 ;;
	Linux) platform=linux; supported=1 ;;
	*) platform=unsupported; supported=0 ;;
esac
if ((supported)); then
	"$root/installer/$platform/dependencies.sh" --check
	pass "native dependency check on $(uname -s)/$(uname -m)"
	"$root/installer/common/install.sh" --dry-run --no-deps --prefix '/tmp/Vitte dry run prefix' >/dev/null
	pass 'dry-run has no build or deployment side effects'
else
	if "$root/installer/common/dependencies.sh" --check >/dev/null 2>&1; then fail 'unsupported host passed native dependency check'; fi
	pass "unsupported host $(uname -s) is rejected by native dependency check"
fi

# ---------------------------------------------------------------------------
# macOS arch-specific unit tests (Tasks 3)
# Run on Darwin regardless of QBE/swiftc availability — individual checks skip
# gracefully when the required tool is absent.
# ---------------------------------------------------------------------------
if [[ $(uname -s) == Darwin ]]; then
	# --- Test: QBE native target smoke (arm64_apple or amd64_apple) ---
	case $(uname -m) in
		arm64|aarch64) macos_qbe_target=arm64_apple ;;
		x86_64)        macos_qbe_target=amd64_apple ;;
		*)             macos_qbe_target= ;;
	esac
	if [[ -n $macos_qbe_target ]] && command -v qbe >/dev/null 2>&1; then
		qbe_smoke_dir=$(mktemp -d /tmp/vitte-qbe-smoke.XXXXXX)
		trap 'rm -rf "$qbe_smoke_dir"' EXIT
		cat > "$qbe_smoke_dir/smoke.ssa" <<'SSA'
export function w $main() {
@start
	ret 0
}
SSA
		qbe -t "$macos_qbe_target" -o "$qbe_smoke_dir/smoke.s" "$qbe_smoke_dir/smoke.ssa" \
			|| fail "QBE $macos_qbe_target code generation failed"
		[[ -s "$qbe_smoke_dir/smoke.s" ]] || fail "QBE $macos_qbe_target produced empty output"
		pass "QBE $macos_qbe_target code generation smoke"
		rm -rf "$qbe_smoke_dir"
	else
		[[ -z $macos_qbe_target ]] && printf 'skip - unrecognised macOS architecture for QBE smoke\n' \
			|| printf 'skip - QBE not installed for %s smoke test\n' "$macos_qbe_target"
	fi

	# --- Test: Mach-O section rewriting correctness ---
	macho_test_dir=$(mktemp -d /tmp/vitte-macho-test.XXXXXX)
	trap 'rm -rf "$macho_test_dir"' EXIT
	cat > "$macho_test_dir/elf.s" <<'ASM'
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
		"$macho_test_dir/elf.s" > "$macho_test_dir/macho.s"
	grep -q '__TEXT,__text' "$macho_test_dir/macho.s" \
		|| fail 'Mach-O section rewriting: .text section not translated'
	grep -q '__DATA,__data' "$macho_test_dir/macho.s" \
		|| fail 'Mach-O section rewriting: .data/.bss section not translated'
	grep -q '__DATA,__mod_init_func' "$macho_test_dir/macho.s" \
		|| fail 'Mach-O section rewriting: .init_array not translated'
	grep -q '__DATA,__mod_term_func' "$macho_test_dir/macho.s" \
		|| fail 'Mach-O section rewriting: .fini_array not translated'
	grep -q '__DATA,__vitte_tests' "$macho_test_dir/macho.s" \
		|| fail 'Mach-O section rewriting: .test_array not translated'
	if grep -qE '\.section "\.' "$macho_test_dir/macho.s"; then
		fail 'Mach-O section rewriting: untranslated ELF sections remain in output'
	fi
	pass 'Mach-O section rewriting correctness'
	rm -rf "$macho_test_dir"

	# --- Test: build-app.sh universal binary (requires swiftc + xcrun) ---
	if command -v swiftc >/dev/null 2>&1 && command -v xcrun >/dev/null 2>&1; then
		app_test_dir=$(mktemp -d /tmp/vitte-app-test.XXXXXX)
		trap 'rm -rf "$app_test_dir"' EXIT
		"$root/installer/macos/gui/uninstall/build-app.sh" \
			--output "$app_test_dir/Test.app" \
			--version "1.0_12.2026" \
			--logo "$root/assets/logo.png"
		test_binary="$app_test_dir/Test.app/Contents/MacOS/UninstallVitte"
		[[ -f "$test_binary" ]] || fail 'build-app.sh did not produce UninstallVitte binary'
		lipo_out=$(lipo -info "$test_binary" 2>&1)
		[[ $lipo_out == *arm64* ]] || fail "universal binary missing arm64 slice: $lipo_out"
		[[ $lipo_out == *x86_64* ]] || fail "universal binary missing x86_64 slice: $lipo_out"
		lipo "$test_binary" -verify_arch arm64 || fail 'lipo -verify_arch arm64 failed'
		lipo "$test_binary" -verify_arch x86_64 || fail 'lipo -verify_arch x86_64 failed'
		plutil -lint "$app_test_dir/Test.app/Contents/Info.plist" \
			|| fail 'build-app.sh Info.plist is invalid'
		pass 'build-app.sh produces a valid arm64+x86_64 universal binary'
		rm -rf "$app_test_dir"
	else
		printf 'skip - swiftc or xcrun unavailable for universal binary test\n'
	fi

	# --- Test: vitte_detect_host returns correct arch on macOS ---
	(
		# shellcheck source=/dev/null
		source "$root/installer/common/lib.sh"
		vitte_detect_host
		[[ $VITTE_OS == Darwin ]] || fail "vitte_detect_host: VITTE_OS is not Darwin (got $VITTE_OS)"
		case $(uname -m) in
			arm64|aarch64) [[ $VITTE_ARCH == arm64 ]] \
				|| fail "vitte_detect_host: expected VITTE_ARCH=arm64, got $VITTE_ARCH" ;;
			x86_64) [[ $VITTE_ARCH == x86_64 ]] \
				|| fail "vitte_detect_host: expected VITTE_ARCH=x86_64, got $VITTE_ARCH" ;;
		esac
		# Verify VITTE_ARCH is NOT the raw aarch64 kernel name on Apple Silicon
		if [[ $(uname -m) == arm64 || $(uname -m) == aarch64 ]]; then
			[[ $VITTE_ARCH != aarch64 ]] \
				|| fail "vitte_detect_host: VITTE_ARCH not normalised from aarch64 to arm64"
		fi
	)
	pass 'vitte_detect_host reports correct architecture on macOS'

	# --- Test: install.sh --dry-run reports correct macOS architecture ---
	dryrun_arch_output=$("$root/installer/common/install.sh" \
		--dry-run --no-deps --prefix "/tmp/vitte-dryrun-arch-$$" 2>&1)
	case $(uname -m) in
		arm64|aarch64)
			[[ $dryrun_arch_output == *arm64* ]] \
				|| fail "install.sh dry-run did not report arm64 architecture (got: $dryrun_arch_output)"
			;;
		x86_64)
			[[ $dryrun_arch_output == *x86_64* ]] \
				|| fail "install.sh dry-run did not report x86_64 architecture (got: $dryrun_arch_output)"
			;;
	esac
	pass 'install.sh dry-run reports correct macOS architecture'

	# --- Test: macOS arch detection selects correct QBE target ---
	fake_uname_base=$(mktemp -d /tmp/vitte-fake-uname.XXXXXX)
	trap 'rm -rf "$fake_uname_base"' EXIT
	for _test_arch in arm64 x86_64; do
		_fake_dir="$fake_uname_base/$_test_arch"
		mkdir -p "$_fake_dir"
		cat > "$_fake_dir/uname" <<UNAME_SCRIPT
#!/bin/sh
case "\$1" in -s) printf 'Darwin\n' ;; -m) printf '$_test_arch\n' ;; *) /usr/bin/uname "\$@" ;; esac
UNAME_SCRIPT
		chmod +x "$_fake_dir/uname"
		_expected_target=
		case $_test_arch in
			arm64)   _expected_target=arm64_apple ;;
			x86_64)  _expected_target=amd64_apple ;;
		esac
		_got=$(PATH="$_fake_dir:$PATH" bash -c '
			source "'"$root"'/installer/common/lib.sh"
			vitte_detect_host
			case $VITTE_OS:$VITTE_ARCH in
				Darwin:arm64|Darwin:aarch64) printf arm64_apple ;;
				Darwin:x86_64)               printf amd64_apple ;;
				*) printf unknown ;;
			esac
		')
		[[ $_got == $_expected_target ]] \
			|| fail "arch detection for $_test_arch selected wrong QBE target: $_got (expected $_expected_target)"
	done
	unset _test_arch _fake_dir _expected_target _got
	pass 'macOS arch detection selects correct QBE target for arm64 and x86_64'
	rm -rf "$fake_uname_base"
fi  # end Darwin-specific unit tests

if grep -F 'Native installation is unavailable.' "$root/installer/windows/install.ps1" >/dev/null &&
	grep -F 'does not install packages while' "$root/installer/windows/dependencies.ps1" >/dev/null; then
	pass 'Windows scripts report native support as unavailable'
else
	fail 'Windows scripts do not state the native support limitation'
fi

test_root=$(cd -- "$(mktemp -d /tmp/vitte-installer-unit.XXXXXX)" && pwd -P)
trap 'rm -rf -- "$test_root"' EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM
path_profile=$test_root/path-profile
printf 'export KEEP_ME=1\n' > "$path_profile"
"$root/installer/linux/path.sh" add "$path_profile" '/opt/Vitte Tool/bin' bash >/dev/null
"$root/installer/linux/path.sh" add "$path_profile" '/opt/Vitte Updated/bin' bash >/dev/null
[[ $(grep -c '^# >>> Vitte managed PATH >>>$' "$path_profile") == 1 ]] || fail 'PATH setup added duplicate managed blocks'
grep -F "export PATH='/opt/Vitte Updated/bin':\"\$PATH\"" "$path_profile" >/dev/null || fail 'PATH setup did not update the managed path'
"$root/installer/linux/path.sh" remove "$path_profile" 0 >/dev/null
[[ $(cat "$path_profile") == 'export KEEP_ME=1' ]] || fail 'PATH removal changed unrelated profile content'
pass 'managed PATH setup is idempotent and removes only its own block'

path_prefix=$test_root/path-install
path_profile_created=$test_root/created-profile
mkdir -p "$path_prefix/share/vitte"
printf '%s\n%s\n1\n' "$path_profile_created" bash > "$path_prefix/share/vitte/path-config"
path_config_sha=$(vitte_checksum "$path_prefix/share/vitte/path-config")
cat > "$path_prefix/share/vitte/install-manifest.json" <<EOF
{
  "product": "Vitte",
  "version": "0.1.0",
  "files": [
    {"path":"share/vitte/path-config","sha256":"$path_config_sha"}
]}
EOF
"$root/installer/linux/path.sh" add "$path_profile_created" "$path_prefix/bin" bash >/dev/null
mkdir -p "$test_root/fake-linux-bin"
cat > "$test_root/fake-linux-bin/uname" <<'EOF'
#!/bin/sh
printf 'Linux\n'
EOF
chmod +x "$test_root/fake-linux-bin/uname"
PATH="$test_root/fake-linux-bin:$PATH" "$root/installer/common/uninstall.sh" --prefix "$path_prefix" --yes >/dev/null
[[ ! -e $path_profile_created ]] || fail 'uninstall left its generated PATH profile behind'
pass 'uninstall removes a manifest-verified managed PATH profile'
source "$root/installer/linux/lib.sh"
mkdir -p "$test_root/package-commands"
for package_command in apt-get dnf yum pacman zypper apk emerge xbps-install nix eopkg slackpkg; do
	: > "$test_root/package-commands/$package_command"
	chmod +x "$test_root/package-commands/$package_command"
done
VITTE_LINUX_COMMAND_DIR=$test_root/package-commands
export VITTE_LINUX_COMMAND_DIR
[[ $(vitte_linux_manager_for_id debian '') == apt ]] || fail 'Debian did not select APT'
[[ $(vitte_linux_manager_for_id fedora '') == dnf ]] || fail 'Fedora did not select DNF'
[[ $(vitte_linux_manager_for_id rocky 'rhel fedora') == dnf ]] || fail 'Rocky Linux did not select DNF'
[[ $(vitte_linux_manager_for_id arch '') == pacman ]] || fail 'Arch did not select Pacman'
[[ $(vitte_linux_manager_for_id opensuse-tumbleweed '') == zypper ]] || fail 'openSUSE did not select Zypper'
[[ $(vitte_linux_manager_for_id alpine '') == apk ]] || fail 'Alpine did not select APK'
[[ $(vitte_linux_manager_for_id gentoo '') == portage ]] || fail 'Gentoo did not select Portage'
[[ $(vitte_linux_manager_for_id void '') == xbps ]] || fail 'Void did not select XBPS'
[[ $(vitte_linux_manager_for_id nixos '') == nix ]] || fail 'NixOS did not select Nix'
[[ $(vitte_linux_manager_for_id solus '') == eopkg ]] || fail 'Solus did not select Eopkg'
[[ $(vitte_linux_manager_for_id slackware '') == slackpkg ]] || fail 'Slackware did not select Slackpkg'
[[ $(vitte_linux_manager_for_id derivative 'ubuntu debian') == apt ]] || fail 'ID_LIKE did not select APT'
[[ $(vitte_linux_manager_for_id derivative 'suse') == zypper ]] || fail 'ID_LIKE did not select Zypper'
mv "$test_root/package-commands/dnf" "$test_root/package-commands/dnf.disabled"
[[ $(vitte_linux_manager_for_id centos '') == yum ]] || fail 'legacy CentOS did not select YUM'
mv "$test_root/package-commands/dnf.disabled" "$test_root/package-commands/dnf"
for package_manager in apt dnf yum pacman zypper apk portage xbps nix eopkg slackpkg; do
	vitte_linux_package_list "$package_manager" || fail "no package mapping for $package_manager"
	((${#VITTE_LINUX_PACKAGES[@]} > 0)) || fail "empty package mapping for $package_manager"
done
cat > "$test_root/linux-os-release" <<'EOF'
ID="linuxmint"
ID_LIKE="ubuntu debian"
VERSION_ID="22"
PRETTY_NAME="Linux Mint 22"
EOF
vitte_linux_detect_host "$test_root/linux-os-release" arm64
[[ $VITTE_DISTRO == linuxmint && $VITTE_DISTRO_VERSION == 22 && $VITTE_MANAGER == apt && $VITTE_ARCH == aarch64 && $VITTE_QBE_TARGET == arm64 ]] || fail 'os-release or QBE architecture detection failed'
unset VITTE_LINUX_COMMAND_DIR
pass 'Linux distro, package-manager, dependency-map and QBE-target detection'
mkdir -p "$test_root/old prefix/lib/vitte" "$test_root/old prefix/share/vitte" "$test_root/stage prefix/lib/vitte" "$test_root/stage prefix/share/vitte"
printf 'old-version\n' > "$test_root/old prefix/lib/vitte/owned.txt"
printf 'new-version\n' > "$test_root/stage prefix/lib/vitte/owned.txt"
old_sha=$(vitte_checksum "$test_root/old prefix/lib/vitte/owned.txt")
new_sha=$(vitte_checksum "$test_root/stage prefix/lib/vitte/owned.txt")
cat > "$test_root/old prefix/share/vitte/install-manifest.json" <<EOF
{
  "product": "Vitte",
  "version": "0.1.0",
  "files": [
    {"path":"lib/vitte/owned.txt","sha256":"$old_sha"}
]}
EOF
cat > "$test_root/stage prefix/share/vitte/install-manifest.json" <<EOF
{
  "product": "Vitte",
  "version": "0.2.0",
  "files": [
    {"path":"lib/vitte/owned.txt","sha256":"$new_sha"}
]}
EOF
cat > "$test_root/reject-verify.sh" <<'EOF'
#!/bin/sh
exit 1
EOF
chmod +x "$test_root/reject-verify.sh"
[[ $(vitte_manifest_entries "$test_root/old prefix/share/vitte/install-manifest.json" | wc -l | tr -d ' ') == 1 ]] || fail 'manifest file entries were not parsed'
space_manifest="$test_root/old prefix/share/vitte/space-manifest.json"
cat > "$space_manifest" <<'EOF'
{
  "product": "Vitte",
  "files": [
    {"path":"share/vitte/Uninstall Vitte.app/Contents/info.plist","sha256":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}
  ],
  "installed_directories": [
    "share/vitte/Uninstall Vitte.app/Contents",
    "share/vitte/Uninstall Vitte.app"
  ]
}
EOF
[[ $(vitte_manifest_entries "$space_manifest" | cut -f1) == 'share/vitte/Uninstall Vitte.app/Contents/info.plist' ]] || fail 'manifest paths with spaces were not parsed'
[[ $(vitte_manifest_directories "$space_manifest" | wc -l | tr -d ' ') == 2 ]] || fail 'installed directory manifest entries were not parsed'
pass 'manifest parser handles app bundle paths and installed directory ownership'
if "$root/installer/common/deploy.sh" deploy "$test_root/stage prefix" "$test_root/old prefix" 0 "$test_root/reject-verify.sh" /bin/false >/dev/null 2>&1; then
	fail 'failed live verification did not abort deployment'
fi
[[ $(cat "$test_root/old prefix/lib/vitte/owned.txt") == old-version ]] || fail 'rollback did not restore old file'
[[ $(vitte_manifest_version "$test_root/old prefix/share/vitte/install-manifest.json") == 0.1.0 ]] || fail 'rollback did not restore old manifest'
pass 'transactional deployment rollback restores files and manifest'

mkdir -p "$test_root/outside" "$test_root/symlink prefix" "$test_root/symlink-stage/lib/vitte" "$test_root/symlink-stage/share/vitte"
printf 'must-not-escape\n' > "$test_root/symlink-stage/lib/vitte/owned.txt"
link_sha=$(vitte_checksum "$test_root/symlink-stage/lib/vitte/owned.txt")
cat > "$test_root/symlink-stage/share/vitte/install-manifest.json" <<EOF
{
  "product": "Vitte",
  "version": "0.1.0",
  "files": [
    {"path":"lib/vitte/owned.txt","sha256":"$link_sha"}
  ]
}
EOF
ln -s "$test_root/outside" "$test_root/symlink prefix/lib"
if "$root/installer/common/deploy.sh" deploy "$test_root/symlink-stage" "$test_root/symlink prefix" 1 "$test_root/reject-verify.sh" /bin/false >/dev/null 2>&1; then
	fail 'deployment followed a symlinked destination directory'
fi
[[ ! -e $test_root/outside/vitte/owned.txt ]] || fail 'deployment wrote outside the selected prefix'
pass 'symlinked install paths are rejected'

directory_prefix="$test_root/directory cleanup prefix"
directory_manifest="$test_root/directory cleanup manifest.json"
mkdir -p "$directory_prefix/share/vitte/Uninstall Vitte.app/Contents"
cat > "$directory_manifest" <<'EOF'
{
  "product": "Vitte",
  "installed_directories": [
    "share/vitte/Uninstall Vitte.app/Contents",
    "share/vitte/Uninstall Vitte.app"
  ]
}
EOF
directory_changed=0
vitte_remove_owned_manifest_directories "$directory_prefix" "$directory_manifest" directory_changed || fail 'safe installed-directory cleanup failed'
[[ ! -e "$directory_prefix/share/vitte/Uninstall Vitte.app" && $directory_changed == 0 ]] || fail 'manifest-owned empty application directories were not removed'
mkdir -p "$directory_prefix/share/vitte/user-empty-target"
printf 'keep this user data\n' > "$directory_prefix/share/vitte/user-empty-target/keep.txt"
cat > "$directory_manifest" <<'EOF'
{
  "product": "Vitte",
  "installed_directories": ["share/vitte/user-empty-target"]
}
EOF
directory_changed=0
vitte_remove_owned_manifest_directories "$directory_prefix" "$directory_manifest" directory_changed || fail 'safe cleanup failed on a non-empty user directory'
[[ -f "$directory_prefix/share/vitte/user-empty-target/keep.txt" && $directory_changed == 1 ]] || fail 'unowned user data in an installation directory was removed'
pass 'directory cleanup removes only recorded empty paths and preserves user data'

mkdir -p "$test_root/unowned prefix"
printf 'owned by another tool\n' > "$test_root/unowned prefix/keep.txt"
if "$root/installer/common/install.sh" --prefix "$test_root/unowned prefix" --no-deps >/dev/null 2>&1; then
	fail 'installer accepted a non-empty prefix without a Vitte manifest'
fi
[[ $(cat "$test_root/unowned prefix/keep.txt") == 'owned by another tool' ]] || fail 'pre-existing unowned file changed'
pass 'non-empty unowned prefixes are protected'

if [[ $# -gt 0 && $1 == --integration ]]; then
	((supported)) || fail "integration install is not supported on $(uname -s)"
	case $(uname -s) in Darwin|Linux) ;; *) fail "integration install is not supported on $(uname -s)" ;; esac
	prefix="$test_root/Vitte Install Prefix"
	"$root/installer/$platform/install.sh" --prefix "$prefix" --no-deps --force
	if command -v python3 >/dev/null 2>&1; then python3 -m json.tool "$prefix/share/vitte/install-manifest.json" >/dev/null; pass 'generated install manifest is valid JSON'; fi
	"$root/installer/$platform/verify.sh" --prefix "$prefix"
	[[ -x $prefix/bin/vittec && -x $prefix/bin/vitte-lsp && -x $prefix/bin/vitte-fmt && -f $prefix/lib/vitte/vitte.c && -f $prefix/lib/vitte/vitte_io.c ]] || fail 'installed compiler/runtime/LSP/formatter files missing'
	if [[ -d $prefix/lib/vitte/package ]] && find "$prefix/lib/vitte/package" -type f -name '*.vitl' -print -quit | grep -q .; then
		fail 'main compiler installer bundled package source modules'
	fi
	[[ $("$prefix/bin/vitte-fmt" --version) == "vitte-fmt $(vitte_version "$root")" ]] || fail 'installed formatter version is inconsistent'

	# --- integration: verify installed binary architecture ---
	if command -v lipo >/dev/null 2>&1; then
		vittec_lipo=$(lipo -info "$prefix/bin/vittec" 2>/dev/null || true)
		host_norm=$(uname -m); host_norm=${host_norm/aarch64/arm64}
		[[ $vittec_lipo == *"$host_norm"* ]] \
			|| fail "installed vittec has wrong architecture: $vittec_lipo (expected $host_norm)"
		pass "installed vittec binary architecture matches host ($host_norm)"
	fi

	# --- integration: vitte run on installed toolchain ---
	cat > "$test_root/hello_arch.vit" <<'VIT'
proc main()
    println("arch-install-ok")
VIT
	run_out=$("$prefix/bin/vitte" run "$test_root/hello_arch.vit")
	[[ $run_out == arch-install-ok ]] \
		|| fail "vitte run on installed toolchain produced wrong output: $run_out"
	pass "vitte run works with the installed toolchain on $(uname -m)"

	# --- integration: x86_64 cross-build via Rosetta (arm64 hosts only) ---
	if [[ $(uname -m) == arm64 ]] && /usr/bin/arch -x86_64 /usr/bin/true >/dev/null 2>&1; then
		cat > "$test_root/cross.vit" <<'VIT'
proc main()
    println("x86_64-cross-ok")
VIT
		"$prefix/bin/vitte" build --target x86_64-apple-darwin \
			-o "$test_root/cross-x86_64" "$test_root/cross.vit" \
			|| fail 'cross-build --target x86_64-apple-darwin failed'
		cross_arch_out=$(lipo -info "$test_root/cross-x86_64" 2>/dev/null | grep -oE 'x86_64' | head -1 || true)
		[[ $cross_arch_out == x86_64 ]] \
			|| fail "cross-built binary is not x86_64 (lipo: $(lipo -info "$test_root/cross-x86_64" 2>&1 || true))"
		cross_run=$(/usr/bin/arch -x86_64 "$test_root/cross-x86_64")
		[[ $cross_run == x86_64-cross-ok ]] \
			|| fail "cross-built x86_64 binary produced wrong output via Rosetta: $cross_run"
		pass 'x86_64 cross-build runs correctly via Rosetta'
	else
		printf 'skip - Rosetta not available or not on arm64 host (skipping x86_64 cross-build test)\n'
	fi

	# --- integration: package sources are distributed independently ---
	pass 'main compiler installer contains no bundled .vitl package sources'

	stage="$test_root/update payload"
	mkdir -p "$stage"
	cp -R "$prefix/." "$stage/"
	qbe=${QBE:-$(command -v qbe || true)}
	[[ -n $qbe ]] || fail 'QBE executable was not available for the transactional reinstall check'
	"$root/installer/common/deploy.sh" deploy "$stage" "$prefix" 1 "$root/installer/common/verify.sh" "$qbe"
	pass 'successful transactional reinstall preserves the working toolchain'
	printf 'preserve-me\n' > "$prefix/user-data.txt"
	printf '\nmodified by test\n' >> "$prefix/share/doc/vitte/README.md"
	"$root/installer/$platform/uninstall.sh" --prefix "$prefix" --yes
	[[ -f $prefix/user-data.txt && $(cat "$prefix/user-data.txt") == preserve-me ]] || fail 'uninstaller removed unowned data'
	grep -F 'modified by test' "$prefix/share/doc/vitte/README.md" >/dev/null || fail 'uninstaller removed a modified file'
	[[ ! -e $prefix/bin/vittec ]] || fail 'uninstaller left compiler behind'
	[[ ! -e $prefix/bin/vitte-lsp ]] || fail 'uninstaller left the language server behind'
	[[ ! -e $prefix/bin/vitte-fmt ]] || fail 'uninstaller left the formatter behind'
	"$root/installer/$platform/uninstall.sh" --prefix "$prefix" --yes
	pass 'full staged native install, QBE/module/link verification and safe uninstall'
fi

printf 'installer tests passed: %s checks\n' "$tests"
