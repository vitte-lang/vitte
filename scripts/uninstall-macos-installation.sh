#!/bin/sh
set -eu

TOOLCHAIN_RECEIPT=org.vitte.toolchain
EDITOR_RECEIPT=org.vitte.editors
INSTALLATION_MANIFEST=/usr/local/share/vitte/INSTALLATION.json
WORK_DIR=$(mktemp -d "${TMPDIR:-/tmp}/vitte-uninstall.XXXXXX")

cleanup() {
  rm -rf "$WORK_DIR"
}
trap cleanup EXIT HUP INT TERM

die() {
  printf '[vitte-uninstall][error] %s\n' "$*" >&2
  exit 1
}

[ "$(id -u)" -eq 0 ] ||
  die "run with sudo to remove the system installation"
[ -s "$INSTALLATION_MANIFEST" ] ||
  die "installation marker not found at $INSTALLATION_MANIFEST; nothing was removed"

plutil -extract name raw -o - "$INSTALLATION_MANIFEST" 2>/dev/null |
  grep -Fxq vitte ||
  die "invalid Vitte installation manifest"

is_managed_file() {
  case "$1" in
    usr/local/bin/vitte | \
    usr/local/bin/vittec | \
      usr/local/bin/vitte-bootstrap | \
    usr/local/bin/vitte-installer-doctor | \
    usr/local/bin/vitte-uninstall | \
    usr/local/libexec/vitte/* | \
    usr/local/share/vitte/* | \
    usr/local/share/vim/vimfiles/* | \
    usr/local/share/emacs/site-lisp/* | \
    usr/local/share/nano/vitte.nanorc | \
    usr/local/share/geany/filedefs/* | \
    usr/local/etc/bash_completion.d/vitte | \
    usr/local/share/fish/vendor_completions.d/vitte.fish | \
    usr/local/share/zsh/site-functions/_vitte | \
    opt/homebrew/etc/bash_completion.d/vitte | \
    opt/homebrew/share/fish/vendor_completions.d/vitte.fish | \
    opt/homebrew/share/zsh/site-functions/_vitte | \
    'Library/Application Support/geany/filedefs/'*) return 0 ;;
    *) return 1 ;;
  esac
}

is_managed_directory() {
  case "$1" in
    usr | usr/local | \
    usr/local/bin | \
    usr/local/libexec | usr/local/libexec/vitte | \
    usr/local/share | usr/local/share/vitte | \
    usr/local/share/vim | usr/local/share/vim/vimfiles | \
    usr/local/share/emacs | usr/local/share/emacs/site-lisp | \
    usr/local/share/nano | \
    usr/local/share/geany | usr/local/share/geany/filedefs | \
    usr/local/etc | usr/local/etc/bash_completion.d | \
    usr/local/share/fish | usr/local/share/fish/vendor_completions.d | \
    usr/local/share/zsh | usr/local/share/zsh/site-functions | \
    opt | opt/homebrew | opt/homebrew/etc | opt/homebrew/etc/bash_completion.d | \
    opt/homebrew/share | opt/homebrew/share/fish | \
    opt/homebrew/share/fish/vendor_completions.d | \
    opt/homebrew/share/zsh | opt/homebrew/share/zsh/site-functions | \
    Library | 'Library/Application Support' | \
    'Library/Application Support/geany' | \
    'Library/Application Support/geany/filedefs' | \
    usr/local/libexec/vitte/* | \
    usr/local/share/vitte/* | \
    usr/local/share/vim/vimfiles/* | \
    usr/local/share/emacs/site-lisp/* | \
    usr/local/share/geany/filedefs/* | \
    'Library/Application Support/geany/filedefs/'*) return 0 ;;
    *) return 1 ;;
  esac
}

receipt_path() {
  relative_path=$1
  case "$relative_path" in
    ./*) relative_path=${relative_path#./} ;;
  esac
  case "$relative_path" in
    '' | /* | *\\* | .. | ../* | */../* | */..)
      die "unsafe package path in receipt: $relative_path"
      ;;
  esac
  printf '%s\n' "$relative_path"
}

assert_no_symlink_ancestors() {
  path=$1
  parent=${path%/*}
  while [ -n "$parent" ]; do
    [ ! -L "/$parent" ] ||
      die "refusing to remove files through a symbolic link: /$parent"
    case "$parent" in
      */*) parent=${parent%/*} ;;
      *) parent= ;;
    esac
  done
}

# Collect and validate both package inventories before touching installed files.
for receipt in "$TOOLCHAIN_RECEIPT" "$EDITOR_RECEIPT"; do
  pkgutil --pkg-info "$receipt" >/dev/null 2>&1 ||
    die "package receipt $receipt is missing; refusing to guess installed files"
  listing=$WORK_DIR/$receipt.files
  pkgutil --files "$receipt" > "$listing" ||
    die "could not read files owned by package receipt $receipt"
  while IFS= read -r entry; do
    [ -n "$entry" ] || continue
    relative_path=$(receipt_path "$entry")
    path=/$relative_path
    if [ -d "$path" ] && [ ! -L "$path" ]; then
      is_managed_directory "$relative_path" ||
        die "package receipt $receipt contains an unexpected directory: $relative_path"
    else
      is_managed_file "$relative_path" || is_managed_directory "$relative_path" ||
        die "package receipt $receipt contains an unexpected file: $relative_path"
    fi
    assert_no_symlink_ancestors "$relative_path"
  done < "$listing"
done

remove_nano_include() {
  nanorc=$1
  [ -f "$nanorc" ] || return 0

  /usr/bin/perl - "$nanorc" <<'PERL'
use strict;
use warnings;
use File::Basename qw(dirname);
use File::Temp qw(tempfile);

my $path = shift @ARGV;
open my $input, '<:raw', $path or die "cannot read $path: $!\n";
local $/;
my $original = <$input>;
close $input or die "cannot close $path: $!\n";
my $updated = $original;
$updated =~ s/^include "\Q\/usr\/local\/share\/nano\/vitte.nanorc\E"(?:\r\n|\n|\r|\z)//gm;
exit 0 if $updated eq $original;

my @metadata = stat($path);
@metadata or die "cannot stat $path: $!\n";
my ($output, $temporary) = tempfile('.nanorc.vitte-XXXXXXXX', DIR => dirname($path), UNLINK => 0);
binmode $output or die "cannot set raw mode for $temporary: $!\n";
print {$output} $updated or die "cannot write $temporary: $!\n";
close $output or die "cannot close $temporary: $!\n";
chmod($metadata[2] & 07777, $temporary) == 1 or die "cannot preserve mode for $path: $!\n";
chown($metadata[4], $metadata[5], $temporary) == 1 or die "cannot preserve owner for $path: $!\n";
rename($temporary, $path) or die "cannot replace $path: $!\n";
PERL
}

# Preserve all unrelated nanorc bytes and user-specific Geany configuration.
remove_nano_include /etc/nanorc
remove_nano_include /usr/local/etc/nanorc
remove_nano_include /opt/homebrew/etc/nanorc

for receipt in "$TOOLCHAIN_RECEIPT" "$EDITOR_RECEIPT"; do
  listing=$WORK_DIR/$receipt.files
  while IFS= read -r entry; do
    [ -n "$entry" ] || continue
    relative_path=$(receipt_path "$entry")
    path=/$relative_path
    if [ -L "$path" ] || [ -f "$path" ]; then
      rm -f -- "$path"
    elif [ -d "$path" ]; then
      rmdir "$path" 2>/dev/null || true
    fi
  done < "$listing"
  pkgutil --forget "$receipt" >/dev/null ||
    die "could not remove package receipt $receipt"
done

printf '%s\n' '[vitte-uninstall] compiler and package-owned editor files removed; unrelated files were preserved'
printf '%s\n' '[vitte-uninstall] user-specific Geany configuration files were left untouched'
