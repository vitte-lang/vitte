---
title: Vittesh
description: Status, source repository, and release evidence for the independent Vittesh shell project.
permalink: /tools/vittesh/
section: Tools
section_url: /tools/
---

# Vittesh

Vittesh is a separate shell project in the [`vitte-lang/vittesh` repository](https://github.com/vitte-lang/vittesh), not a command bundled with the Vitte compiler. Its repository README labels the project `0.1.0` and describes a Vitte-based system shell.

## Status

The README's implementation table marks the command vocabulary as designed, the grammar as draft, and the lexer, parser, REPL, native command execution, object registry, typed pipelines, transaction engine, capability enforcement, POSIX support, Windows support, and Voyager_49 integration as planned. These entries are project plans, not currently available shell features. This site does not present the aspirational command examples as runnable Vittesh commands.

## Version and installation

The `0.1.0` value is a README badge; the repository has no matching Git tag, GitHub Release, or downloadable release asset in the inspected release metadata. The repository contains a `CMakeLists.txt`, `Makefile`, and source tree, but it does not publish an installation command or packaged binary that can be recommended as a supported install path. Follow the project repository for current development.

## Project separation

Vittesh is not `vitte`, `vittec`, or the Vitte package manager. Its proposed capabilities and versioning are independently maintained. No version relationship, compatibility matrix, or release dependency is established between the shell repository and compiler `{{ site.vitte_version }}`.
