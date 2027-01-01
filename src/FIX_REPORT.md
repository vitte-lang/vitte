# Vitte correction and validation report

## Status

**Partially validated; not ready for publication.** The compiler checks, extension
tests, site checks, and a VSIX install lifecycle smoke test passed. The public APT
archive has not been deployed or installed from a clean machine, and no Marketplace
or GitHub publication was performed.

This report records work and evidence available in the current worktrees. It is not
a claim that every source file, platform, feature, or security boundary received an
exhaustive audit.

## Changes and evidence

### Compiler

- Updated the build-input fingerprint and object dependencies in `Makefile` so
  changes in test, formatter, runtime, and debugger sources invalidate stale
  objects.
- `make check`: **21 suites passed; 0 failed; 0 skipped**.
- The build/test command regenerated tracked binaries, object files, and test
  reports. These generated changes remain in the worktree and have not been
  reverted.

### VS Code extension

- Added versioned offline installation guides and online/offline documentation
  commands; made the Command Center avoid requesting metrics when the language
  client is stopped and surface installation guidance when no compiler is found.
- Added explicit README descriptions for the three documentation commands in
  `VitteLangVsCode/scripts/sync-readme.mjs`, then regenerated the README.
- `npm run check:readme-sync`: **passed** (105 commands, 182 settings).
- `npm test`: **42 passing, 7 pending**, exit code 0. The output included
  non-failing test-environment warnings about MCP server discovery.
- The extension TypeScript build, manifest check, and lint had passed in the
  preceding validation cycle. The final package command also rebuilt the client
  and server successfully.
- `npm audit` and `npm audit --prefix server` previously reported **0
  vulnerabilities** after dependency-lock updates.
- Generated [the VSIX](../VitteLangVsCode/dist/vitte-lang-2.3.10.vsix) for
  `vitte-lang.vitte-lang@2.3.10` (652 files, approximately 1.23 MB). The archive
  metadata/content check and SHA-256 sidecar verification passed. SHA-256:
  `54935e48eed2a20eeea6bee9fb9866a6a6d9ebc2d849f614f0a03fd4795aeb8b`.
- The isolated VS Code 1.151.1 smoke test successfully installed, updated, rolled
  back, activated, and uninstalled the VSIX while checking that workspace data,
  user settings, and another extension remained intact.

### Official website and package-manager guides

- Added MacPorts, APT, and Homebrew guides and integrated the installation
  comparison into site navigation and the search index.
- Site/documentation checks previously passed: **174 Vitte examples validated,
  177 HTML pages, 10,078 internal links, 0 reported failures**.
- Changes are local; the site was not deployed.

### APT repository

- The APT repository contains Debian packaging and guarded CI/publication
  automation. I dispatched a fresh, non-publishing validation on 2026-12-23:
  [run 51327065683](https://github.com/vitte-lang/apt-vitte/actions/runs/51327065683)
  completed successfully. It built native amd64/arm64 packages, validated a
  temporarily signed repository, and passed clean-container package lifecycle
  jobs on Debian 12/13 and Ubuntu 22.04/24.04 for amd64/arm64 (plus additional
  distro/architecture jobs). These checks do not prove availability of the
  public archive.
- No APT package or signed production archive has been published. The APT
  repository's own `README.md` and `DEPLOYMENT.md` identify the external
  prerequisites. During this check, `apt.vitte-lang.org` returned no A/AAAA/CNAME
  records. The production signing key and pinned fingerprint, Pages custom
  domain/HTTPS setup, and a published upstream release are also not in place.
- Live GitHub configuration checks on 2026-12-23 confirmed that the
  `apt-production` environment does not exist, the repository has no Actions
  variables or secrets for publication, and the Pages API returns 404. The
  latest publication workflow run had all jobs skipped. No published Vitte
  source release or open APT publication PR was available.
- Therefore a clean-machine `apt update` / `apt install vitte` test against the
  official public repository was **not possible**. Do not describe the public APT
  install as fixed or publish user setup commands until those prerequisites are
  completed. The CI's ephemeral signing key is not a production key.

## Principal files changed

- Compiler: `Makefile`; generated `.bin/`, object files, `.cache/`, and test
  reports.
- Website: `docs/installation.md`, `docs/installation/{macports,apt,homebrew}.md`,
  `docs/_config.yml`, `docs/_includes/sidebar.html`, `docs/search-index.json`,
  and the VS Code documentation pages/index.
- Extension: `package.json`, lockfiles, `scripts/sync-readme.mjs`, README and
  command documentation, documentation command/provider code, Command Center and
  extension activation code, offline documentation files, and extension tests.
  Packaging/verification scripts and VSIX artifacts are also present in its
  worktree.
- APT packaging repository: no local source changes in this work cycle; its
  deployment prerequisites are recorded in
  [`apt-vitte/DEPLOYMENT.md`](../apt-vitte/DEPLOYMENT.md).

## Unresolved items and publication

1. **Marketplace identity:** the built package uses `vitte-lang.vitte-lang`.
   The Marketplace listing previously observed was `VitteStudio.vitte-studio`,
   while a later request specified publisher `vittestudio`. A publisher rename
   or a different extension identifier can create a separate listing and break
   update continuity. Ownership and migration strategy were not established, so
   the published identity was not changed and no release was uploaded.
2. **APT production:** configure and verify public DNS, GitHub Pages custom
   domain/HTTPS, production signing secrets and fingerprint, and an eligible
   upstream source release; then test the published repository from clean Debian
   and Ubuntu environments before calling installation complete.
3. **Commits and pull requests:** none were created. The compiler and extension
   worktrees contain many existing local changes and generated artifacts; no
   commit or PR was made because the requested changes could not be safely
   separated from the other local work without risking inclusion of unrelated
   changes.
4. **Remaining validation:** no exhaustive multi-platform/performance/memory
   benchmark was run, and the complete requested audit of all compiler,
   extension, packaging, and deployment behavior remains outstanding. The VSIX
   packaging tool reports a bundling/performance advisory (652 files, including
   334 JavaScript files); this is not a packaging failure and was not addressed
   in this work.

No automatic publication was performed.
