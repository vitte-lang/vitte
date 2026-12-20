---
title: Package registry
description: Static Vitte registry routes, package records, archive integrity, and CLI behavior.
permalink: /registry/
section: Packages
section_url: /packages/
---

# Package registry

The official registry is static content hosted at `https://vitte-lang.org`. The package manager reads this published data; it does not call a package upload API. The authoritative JSON index is:

```text
https://vitte-lang.org/api/v1/packages/index.json
```

Each package has `metadata.json` and `versions.json` endpoints. Every version points to an immutable manifest under `/api/v1/packages/NAME/VERSION/manifest.json`. The manifest identifies a source archive, SHA-256 digest, compiler compatibility, dependencies, and optional signature.

## Current inventory

| Registry name | Published versions | Source of archive | Notes |
| --- | --- | --- | --- |
| `core` | `1.0.0` | This static registry | macOS AArch64 declaration; Ed25519 signed archive. |
| `json` | `0.1.1` | External GitHub release | Metadata reports compiler compatibility `0.1.1`; this site does not revalidate it against compiler `{{ site.vitte_version }}`. |

`io` and `math` are present under `package/` in this repository, with source manifest version `0.1.0`, but neither appears in the published index. The official registry therefore cannot currently resolve either package. See [Standard packages]({{ '/packages/' | relative_url }}) for module-check status.

## API routes

| Resource | Route |
| --- | --- |
| Package index | `/api/v1/packages/index.json` |
| Package metadata | `/api/v1/packages/NAME/metadata.json` |
| Version list | `/api/v1/packages/NAME/versions.json` |
| Version manifest | `/api/v1/packages/NAME/VERSION/manifest.json` |
| Core archive | `/registry/releases/core-1.0.0.tar.gz` |
| Core signature sidecar | `/registry/releases/core-1.0.0.tar.gz.sig.json` |
| Legacy TSV index | `/registry/packages.tsv` |

The legacy TSV has five pipe-separated columns: package name, package version, compatible compiler version, HTTPS archive URL, and SHA-256. JSON v1 is the richer source for release histories and dependencies.

## Integrity and package installation

The package manager requires HTTPS for remote registry sources and follows only HTTPS redirects. It checks SHA-256 before archive parsing and rejects unsafe archive paths, links, special files, duplicates, and size-limit violations. The official Core package also requires a valid Ed25519 signature from a key trusted by the client. A digest detects content changes relative to metadata; a signature authenticates the archive against the trusted signing key.

`vitte package publish --registry PATH` validates a local package, builds the deterministic source archive, and updates a local static registry directory. This operation does not publish to the internet by itself. Deployment of the updated `docs/` tree is a separate hosting operation.

## Registry and CLI consistency

Package commands use the configured static registry by default. `vitte search core`, `vitte info core`, `vitte package versions core`, `vitte verify core`, and other package commands consume the metadata routes above. `vitte install NAME...` accepts one or more names and applies the request atomically, but every requested package must have a compatible published release. The current index has Core and JSON only; installing `core io math` as one command is not currently satisfiable from the official registry.

Project packages are installed below `.vitte/packages/`; the CLI writes requirements to `vitte.toml` and exact selections and checksums to `vitte.lock`. The package manager does not execute downloaded package code. See the [CLI reference]({{ '/cli/' | relative_url }}) for aliases and command details.
