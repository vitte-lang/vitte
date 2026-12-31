# Changelog

This file records changes to the compiler repository. Published compiler and
package release evidence is tracked in the [release record](docs/releases.md).
Compiler version strings use the project's calendar format and are not
Semantic Versioning.

## Unreleased

### Documentation and CI

- Added a linked technical-documentation map for the compiler architecture,
  intermediate representations, runtime and ABI, LLVM backend, targets,
  optimization, debugging, JIT, LSP protocol, security, benchmarks, packaging,
  and bootstrap boundaries.
- Split pull-request checks from weekly and manually selected platform,
  differential, sanitizer, and fuzzing campaigns. These workflows report
  unsupported platforms and known failures instead of treating them as passes.
- Corrected the website's compiler-version and language-server descriptions
  to match the source checkout and the implemented server protocol.

## Release records

- Source version `2.1_01.2026` is recorded in this checkout.
- The separate signed Debian/Ubuntu APT repository lists
  `1.0+202612.4-1`, but its package README states that the binary bundles QBE
  1.3. It is not validated as a distribution of this LLVM-only source tree.
- The public GitHub release page currently lists the older
  `Experimental_Version` pre-release; it is not the LLVM build in this
  checkout.

See [`docs/releases.md`](docs/releases.md) for the website's release record,
platform assets, digests, and package registry entries.
