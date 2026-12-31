---
title: Frequently asked questions
description: Practical answers about Vitte syntax, compiler stability, package versions, installation, and support.
permalink: /faq/
section: Project
section_url: /about/
---

# Frequently asked questions

## Is Vitte stable?

The source checkout records `2.1_01.2026`, but that version string alone does not establish release status or stability. The public GitHub release page still lists the older `Experimental_Version` pre-release. A separate APT package exists for an older source version; its package README says it bundles QBE 1.3 and it is not a validated distribution of this LLVM-only source tree. Read the [release record]({{ '/releases/' | relative_url }}), [packaging status]({{ '/installation/packaging/' | relative_url }}), and [platform matrix]({{ '/compatibility/' | relative_url }}).

## Does a reserved word mean the feature exists?

No. The lexer reserves words such as `enum`, `match`, `fn`, and `use`, but the current Vitte grammar has no productions for those features. Reserved status prevents their use as identifiers; it does not implement a construct.

## Does Vitte have generic procedures or explicit casts?

Generic procedures are not implemented. The compiler does support explicit numeric casts with `value as Type` and null-to-pointer casts such as `null as *i32`. Numeric casts do not check range; use a package conversion procedure when you need checked conversion behavior.

## Is there a borrow checker or garbage collector?

No. Vitte has pointer null checks and some arithmetic/array bounds checks, but no garbage collector, ownership checker, or general lifetime system. Raw pointer validity and bounds remain caller responsibilities.

## Which packages can I install?

The official registry currently lists Core `1.0.0`, IO `0.1.0`, JSON `0.1.1`, and Math `0.1.0`. Core, IO, and Math are source archives; IO and Math depend on Core and leave their own platform and architecture lists empty. Core declares macOS AArch64. These metadata fields are not a cross-platform test matrix. In this checkout, source validation covers Core 24/24, IO 20/20, and Math 53/53 modules; IO includes `buffered_writer.vitl`.

## Can I install Core, IO, and Math with one command?

The CLI accepts `vitte install core io math`, and all three names currently have compatible compiler-version records in the official registry. The multi-package install path is tested. The releases are source archives, and the registry does not publish an IO or Math platform/architecture matrix; validate the complete native dependency chain on each target you intend to support.

## Why does `vitte build` need LLVM and a C compiler?

LLVM is the only native code generation backend. The host C toolchain and linker build the executable with Vitte's hosted runtime. LLVM target availability by itself does not establish a complete operating-system port.

## Is Windows supported?

No complete native Windows driver/runtime/compiler-link path is validated in this checkout. A Windows runtime C branch does not establish support. See [Compatibility]({{ '/compatibility/' | relative_url }}).

## What does `vitte install` change?

It adds project requirements to `vitte.toml`, resolves exact versions into `vitte.lock`, and places verified package source in `.vitte/packages/`. It does not install packages globally or execute package code.

## Where should I report a compiler issue?

Open an issue at the [Vitte repository](https://github.com/vitte-lang/vitte/issues). Include the exact compiler version, OS/architecture, command, source file, and complete diagnostic output.
