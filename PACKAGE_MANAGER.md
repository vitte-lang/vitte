# Vitte package manager and static registry

This reference covers the integrated `vitte` command driver and its
standard-library Python package helper. Package installs do not execute
downloaded package code. The currently supported command entry point is the
POSIX shell driver.

## Commands

Project dependencies are stored in `vitte.toml`, pinned in `vitte.lock`, and
installed under `.vitte/packages/`.

    vitte install NAME[@CONSTRAINT] [--dev] [--registry SOURCE] [--offline]
    vitte add NAME[@CONSTRAINT] [--dev] [--registry SOURCE] [--offline]
    vitte update [NAME] [--registry SOURCE] [--offline]
    vitte upgrade [NAME] [--registry SOURCE] [--offline]
    vitte uninstall NAME
    vitte remove NAME
    vitte fetch [--locked] [--offline] [--registry SOURCE]
    vitte download NAME[@CONSTRAINT] [--output DIRECTORY] [--offline]
    vitte search [QUERY] [--category NAME] [--author NAME] [--license NAME] [--platform NAME] [--json]
    vitte info NAME [--json]
    vitte package info|versions|dependencies|docs NAME [--json]
    vitte list [--json] [--verify]
    vitte tree [--json]
    vitte outdated [--json]
    vitte verify NAME [--offline]
    vitte repair NAME [--offline]
    vitte clean [--dry-run]
    vitte cache list
    vitte cache clean [--dry-run]
    vitte registry list
    vitte registry add NAME SOURCE [--default]
    vitte registry remove NAME
    vitte registry update [NAME]
    vitte package init NAME
    vitte package validate|check|build|test
    vitte package download NAME[@CONSTRAINT]
    vitte package publish --registry STATIC_SITE_DIRECTORY [--dry-run]
    vitte doctor [--verbose]
    vitte version
    vitte help

`install` and `add` have the same behavior; `uninstall` and `remove` are
aliases; `upgrade` aliases `update`. Removing a direct dependency prunes
transitive packages no longer reachable from any direct dependency. A named
update may advance that package within its constraint. `verify` checks the
installed per-file hashes and the locked release bytes. Official Core releases
also require a valid trusted Ed25519 signature. `repair` downloads the exact
locked release and moves modified files under `.vitte/orphaned-packages/`
before restoring the managed package tree.

## Package manifest and archive

The package manifest is `vitte.toml`, schema version 1. A minimal library
manifest is:

    schema-version = 1

    [package]
    name = "example"
    version = "1.2.3"
    type = "lib"
    description = "Example Vitte library"
    authors = ["Example Maintainer"]
    license = "MIT"
    module-root = "package/example"

    [dependencies]
    helper = "^2.1.0"

Release versions use SemVer 2.0.0. `module-root` is a safe project-relative
directory with at least one regular `.vitl` module. Import syntax remains the
compiler's `#import <package/module>` form.

The official source archive is deterministic gzip-compressed POSIX tar
(`.tar.gz`), rooted at `<name>-<version>/`. The manifest, `.vitl` modules,
README/license files, tests, and documentation are included. Timestamps, owner
IDs, and usernames are normalized. No object files are required because the
compiler compiles modules with the consuming program. Third-party downloads
may use `.tar.gz` or `.zip`. Extraction refuses absolute paths, `..`, links,
special files, duplicate paths, over 100 MiB compressed, over 250 MiB expanded,
or more than 20,000 members. Package identity and version are checked after
SHA-256 verification and before installation.

`vitte package check` validates all `.vitl` modules individually. `vitte
package test` also runs executable `.vit` tests from `tests/`. `vitte package
build` checks and writes a deterministic source archive.

## Registry protocol

The preferred static registry is rooted at `https://vitte-lang.org`; the JSON
index is `/api/v1/packages/index.json`. Each package has `metadata.json` and
`versions.json`, and each release has a manifest with this shape:

    {
      "schemaVersion": 1,
      "name": "example",
      "version": "1.2.3",
      "description": "Example Vitte library",
      "license": "MIT",
      "authors": ["Example Maintainer"],
      "compatibility": {"vitte": ">=1.0.0,<2.0.0"},
      "dependencies": {"helper": "^2.1.0"},
      "archive": "https://vitte-lang.org/registry/releases/example-1.2.3.tar.gz",
      "sha256": "64 lowercase hexadecimal digits",
      "signature": {"algorithm": "ed25519", "keyId": "public-key fingerprint", "value": "base64 detached signature"}
    }

The legacy `/registry/packages.tsv` has five pipe-separated columns:
`name|version|compatible-vitte-version|archive-https-url|sha256`. A signed
release also publishes `<archive-url>.sig.json`. JSON v1 is authoritative for
version history and dependencies.

Remote sources require HTTPS, use the platform certificate store, and may
redirect only to HTTPS. Registry metadata is limited to 8 MiB and archives to
100 MiB. SHA-256 is checked before archive parsing. Official Core releases
must also pass Ed25519 verification against a locally trusted public key.
Unknown keys and invalid signatures are refused.

## Resolution and locking

Supported constraints are exact (`1.2.3`), caret (`^1.2.3`), tilde (`~1.2.3`),
and comma-separated comparisons (`>=1.0.0,<2.0.0`). Caret uses the next
non-zero compatibility boundary: `^0.2.3` is below `0.3.0`, and `^0.0.3` is
below `0.0.4`. Prereleases are excluded unless explicitly requested. Build
metadata does not affect precedence.

The resolver selects the highest compatible release first, resolves required
transitive dependencies, reports version conflicts, and refuses cycles.
`vitte.lock` records exact versions, archive sources, digests, compiler
compatibility, and dependency edges. `fetch --locked` refuses to create or
change the lock. Locked and offline builds use the recorded releases and cache
without silently switching sources. A named update keeps other locked releases
fixed.

The implemented project manifest supports required and development
dependencies. Optional and platform-conditioned dependency selection is not
implemented by the current resolver schema and must not be inferred from
unrecognized metadata fields.

## Installation, configuration, and cache

The current installation scope is project-local at `.vitte/packages/`. The CLI
adds that directory to the compiler's existing module search path. Global and
system-wide installation scopes are not currently exposed.

`VITTE_REGISTRY` overrides the default registry. `vitte registry add NAME
SOURCE` validates a named source and stores it in `registries.json` under
`VITTE_CONFIG_DIR` or the platform's conventional user configuration path.
`--default` selects a configured registry. The reserved `official` name cannot
be redirected. Local static registries are supported for development and
release staging.

The cache uses `VITTE_CACHE_DIR` or the platform cache directory. It stores
registry responses and SHA-addressed archives. Offline mode uses cached data
only and reports missing resources. Cache cleaning removes only Vitte-owned
registry, download, package, and metadata cache directories.

Package installation validates and extracts into temporary storage before
replacement. `.vitte/installed.json` records installed paths and file hashes.
Removal deletes only unchanged managed files. Edits and untracked files are
preserved in `.vitte/orphaned-packages/`. The `core`, `io`, and `math` names
are reserved for their independently versioned package releases. Installation
requires a compatible registry release; releases from the official registry
must also have a valid Ed25519 signature from a trusted key. Manual Core
archives are refused to prevent standard-library substitution. The current
official registry publishes Core `1.0.0`, IO `0.1.0`, JSON `0.1.1`, and Math
`0.1.0`. IO and Math have signed source archives and depend on Core `^1.0.0`;
their platform and architecture arrays are empty, and Core declares macOS
AArch64. These releases are not precompiled libraries or proof of portability.

## Security and key management

SHA-256 detects byte changes relative to release metadata; it does not
authenticate a publisher. Ed25519 signatures authenticate the exact archive
bytes against the public key identified by its fingerprint. The private key is
provided to the release workflow as the `VITTE_PACKAGE_SIGNING_KEY` GitHub
Actions secret, written to an owner-only temporary file, and never committed.
Only public keys and signatures are published. Key rotation requires adding
the new public key to the Vitte client trust store before publishing with it.

## Publishing and website

`vitte package publish --registry PATH` checks modules, builds and signs the
archive, then updates a local static-site source: API index and release
manifest, metadata and version files, TSV compatibility index, site catalogue,
archive, signature sidecar, and public key. It reports a local source update,
not an already-live deployment. The Core GitHub Actions workflow runs a clean
staged install, commits the registry update to the Pages source branch, then
checks the live endpoint and install/import flow.

The package page is `/packages/core/`. Machine routes are
`/api/v1/packages/core/metadata.json`, `/versions.json`, and
`/1.0.0/manifest.json`; archives are served from `/registry/releases/`.

## Validation and support boundaries

`package/core/tests/core.vit` imports the Core modules and checks representative
array, numeric, memory, pointer, allocation, and atomic behavior. Core modules
are compiled separately because combining them into one compiler invocation
can merge module scopes and duplicate external declarations. Release checks
run on macOS AArch64. Other architectures and operating systems must pass an
equivalent release gate before being declared supported; source-only archives
do not validate a backend, runtime, linker, or atomic implementation.

The package manager is integrated into the official `vitte` command but its
project-management implementation is a Python standard-library helper, not C
compiler code. The POSIX shell driver is not a native Windows entry point.
The current resolver does not implement optional/platform dependency feature
selection or global install scopes. No target beyond the tested release gate
is claimed.
