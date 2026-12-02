#!/bin/sh
set -eu

VITTE_BIN=${VITTE_BIN:-vitte}
VITTE_BOOTSTRAP_BIN=${VITTE_BOOTSTRAP_BIN:-vitte-bootstrap}
installation_share=
case "$VITTE_BIN" in
  /*) ;;
  */*)
    vitte_dir=$(CDPATH= cd -- "$(dirname "$VITTE_BIN")" && pwd)
    VITTE_BIN=$vitte_dir/$(basename "$VITTE_BIN")
    ;;
esac

case "$VITTE_BIN" in
  /*)
    install_prefix=${VITTE_BIN%/bin/vitte}
    integration_root=$install_prefix/share/vitte
    installation_share=$integration_root
    VITTE_BOOTSTRAP_BIN=$install_prefix/bin/vitte-bootstrap
    for relative in \
      editors/vim/syntax/vitte.vim \
      editors/emacs/vitte-mode.el \
      editors/nano/vitte.nanorc \
      editors/geany/filetypes.vitte.conf \
      modules/core/package.toml \
      modules/core/src/num/checked.vit \
      modules/json/package.toml \
      completions/bash/vitte \
      completions/fish/vitte.fish \
      completions/zsh/_vitte
    do
      [ -s "$integration_root/$relative" ] || {
        printf '[real-install-smoke][error] missing installed integration: %s\n' "$relative" >&2
        exit 1
      }
    done
    if command -v bash >/dev/null 2>&1; then
      bash -n "$integration_root/completions/bash/vitte"
      bash -c 'source "$1"; COMP_WORDS=(vitte ch); COMP_CWORD=1; _vitte_complete; [[ " ${COMPREPLY[*]} " == *" check "* ]]' \
        _ "$integration_root/completions/bash/vitte"
    fi
    ;;
esac

if [ -n "${WORKDIR:-}" ]; then
  mkdir -p "$WORKDIR"
else
  WORKDIR=$(mktemp -d "${TMPDIR:-/tmp}/vitte-real-install-smoke.XXXXXX")
  cleanup() { rm -rf -- "$WORKDIR"; }
  trap cleanup EXIT HUP INT TERM
fi

cat > "$WORKDIR/smoke.vit" <<'VIT'
proc main() -> int {
  return 0;
}
VIT

cat > "$WORKDIR/installed-core-smoke.vit" <<'VIT'
space installed_core_smoke;
use core::num::checked::{checked_i64_add};

proc main() -> int {
  let result = checked_i64_add(20, 22);
  if not result.success { return 1; }
  if result.value != 42 { return 2; }
  return 0;
}
VIT

cd "$WORKDIR"
unset VITTE_MODULE_PATH
unset VITTE_ROOT

# Required post-install contract:
case "$VITTE_BIN" in
  /*)
    doctor=$(dirname "$VITTE_BIN")/vitte-installer-doctor
    [ ! -x "$doctor" ] || "$doctor"
    ;;
  *)
    if command -v vitte-installer-doctor >/dev/null 2>&1; then
      vitte-installer-doctor
    fi
    ;;
esac
native_version=$("$VITTE_BIN" --version)
native_version_line=$(printf '%s\n' "$native_version" | sed -n '1p')
native_frontend=$(printf '%s\n' "$native_version" | sed -n 's/^frontend: //p' | sed -n '1p')
if [ -n "$installation_share" ] && [ -s "$installation_share/VERSION" ]; then
  expected_version=$(tr -d ' \t\r\n' < "$installation_share/VERSION")
  [ "$native_version_line" = "vitte $expected_version" ] || {
    printf '[real-install-smoke][error] installed version is %s, expected vitte %s\n' \
      "$native_version_line" "$expected_version" >&2
    exit 1
  }
fi
[ "$native_frontend" = 'Vitte command dispatcher' ] || {
  printf '[real-install-smoke][error] unexpected native frontend identity: %s\n' \
    "$native_frontend" >&2
  exit 1
}
bootstrap_version=$("$VITTE_BOOTSTRAP_BIN" --version)
bootstrap_frontend=$(printf '%s\n' "$bootstrap_version" | sed -n 's/^frontend: //p' | sed -n '1p')
[ "$bootstrap_frontend" = 'C17 bootstrap' ] || {
  printf '[real-install-smoke][error] unexpected bootstrap frontend identity: %s\n' \
    "$bootstrap_frontend" >&2
  exit 1
}
if [ -n "$installation_share" ] && [ -s "$installation_share/VERSION" ]; then
  bootstrap_version_line=$(printf '%s\n' "$bootstrap_version" | sed -n '1p')
  [ "$bootstrap_version_line" = "vitte $expected_version" ] || {
    printf '[real-install-smoke][error] installed seed version is %s, expected vitte %s\n' \
      "$bootstrap_version_line" "$expected_version" >&2
    exit 1
  }
fi
"$VITTE_BIN" --help >/dev/null
"$VITTE_BIN" check smoke.vit
"$VITTE_BIN" compile smoke.vit -o smoke

smoke_program=./smoke
[ -x "$smoke_program" ] || smoke_program=./smoke.exe
[ -x "$smoke_program" ] || {
  printf '[real-install-smoke][error] compiler produced no executable in %s\n' "$WORKDIR" >&2
  exit 1
}
"$smoke_program"

"$VITTE_BOOTSTRAP_BIN" check installed-core-smoke.vit
"$VITTE_BOOTSTRAP_BIN" compile installed-core-smoke.vit --emit-c -o installed-core-smoke.c
C_COMPILER=${CC:-cc}
"$C_COMPILER" -std=c17 installed-core-smoke.c -o installed-core-smoke
./installed-core-smoke

printf '[real-install-smoke] OK bin=%s workdir=%s\n' "$VITTE_BIN" "$WORKDIR"
