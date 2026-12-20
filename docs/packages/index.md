---
title: Standard packages
description: Compare official registry releases with Core, IO, and Math packages in the source checkout.
permalink: /packages/
section: Packages
section_url: /packages/
---

# Standard packages

Package version numbers follow SemVer and are independent of compiler version `{{ site.vitte_version }}`. A package can exist in the source tree without having a published registry release. The pages below distinguish release metadata from local source manifests and module checks.

| Package | Source version | Official registry releases | Source modules | Current module check |
| --- | ---: | --- | ---: | --- |
| [Core]({{ '/packages/core/' | relative_url }}) | `1.0.0` | `1.0.0` published; signed source archive | 24 | 24/24 checked |
| [IO]({{ '/packages/io/' | relative_url }}) | `0.1.0` | None published | 19 | 3/19 checked |
| [Math]({{ '/packages/math/' | relative_url }}) | `0.1.0` | None published | 53 | 0/53 checked |
| [JSON]({{ '/packages/json/' | relative_url }}) | External package record | `0.1.1` published | External source repository | Published record only |

IO and Math depend on Core in their source manifests. Their current module-check results are not release certifications. The official registry currently provides compatible release metadata for Core and a separately maintained JSON package; it does not publish IO or Math artifacts.

## Source manuals

The Core, IO, and Math pages link the complete UTF-8 manuals generated from `package/{core,io,math}/documentation.txt`. A repository script synchronizes those files byte-for-byte, derives module/version data from the package manifests, and builds the site's symbol-search index. The manuals contain source-tree discrepancies and limitations as audited; the site does not silently remove entries or imply that every listed procedure compiles.

The search button in the header indexes every symbol record parsed from those manuals, including functions, procedures, fields, structures, and constants. Search results open the complete plain-text manual for that package.
