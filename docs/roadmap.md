---
title: Roadmap
description: Public roadmap evidence and current limitations for the Vitte compiler and ecosystem.
permalink: /roadmap/
section: Project
section_url: /about/
---

# Roadmap

The Vitte compiler repository does not contain a maintained compiler roadmap in the current checkout. The `ROADMAP.md` files under the Shoebill Editor and Vittesh projects are separate tool roadmaps; the Shoebill file is empty, while Vittesh's repository README labels its lexer, parser, REPL, command execution, transactions, security, and platform compatibility as planned.

This page therefore does not invent delivery dates or promise that a listed compiler gap is scheduled. Current compiler limits are documented in the [language reference]({{ '/language/reference/' | relative_url }}) and platform evidence in [Compatibility]({{ '/compatibility/' | relative_url }}). For proposed work, use the [Vitte issue tracker](https://github.com/vitte-lang/vitte/issues) and include a minimal reproduction, compiler version, target, and test evidence.

## Open implementation gaps

The source and current documentation identify missing generic procedures, enum/match syntax, aggregate construction forms, ownership/lifetime checking, and broader target validation. IO and Math have official source releases, but their manifests do not declare platform or architecture support. Explicit numeric casts and structure field access are implemented. This is an inventory of known gaps, not a scheduled roadmap.
