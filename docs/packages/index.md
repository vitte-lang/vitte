---
title: Standard packages
description: Compare official registry releases with Core, IO, and Math packages in the source checkout.
permalink: /packages/
section: Packages
section_url: /packages/
---

# Standard packages

Package version numbers follow SemVer and are independent of compiler version `{{ site.vitte_version }}`. A package can exist in the source tree without having a published registry release. The pages below distinguish registry release records from source inventories and published compatibility declarations.

| Package | Source version | Official registry release | Source modules |
| --- | ---: | --- | ---: |
| [Core]({{ '/packages/core/' | relative_url }}) | `1.0.0` | `1.0.0` signed source archive | 24 |
| [IO]({{ '/packages/io/' | relative_url }}) | `0.1.0` | `0.1.0` signed source archive | 20 |
| [Math]({{ '/packages/math/' | relative_url }}) | `0.1.0` | `0.1.0` signed source archive | 53 |
| [JSON]({{ '/packages/json/' | relative_url }}) | External package record | `0.1.1` published | External source repository |

IO and Math depend on Core in their source manifests. IO and Math archives contain source files rather than precompiled libraries; their registry manifests do not declare platform or architecture support. The registry release record is distinct from a module-by-module test report.

## Source manuals

The Core, IO, and Math pages link the complete UTF-8 manuals generated from `package/{core,io,math}/documentation.txt`. A repository script synchronizes those files byte-for-byte, derives module/version data from the package manifests, and builds the site's symbol-search index. The manuals contain source-tree discrepancies and limitations as audited; the site does not silently remove entries or imply that every listed procedure compiles.

The search button in the header indexes each top-level declaration from the `.vitl` source modules. Package and declaration-kind filters narrow the catalogue; text search matches symbol names, modules, types, and exact signatures. Results link to the plain-text manual and the corresponding source line. Test-only `.vit` entry points remain separately documented in the manuals and are not listed as installable APIs.
