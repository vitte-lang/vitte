# Vitte package manager and registry

## Scope and current state

The vitte POSIX driver exposes package commands through the existing standard-library Python helper. It uses no npm, Cargo, PyPI package, or server-side service. The helper is installed beside the driver by make install; package commands require Python 3.10 or later, just like the other project-management commands. The C compiler, grammar, QBE backend, and import grammar were not changed.

The compiler already resolves .vitl imports through VITTE_PATH. During project builds, the driver prepends .vitte/packages/ and then the installed standard library. An installed package is exposed as .vitte/packages/<package-name>/<module>.vitl; directory imports such as #import <demo> and individual imports such as #import <demo/parser> use the compiler's existing resolver. The manager refuses names that collide with the installed standard library.

The site source and its deployment workflow are in the sibling `vitte-lang/vitte` checkout, while this package-manager implementation is in `vitte-core`. The site checkout was updated locally with the `/packages/` catalogue, category and package pages, generated static JSON v1 routes, and Pages validation. Its own Git worktree already contains unrelated user changes; no files outside the package metadata, generator, catalogue assets/pages, and Pages workflow were changed for this task. Nothing was pushed and the live site was not deployed. The public site still exposes its existing module catalogue at [vitte-lang.org/modules](https://vitte-lang.org/modules/) and static index at [vitte-lang.org/registry/packages.tsv](https://vitte-lang.org/registry/packages.tsv); the new `/packages/` and `/api/v1/packages/...` routes are source changes that become live only after a reviewed site-repository update and deployment.

## Commands

    vitte search [QUERY] [--category NAME] [--author NAME] [--license NAME] [--platform NAME] [--json]
    vitte package info NAME [--json]
    vitte package versions NAME
    vitte package dependencies NAME
    vitte package docs NAME
    vitte download NAME[@VERSION] [--output DIRECTORY]
    vitte add NAME[@CONSTRAINT] [--dev]
    vitte add --archive FILE --sha256 HASH
    vitte remove NAME
    vitte update [NAME]
    vitte fetch [--locked] [--offline]
    vitte tree [--json]
    vitte outdated [--json]
    vitte build [--locked] [--offline]
    vitte package init NAME
    vitte package validate
    vitte package pack [--output FILE]
    vitte publish --dry-run
    vitte cache clean [--dry-run]

vitte install NAME is an alias for vitte add NAME. The --dev flag records a dependency under [dev-dependencies]; other dependencies go under [dependencies]. vitte add NAME@latest selects the latest stable compatible release. vitte update is the operation that may move existing pins.

Examples:

    vitte search json
    vitte add json@0.1.1
    vitte fetch --locked --offline
    vitte build --locked
    vitte tree

## Registry protocol

The default registry is the official HTTPS index at https://vitte-lang.org/registry/packages.tsv. The client validates TLS with the platform trust store, follows only HTTPS redirects, limits metadata to 8 MiB and archives to 100 MiB, and checks the published SHA-256 before parsing or installing an archive.

The live TSV is a five-field pipe-separated static file. Each non-comment row contains:

    package-name|package-version|compatible-vitte-version|archive-https-url|sha256

It is the compatibility format for the official site as currently published. That format has no author, category, platform, dependency, documentation, or release-history fields. Commands display only fields available from the index, and search filters cannot return data the TSV does not publish.

The client also supports a static JSON v1 registry for local registries and future site deployment. A JSON index is either index/packages.json or api/v1/packages/index.json and has this shape:

    {
      "schemaVersion": 1,
      "packages": [
        {
          "name": "demo",
          "versions": [
            { "version": "1.2.3", "manifest": "demo/1.2.3/manifest.json" }
          ]
        }
      ]
    }

Each release manifest declares the identity, compatibility, dependency map, archive and digest:

    {
      "schemaVersion": 1,
      "name": "demo",
      "version": "1.2.3",
      "description": "A Vitte library",
      "license": "MIT",
      "authors": ["Example Maintainer"],
      "documentation": "https://example.invalid/demo/docs",
      "compatibility": { "vitte": ">=1.0.0,<2.0.0" },
      "dependencies": { "helper": "^2.1.0" },
      "archive": "demo-1.2.3.tar.gz",
      "sha256": "64-lowercase-or-uppercase-hex-digits"
    }

If the index omits an inline versions array, the client reads packages/NAME/versions.json; package-level metadata comes from packages/NAME/metadata.json when available. Release manifests are read from packages/NAME/VERSION/manifest.json by default. These map to the proposed /api/v1/packages/NAME/... static routes. The manifest path is resolved relative to the versioned registry directory. Archive paths in a local registry are relative to its root; remote archive paths are resolved relative to the release manifest and must use HTTPS. The published archive must contain a vitte.toml, package.toml, or manifest.toml whose name and version match the registry. The package manifest uses [dependencies] and supports a module_root string identifying the directory containing .vitl modules. The client also accepts the project-style [package] table in vitte.toml.

Local registries can be passed as --registry ./registry/. A JSON index may live at registry/index/packages.json; a TSV index may live at registry/packages.tsv. VITTE_REGISTRY can set the same source for repeated commands. Plain HTTP is refused; local directory registries need no network.

## Version rules and resolution

Package releases use Semantic Versioning 2.0.0: MAJOR.MINOR.PATCH, optional -alpha.N, -beta.N, -rc.N prerelease identifiers, and optional +build metadata. Build metadata does not affect precedence. Prereleases are excluded unless a constraint explicitly mentions a prerelease.

Supported constraints are exact versions (1.2.3), caret (^1.2.3), tilde (~1.2.3), and comma-separated comparisons (>=1.0.0,<2.0.0). Caret uses the next nonzero compatibility boundary (^1.2.3 means <2.0.0, ^0.2.3 means <0.3.0, and ^0.0.3 means <0.0.4). Tilde means the next minor version (~1.2.3 means <1.3.0).

The resolver walks package names in a stable sorted order and tries the highest compatible stable version first. It reads dependency maps from release metadata or, for the current legacy TSV, from the checksum-verified archive manifest. It detects version conflicts and dependency cycles before writing the lock. The current legacy TSV has one release record per package and no full package metadata; use the JSON v1 protocol for multi-version dependency graphs.

## Manifest and lock file

The project manifest remains vitte.toml, schema version 1. Dependencies are plain TOML tables:

    [dependencies]
    demo = "^1.2.0"

    [dev-dependencies]
    test-helper = "~0.4.0"

The manager updates the matching dependency entry while preserving unrelated manifest text. vitte.lock is TOML with version = 1, the registry source, the project requirement snapshots, and one [[package]] entry per resolved package. Each entry stores the exact version, archive source, SHA-256, and dependency edges. Do not edit the lock by hand.

vitte fetch --locked refuses a missing or stale lock. vitte build --locked and vitte build --offline fetch dependencies before compiling. Offline mode uses the local registry directory or previously cached metadata and archive; it never silently falls back to the network. The cache uses VITTE_CACHE_DIR when set, otherwise ~/Library/Caches/Vitte on macOS, ~/.cache/vitte on Linux/BSD, and %LOCALAPPDATA%\Vitte\Cache on Windows. vitte cache clean removes only Vitte-owned registry, downloads, packages, and metadata cache subdirectories. It does not remove project-installed packages.

## Archive safety and installation ownership

Archives may be .tar.gz or .zip. Extraction rejects absolute paths, parent traversal, links, special files, duplicate entries, more than 20,000 members, or more than 250 MiB of expanded data. Packages are extracted to a temporary directory, identity and checksum are checked, and only then are .vitl module sources installed. The original source tree and common documentation files are retained under the installed package's sources/ directory. Downloaded code is never executed.

.vitte/installed.json records installed paths and their hashes. Removal unlinks only unchanged, recorded files; edited or untracked package files are moved under .vitte/orphaned-packages/ and reported so they are preserved without remaining importable. Updating an installed package refuses to overwrite local changes or untracked files. Standard library names are reserved to prevent dependency substitution.

Manual vitte add --archive FILE requires a trusted SHA-256 passed with --sha256 or an adjacent .sha256 sidecar. Manual archives must be dependency-free in this implementation. The checksum proves the local file matches the supplied digest, but a digest from an untrusted source does not authenticate its publisher.

## Publishing and site integration

vitte package init NAME, validate, pack, and publish --dry-run prepare library sources and release archives. A real vitte publish does not send data: the public site is static and no upload API is published. It creates the archive and checksum locally and explains that a maintainer-reviewed submission is required. The site source is not present in this checkout, and this task does not deploy or modify the remote repository.

The public catalogue observed on 17 December 2026 lists one independently released external package, JSON 0.1.1, with SHA-256 5c74597a9787455396e7e30d70bbbff4eb123817ef0e199e5229cd2e2bfff7c0. Its registry entry marks Vitte 0.1.1 as the verified compiler version. This checkout reports 1.0_12.2026, which is not that version. The downloaded release archive was checked against the listed digest; its module sources use .vit, while this compiler's import resolver loads .vitl. The manager therefore rejects this release as incompatible before downloading it. No external package is currently installable from the public index by this compiler build without a separately verified compatible release.

The website's `/packages/` catalogue, category pages, package detail pages, browser archive links, and JSON v1 static index/metadata/version/release-manifest routes are prepared in the sibling checkout and are generated from the same `modules/*/registry.toml` source as the legacy TSV. The Pages workflow now checks generated files, runs the package-registry tests, downloads each registered archive to verify its digest/manifest, and validates built internal links. The new routes are not live yet. Submission review is documented as a maintainer-reviewed pull request; a publication API, security-advisory administration, and maintainer-management UI remain unimplemented. The CLI continues using the live TSV by default until the JSON v1 routes are deployed and verified publicly.

## Tested and remaining limits

Validation performed on macOS ARM64, 17 December 2026:

- `make` completed successfully.
- `python3 -m py_compile scripts/vitte_packages.py` completed successfully.
- `python3 tests/package_manager/run.py` passed. It builds temporary TSV and JSON registries and exercises search, package info, transitive resolution, SHA-256 checking, installation, the compiler's `.vitl` import, locked/offline builds, updates, traversal refusal, removal that preserves edited files, and manual archive installation.
- A staged `make install` under a temporary `DESTDIR` succeeded. The installed `vitte` command displayed help/version and searched the official index.
- A real download of the public `json@0.1.1` archive matched the registry SHA-256. Installing it was refused because its declared compiler compatibility is `0.1.1`, not this checkout's `1.0_12.2026`; the failed attempt left no lock or installed package behind.
- `make check` ran 16 suites: 12 passed and 4 failed. `package-manager`, `cli`, `build`, and the other unrelated passing suites completed. `semantic` and `compiler-language` fail while compiling `package/core/numeric.vitl` (two `E0300` and six `E0401` errors); `qbe-native` fails on the same numeric module; `stdlib` fails on `package/core/arithmetic.vitl` (`E0300`). These failures are outside the package-manager changes and prevent a clean whole-repository validation.

The current POSIX driver is supported only where its existing host-toolchain logic works; this work has been exercised on macOS ARM64. Linux and Windows have not been tested here. The Python helper uses the standard library, but this does not certify the CLI on Windows, where the entry-point driver is a POSIX shell script. The direct manual archive path does not resolve dependencies, publish does not upload, the legacy public TSV cannot express a complete dependency graph, and current package installs require `.vitl` sources and the compiler's existing module layout. No compatibility beyond the tested local path is claimed.

