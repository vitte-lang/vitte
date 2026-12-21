---
title: Frequently asked questions
description: Practical answers about Vitte syntax, compiler stability, package versions, installation, and support.
permalink: /faq/
section: Project
section_url: /about/
---

# Frequently asked questions

## Is Vitte 1.0 stable?

The compiler version is `1.0_12.2026`, but the current GitHub release is explicitly a pre-release and the format is not SemVer. The number alone is not a stable-release guarantee. Read the [release record]({{ '/releases/' | relative_url }}) and [platform matrix]({{ '/compatibility/' | relative_url }}).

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

## Why does `vitte build` need QBE and a C compiler?

The Vitte compiler emits QBE IL. QBE produces assembly, and the host C toolchain and linker produce the native program with Vitte's hosted runtime. A QBE target mapping by itself is not a complete OS port.

## Is Windows supported?

No complete native Windows driver/runtime/compiler-link path is validated in this checkout. A Windows runtime C branch does not establish support. See [Compatibility]({{ '/compatibility/' | relative_url }}).

## What does `vitte install` change?

It adds project requirements to `vitte.toml`, resolves exact versions into `vitte.lock`, and places verified package source in `.vitte/packages/`. It does not install packages globally or execute package code.

## Where should I report a compiler issue?

Open an issue at the [Vitte repository](https://github.com/vitte-lang/vitte/issues). Include the exact compiler version, OS/architecture, command, source file, and complete diagnostic output.
