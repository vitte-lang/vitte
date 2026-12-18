Vitte 1.0_12.2026 — macOS installation kit

INSTALL
  Open Vitte-Core-1.0_12.2026-macOS-arm64.pkg and follow the macOS Installer steps.
  The package targets macOS arm64 and installs under /usr/local.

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
  This kit was built with --skip-tests. Core and standard-library smoke tests
  and staged installation verification ran; the full repository test suite is
  not green because tests/vitte/io.vit expects buffered IO facade procedures
  that are not implemented in the current source tree.
  The package is unsigned unless a Developer ID Installer identity was given.
  For external distribution, sign and notarize the package before release.

SHA-256 checksums for the kit contents are in SHA256SUMS.
