#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Standard-library helpers for the POSIX Vitte driver."""

from __future__ import annotations

import argparse
import errno
import hashlib
import json
import math
import os
import platform
import re
import signal
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from datetime import datetime, timezone
from pathlib import Path
from urllib.parse import urlsplit
from urllib.request import url2pathname


SUPPORTED_ENV = (
    "VITTE_ROOT", "VITTE_HOME", "VITTE_PATH", "VITTE_PACKAGE_PATH",
    "VITTE_CC", "VITTE_LLVM_CONFIG", "VITTE_TARGET", "VITTE_PROFILE",
    "VITTE_CACHE_DIR", "VITTE_CONFIG_DIR", "VITTE_JOBS",
    "VITTE_COLOR", "VITTEC_COLOR", "VITTEC_DIAGNOSTIC_FORMAT",
    "VITTEC_MAX_ERRORS", "VITTE_TEST_TIMEOUT", "VITTE_TEST_SEED",
)
_TARGET_SPECS = (
    ("x86_64-unknown-linux-gnu", "Linux", "x86_64", "gnu", "ELF", "X86", True),
    ("aarch64-unknown-linux-gnu", "Linux", "aarch64", "gnu", "ELF", "AArch64", True),
    ("riscv64-unknown-linux-gnu", "Linux", "riscv64", "gnu", "ELF", "RISCV", True),
    ("x86_64-unknown-linux-musl", "Linux", "x86_64", "musl", "ELF", "X86", True),
    ("aarch64-unknown-linux-musl", "Linux", "aarch64", "musl", "ELF", "AArch64", True),
    ("x86_64-apple-darwin", "Darwin", "x86_64", "darwin", "Mach-O", "X86", True),
    ("aarch64-apple-darwin", "Darwin", "aarch64", "darwin", "Mach-O", "AArch64", True),
    ("x86_64-unknown-freebsd", "FreeBSD", "x86_64", "freebsd", "ELF", "X86", True),
    ("aarch64-unknown-freebsd", "FreeBSD", "aarch64", "freebsd", "ELF", "AArch64", True),
    ("x86_64-unknown-netbsd", "NetBSD", "x86_64", "netbsd", "ELF", "X86", True),
    ("aarch64-unknown-netbsd", "NetBSD", "aarch64", "netbsd", "ELF", "AArch64", True),
    ("x86_64-unknown-openbsd", "OpenBSD", "x86_64", "openbsd", "ELF", "X86", True),
    ("aarch64-unknown-openbsd", "OpenBSD", "aarch64", "openbsd", "ELF", "AArch64", True),
    ("x86_64-unknown-dragonfly", "DragonFly", "x86_64", "dragonfly", "ELF", "X86", True),
    ("x86_64-w64-mingw32", "Windows", "x86_64", "mingw", "PE/COFF", "X86", False),
)
TARGETS = {
    triple: {
        "triple": triple,
        "system": system,
        "architecture": architecture,
        "abi": abi,
        "objectFormat": object_format,
        "llvmTarget": llvm_target,
        "pointerWidth": 64,
        "endianness": "little",
        "configuredInDriver": driver_configured,
        "backendOnly": not driver_configured,
        "crossCompilationValidated": triple == "x86_64-apple-darwin",
        "status": (
            "backend-only; hosted Windows driver/runtime unavailable"
            if not driver_configured else
            "cross-built, linked, inspected and executed under Rosetta from macOS ARM64"
            if triple == "x86_64-apple-darwin" else
            "configured mapping; target toolchain and runtime not validated"
        ),
    }
    for (triple, system, architecture, abi, object_format, llvm_target, driver_configured)
    in _TARGET_SPECS
}
COMMANDS = {
    "help": "help [COMMAND]           Show CLI usage",
    "version": "version                 Display compiler version",
    "new": "new NAME [--lib]         Create a project in ./NAME",
    "init": "init [NAME] [--lib]      Initialize the current directory",
    "build": "build [SOURCE ...]      Compile or link Vitte programs",
    "run": "run [SOURCE ...]        Build and run; pass program args after --",
    "check": "check [SOURCE ...]      Check source (uses vitte.toml); check --all",
    "test": "test --discover|--run ID  Discover or execute project tests",
    "bench": "bench [compiler]         Benchmark compiler phases or the runtime",
    "fmt": "fmt [OPTIONS] [PATH ...] Format Vitte .vit and .vitl source",
    "lint": "lint [SOURCE ...]       Run compiler semantic diagnostics",
    "clean": "clean [--release] [--dry-run] Remove recorded project build outputs",
    "info": "info [--compiler|...]|NAME Display toolchain or package information",
    "doctor": "doctor [--verbose]      Verify installation and run a smoke test",
    "debug": "debug [--backend NAME] [--dap]  Launch an installed debugger",
    "explain": "explain CODE            Explain a compiler diagnostic",
    "target": "target host|list|info   Show host and configured target mappings",
    "env": "env [VITTE_VARIABLE]    Display Vitte environment settings",
    "completion": "completion SHELL        Generate shell command completions",
    "emit-ir": "emit-ir [OPTIONS]       Emit verified LLVM intermediate representation",
    "add": "add NAME[@VERSION]     Add a registry dependency to this project",
    "install": "install NAME[@VERSION] Install a project dependency",
    "remove": "remove NAME             Remove a project dependency",
    "uninstall": "uninstall NAME          Remove a project dependency",
    "update": "update [NAME]           Update locked package versions",
    "upgrade": "upgrade [NAME]          Alias for update",
    "fetch": "fetch [--locked]        Download and install locked dependencies",
    "download": "download NAME[@VERSION] Download a verified package archive",
    "search": "search [QUERY]          Search the configured Vitte registry",
    "list": "list                    List project-installed packages",
    "verify": "verify NAME            Verify installed files and release integrity",
    "repair": "repair NAME            Restore an installed package from its lock",
    "registry": "registry ACTION        Configure and inspect package registries",
    "package": "package ACTION          Initialize, build, test, publish, or inspect a package",
    "tree": "tree                    Show the locked dependency graph",
    "outdated": "outdated                Compare locked packages with the registry",
    "publish": "publish [--dry-run]     Prepare a package registry submission",
    "cache": "cache clean|list        Remove or inspect the Vitte package cache",
    "lsp": "lsp [--stdio]            Start the native Language Server",
}


def command_help() -> int:
    print("Vitte native compiler and development toolchain")
    print("\nUsage: vitte [global options] <command> [options]\n\nCommands:")
    for description in COMMANDS.values():
        print(f"  {description}")
    print("\nBuild options:\n  -g0, -g1, -g, --debug  Select available source-debug information\n  --target TRIPLE        Select a target triple (currently validated macOS targets only)\n  --cc PATH              Select the target C compiler\n  --linker NAME          Select auto, lld, gnu, gold, mold, or apple ld\n  --sysroot DIR / --sdk DIR  Select a target SDK/sysroot\n  --link-file PATH       Add a native object or linker input (repeatable)\n  -L DIR -l NAME         Search for and link a native library\n  --export NAME          Export a Vitte procedure as a C symbol\n  --static-lib            Create a static archive\n  --shared-lib            Create a shared library")
    print("\nGlobal options:\n  -h, --help, -V, --version\n  --diagnostic-format text|simple|json|jsonl|sarif\n  --color auto|always|never\n  --max-errors N")
    print("\nUse --target TRIPLE for an LLVM target; availability depends on the LLVM installation and system toolchain.")
    print("Project commands accept a minimal vitte.toml manifest; see CLI_SYSTEM.md.")
    print("Package commands use the static official registry by default; see PACKAGE_MANAGER.md.")
    return 0


def manifest_value(manifest: Path, section: str, key: str) -> str | None:
    """Read a simple string from Vitte's documented minimal TOML subset."""
    if not manifest.is_file():
        return None
    contents = manifest.read_text(encoding="utf-8")
    schema = re.search(r"(?m)^schema-version\s*=\s*(\d+)\s*(?:#.*)?$", contents)
    if schema is None or schema.group(1) != "1":
        raise ValueError("expected schema-version = 1")
    current = ""
    for raw in contents.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        section_match = re.fullmatch(r"\[([A-Za-z0-9_.-]+)\]", line)
        if section_match:
            current = section_match.group(1)
            continue
        if current == section:
            match = re.fullmatch(re.escape(key) + r"\s*=\s*\"([^\"\r\n]*)\"\s*(?:#.*)?", line)
            if match:
                return match.group(1)
    return None


def safe_project_name(name: str) -> bool:
    return bool(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,62}", name))


def create_project(path: Path, name: str, kind: str, create_root: bool, version: str) -> int:
    path = path.expanduser().absolute()
    if create_root:
        if path.exists():
            print(f"vitte new: destination already exists: {path}", file=sys.stderr)
            return 2
        path.mkdir(parents=True)
    else:
        if not path.is_dir():
            print(f"vitte init: directory does not exist: {path}", file=sys.stderr)
            return 2

    source = "src/main.vit" if kind == "bin" else "src/lib.vitl"
    output = name if kind == "bin" else ""
    manifest = (
        "# Vitte project manifest, schema version 1\n"
        "schema-version = 1\n\n"
        "[package]\n"
        f'name = "{name}"\n'
        f'version = "{version}"\n'
        f'type = "{kind}"\n\n'
        "[build]\n"
        f'entry = "{source}"\n'
        + (f'output = "build/debug/bin/{output}"\n' if output else "")
    )
    source_text = (
        'proc main()\n    println("Hello, Vitte!")\n'
        if kind == "bin"
        else "proc library_version() -> i32\n    return 1\n"
    )
    files = {
        "vitte.toml": manifest,
        source: source_text,
        "README.md": f"# {name}\n\nA Vitte {'program' if kind == 'bin' else 'library'} project.\n",
        ".gitignore": "build/\n.vitte/\n*.ssa\n*.s\n*.o\n",
    }
    root_real = path.resolve()
    created, preserved = [], []
    for relative, content in files.items():
        destination = path / relative
        if destination.exists() or destination.is_symlink():
            preserved.append(relative)
            continue
        parent = destination.parent
        cursor = path
        unsafe_parent = False
        for component in Path(relative).parent.parts:
            cursor = cursor / component
            if cursor.is_symlink():
                unsafe_parent = True
                break
        if unsafe_parent:
            preserved.append(relative)
            continue
        parent.mkdir(parents=True, exist_ok=True)
        try:
            parent.resolve(strict=True).relative_to(root_real)
        except (OSError, ValueError):
            preserved.append(relative)
            continue
        with destination.open("x", encoding="utf-8", newline="") as output_stream:
            output_stream.write(content)
        created.append(relative)
    print(f"Initialized Vitte {kind} project '{name}' in {path}")
    for relative in created:
        print(f"  created {relative}")
    for relative in preserved:
        print(f"  kept existing {relative}")
    if preserved:
        print("Existing files were preserved; review the generated files before building.")
    return 0


def root_sources(root: Path) -> list[Path]:
    ignored = {".git", ".cache", ".bin", ".vitte", "build", "dist", "target", "node_modules"}
    found = []
    for directory, dirs, files in os.walk(root):
        dirs[:] = sorted(d for d in dirs if d not in ignored and not d.startswith("."))
        for filename in sorted(files):
            candidate = Path(directory, filename)
            if candidate.suffix in {".vit", ".vitl"}:
                found.append(candidate)
    return found


def run_check_all(args: argparse.Namespace) -> int:
    root = args.root.resolve()
    driver = str(args.driver)
    paths = [Path(source).resolve() for source in args.paths] if args.paths else root_sources(root)
    if not paths:
        print(f"No .vit or .vitl sources found under {root}", file=sys.stderr)
        return 2
    status = 0
    env = dict(os.environ, VITTE_ROOT=str(root))
    for source in paths:
        if source.suffix not in {".vit", ".vitl"} or not source.is_file():
            print(f"vitte check: not a Vitte source file: {source}", file=sys.stderr)
            status = max(status, 2)
            continue
        print(f"Checking {source}", flush=True)
        result = subprocess.run([driver, "check", str(source)], cwd=root, env=env, check=False)
        if result.returncode:
            status = max(status, 1)
    return status


def llvm_targets(llvm_config: str | None) -> list[str]:
    if not llvm_config:
        return []
    try:
        output = subprocess.run([llvm_config, "--targets-built"], capture_output=True, text=True, timeout=5, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return []
    if output.returncode != 0:
        return []
    return sorted(set(output.stdout.split()))


def tool_paths(root: Path) -> dict[str, str | None]:
    runtime_candidates = [root, root / "rt", root / "lib/vitte", root / "share/vitte/runtime"]
    runtime = next((p for p in runtime_candidates if (p / "vitte.c").is_file()), None)
    package_candidates = [root / "package", root / "lib/vitte/package", root / "share/vitte/package", root / "share/vitte/modules"]
    packages = next((p for p in package_candidates if p.is_dir()), None)
    compiler = os.environ.get("VITTEC")
    if not compiler:
        for candidate in [root / ".bin/vittec", root / "bin/vittec"]:
            if candidate.is_file():
                compiler = str(candidate)
                break
    if not compiler:
        compiler = shutil.which("vittec")
    llvm_config = os.environ.get("VITTE_LLVM_CONFIG", os.environ.get("LLVM_CONFIG"))
    if llvm_config and not Path(llvm_config).is_file():
        llvm_config = shutil.which(llvm_config)
    if not llvm_config:
        llvm_config = shutil.which("llvm-config")
    if not llvm_config:
        selector_candidates = [
            root / "scripts/llvm_toolchain.py",
            Path(__file__).with_name("llvm_toolchain.py"),
        ]
        selector = next((candidate for candidate in selector_candidates if candidate.is_file()), None)
        if selector:
            try:
                selected = subprocess.run(
                    [sys.executable, str(selector), "--select"],
                    capture_output=True, text=True, timeout=10, check=False,
                )
                if selected.returncode == 0 and selected.stdout.strip() != "llvm-config":
                    llvm_config = selected.stdout.strip()
            except (OSError, subprocess.TimeoutExpired):
                pass
    return {
        "compiler": compiler,
        "runtime": str(runtime) if runtime else None,
        "packages": str(packages) if packages else None,
        "llvmConfig": llvm_config,
        "cCompiler": shutil.which(os.environ.get("VITTE_CC", os.environ.get("CC", "cc"))),
        "assembler": shutil.which(os.environ.get("AS", "as")),
        "linker": shutil.which(os.environ.get("LD", "ld")),
    }


def vitte_version(root: Path) -> str:
    for candidate in [root / "VERSION", root / "share/vitte/VERSION", root / "scripts/version"]:
        if candidate.is_file():
            if candidate.name == "version":
                try:
                    result = subprocess.run([str(candidate)], capture_output=True, text=True, timeout=5, check=False)
                    if result.returncode == 0:
                        return result.stdout.strip()
                except (OSError, subprocess.TimeoutExpired):
                    pass
            else:
                return candidate.read_text(encoding="utf-8").strip()
    detected = compiler_version(tool_paths(root)["compiler"])
    if detected:
        match = re.search(r"\bvittec\s+(\S+)", detected)
        if match:
            return match.group(1)
    return "unknown"


def compiler_version(path: str | None) -> str | None:
    if not path:
        return None
    try:
        result = subprocess.run([path, "-v"], capture_output=True, text=True, timeout=5, check=False)
        if result.returncode != 0:
            return None
        return (result.stdout or result.stderr).strip().splitlines()[0]
    except (OSError, subprocess.TimeoutExpired, IndexError):
        return None


def llvm_config_version(path: str | None) -> str | None:
    if not path:
        return None
    try:
        result = subprocess.run([path, "--version"], capture_output=True, text=True, timeout=5, check=False)
        return result.stdout.strip() if result.returncode == 0 else None
    except (OSError, subprocess.TimeoutExpired):
        return None


def print_info(root: Path, output_format: str, section: str | None) -> int:
    paths = tool_paths(root)
    values = {
        "version": vitte_version(root),
        "installationDirectory": str(root),
        "system": platform.system(),
        "architecture": platform.machine(),
        **paths,
        "compilerVersion": compiler_version(paths["compiler"]),
        "runtimeVersion": None,
        "llvmVersion": llvm_config_version(paths["llvmConfig"]),
        "llvmTargets": llvm_targets(paths["llvmConfig"]),
        "cacheDirectory": os.environ.get("VITTE_CACHE_DIR", "not active; compilation cache is not implemented"),
        "configurationDirectory": (os.environ.get("VITTE_CONFIG_DIR", "") + " (unused; configuration is not implemented)") if os.environ.get("VITTE_CONFIG_DIR") else "not active; configuration is not implemented",
    }
    if output_format == "json":
        if section:
            print("vitte info: section selectors cannot be combined with --format=json", file=sys.stderr)
            return 2
        print(json.dumps(values, indent=2, ensure_ascii=False))
        return 0
    sections = {
        "compiler": ("compiler", "compilerVersion"),
        "runtime": ("runtime", "runtimeVersion"),
        "packages": ("packages",),
        "backend": ("llvmConfig", "llvmVersion", "llvmTargets", "cCompiler", "linker"),
    }
    keys = sections.get(section, tuple(values)) if section else tuple(values)
    for key in keys:
        value = values.get(key)
        if value is None:
            value = "not detected"
        print(f"{key}: {value}")
    return 0


def print_env(root: Path, output_format: str, requested: str | None) -> int:
    actual = {
        "VITTE_ROOT": str(root),
        "VITTE_HOME": os.environ.get("VITTE_HOME", str(root)),
        "VITTE_PATH": os.environ.get("VITTE_PATH", str(root / "package") if (root / "package").is_dir() else ""),
        "VITTE_PACKAGE_PATH": os.environ.get("VITTE_PACKAGE_PATH", os.environ.get("VITTE_PATH", str(root / "package") if (root / "package").is_dir() else "")),
        "VITTE_CC": os.environ.get("VITTE_CC", os.environ.get("CC", "cc")),
        "VITTE_LLVM_CONFIG": os.environ.get("VITTE_LLVM_CONFIG", os.environ.get("LLVM_CONFIG", "auto-detect")),
        "VITTE_TARGET": os.environ.get("VITTE_TARGET", "host default"),
        "VITTE_PROFILE": os.environ.get("VITTE_PROFILE", "not used; profile selection is not implemented"),
        "VITTE_CACHE_DIR": (os.environ.get("VITTE_CACHE_DIR", "") + " (unused; compilation cache is not implemented)") if os.environ.get("VITTE_CACHE_DIR") else "not active; compilation cache is not implemented",
        "VITTE_CONFIG_DIR": os.environ.get("VITTE_CONFIG_DIR", "not used by this CLI"),
        "VITTE_JOBS": os.environ.get("VITTE_JOBS", "1 (test runner default)"),
        "VITTE_COLOR": os.environ.get("VITTE_COLOR", "auto"),
        "VITTEC_COLOR": os.environ.get("VITTEC_COLOR", os.environ.get("VITTE_COLOR", "auto")),
        "VITTEC_DIAGNOSTIC_FORMAT": os.environ.get("VITTEC_DIAGNOSTIC_FORMAT", "text"),
        "VITTEC_MAX_ERRORS": os.environ.get("VITTEC_MAX_ERRORS", "unlimited"),
        "VITTE_TEST_TIMEOUT": os.environ.get("VITTE_TEST_TIMEOUT", "600 seconds"),
        "VITTE_TEST_SEED": os.environ.get("VITTE_TEST_SEED", "20261217"),
    }
    if requested:
        if requested not in SUPPORTED_ENV:
            print(f"vitte env: unsupported Vitte variable: {requested}", file=sys.stderr)
            return 2
        print(actual[requested])
        return 0
    if output_format == "json":
        print(json.dumps(actual, indent=2, ensure_ascii=False))
    else:
        for key, value in actual.items():
            print(f"{key}={value}")
    return 0


def detected_host_target() -> dict[str, object]:
    system = platform.system()
    machine = platform.machine().lower()
    architecture = {
        "amd64": "x86_64", "x64": "x86_64", "x86_64": "x86_64",
        "arm64": "aarch64", "aarch64": "aarch64", "armv8l": "aarch64",
        "riscv64": "riscv64",
    }.get(machine, machine)
    if system == "Darwin":
        triple = f"{architecture}-apple-darwin"
        abi, object_format, llvm_target = "darwin", "Mach-O", {
            "x86_64": "X86", "aarch64": "AArch64",
        }.get(architecture)
    elif system == "Linux":
        libc_name = platform.libc_ver()[0].lower()
        if libc_name not in {"glibc", "gnu", "musl"}:
            libc_name = "musl" if any(Path(path).exists() for path in (
                "/lib/ld-musl-x86_64.so.1", "/lib/ld-musl-aarch64.so.1",
                "/lib/ld-musl-riscv64.so.1",
            )) else "gnu"
        abi = "musl" if libc_name == "musl" else "gnu"
        triple = f"{architecture}-unknown-linux-{abi}"
        object_format = "ELF"
        llvm_target = {"x86_64": "X86", "aarch64": "AArch64", "riscv64": "RISCV"}.get(architecture)
    else:
        names = {"FreeBSD": "freebsd", "NetBSD": "netbsd", "OpenBSD": "openbsd",
                 "DragonFly": "dragonfly", "Windows": "w64-mingw32"}
        suffix = names.get(system, system.lower())
        triple = f"{architecture}-unknown-{suffix}"
        abi = suffix
        object_format = "PE/COFF" if system == "Windows" else "ELF"
        llvm_target = {"x86_64": "X86", "aarch64": "AArch64"}.get(architecture)
    return {
        "triple": triple, "system": system, "architecture": architecture,
        "abi": abi, "objectFormat": object_format, "llvmTarget": llvm_target,
        "pointerWidth": 64 if architecture in {"x86_64", "aarch64", "riscv64"} else None,
        "endianness": sys.byteorder, "isHost": True,
        "configuredInDriver": system in {"Darwin", "Linux", "FreeBSD", "NetBSD", "OpenBSD", "DragonFly"},
        "backendOnly": system == "Windows",
        "crossCompilationValidated": False,
        "status": "host detected; this does not certify target runtime support",
    }


def print_targets(root: Path, action: str, target: str | None, output_format: str, installed_only: bool = False) -> int:
    if action not in {"host", "list", "info"}:
        print("usage: vitte target host|list|info [TARGET] [--format=json]", file=sys.stderr)
        return 2
    if action == "host":
        records = [detected_host_target()]
    elif target == "host":
        records = [detected_host_target()]
    else:
        records = list(TARGETS.values())
    if installed_only:
        available = set(llvm_targets(tool_paths(root)["llvmConfig"]))
        records = [record for record in records if record["llvmTarget"] in available]
    if target and target != "host":
        record = TARGETS.get(target)
        if record is None:
            print(f"vitte target: target triple is not in the registry: {target}", file=sys.stderr)
            return 2
        records = [record]
    if output_format == "json":
        print(json.dumps(records, indent=2))
    else:
        for record in records:
            print(f"{record['triple']}: LLVM {record['llvmTarget'] or 'unavailable'}; {record['status']}")
    return 0


def command_doctor(root: Path, driver: str, output_format: str, verbose: bool) -> int:
    paths = tool_paths(root)
    checks = []

    def add(name: str, ok: bool, detail: str, required: bool = True) -> None:
        checks.append({"name": name, "status": "PASS" if ok else ("FAIL" if required else "SKIP"), "detail": detail})

    add("vittec", bool(paths["compiler"]), str(paths["compiler"] or "not found"))
    llvm_config = paths["llvmConfig"]
    add("LLVM toolchain", bool(llvm_config), str(llvm_config or "llvm-config not found"))
    add("C compiler", bool(paths["cCompiler"]), str(paths["cCompiler"] or "not found"))
    add("hosted C runtime", bool(paths["runtime"]), str(paths["runtime"] or "not found"))
    add("Vitte packages", bool(paths["packages"]), str(paths["packages"] or "not found"))
    driver_path = shutil.which(driver) or (str(Path(driver).resolve()) if Path(driver).is_file() else None)
    add("vitte driver", driver_path is not None, str(driver_path or "not found"))
    frontend_candidates = [root / ".bin/vitte-dbg", root / "bin/vitte-dbg"]
    debugger_frontend = next((str(path) for path in frontend_candidates if path.is_file() and os.access(path, os.X_OK)), None)
    debugger_frontend = debugger_frontend or shutil.which("vitte-dbg")
    add("vitte-dbg frontend", debugger_frontend is not None,
        str(debugger_frontend or "not found"), required=False)
    native_debuggers = [f"{name}={path}" for name in ("gdb", "lldb") if (path := shutil.which(name))]
    add("native debugger", bool(native_debuggers), ", ".join(native_debuggers) or "GDB and LLDB not found", required=False)
    dap_adapter = shutil.which("lldb-dap") or shutil.which("lldb-vscode")
    if debugger_frontend:
        try:
            backend_result = subprocess.run([debugger_frontend, "--list-backends"],
                                            capture_output=True, text=True, timeout=5, check=False)
            if backend_result.returncode == 0:
                for line in backend_result.stdout.splitlines():
                    name, separator, path = line.partition(":")
                    if separator and name.strip() == "lldb-dap" and path.strip() != "unavailable":
                        dap_adapter = path.strip()
                        break
        except (OSError, subprocess.TimeoutExpired):
            pass
    add("LLDB DAP adapter", dap_adapter is not None, dap_adapter or "not found", required=False)
    path_command = shutil.which("vitte")
    add("PATH command lookup", path_command is not None, path_command or "vitte is not on PATH; explicit driver path is available", required=False)
    if all(paths[key] for key in ("compiler", "cCompiler", "runtime")):
        with tempfile.TemporaryDirectory(prefix="vitte-doctor-") as temporary:
            source = Path(temporary) / "smoke.vit"
            source.write_text("proc main()\n    return\n", encoding="utf-8")
            env = dict(os.environ, VITTE_ROOT=str(root))
            try:
                result = subprocess.run([driver, "run", str(source)], cwd=temporary, env=env,
                                        capture_output=True, text=True, timeout=30, check=False)
            except (OSError, subprocess.TimeoutExpired) as error:
                add("native compile and run", False, str(error))
            else:
                add("native compile and run", result.returncode == 0,
                    "LLVM backend, system linker and runtime smoke test" if result.returncode == 0 else result.stderr.strip())
                if verbose and result.stdout:
                    checks[-1]["output"] = result.stdout
    else:
        add("native compile and run", False, "not attempted; install the missing compiler/backend/runtime first", required=False)
    if output_format == "json":
        print(json.dumps({"version": vitte_version(root), "checks": checks}, indent=2, ensure_ascii=False))
    else:
        for item in checks:
            print(f"[{item['status']}] {item['name']}: {item['detail']}")
    return 1 if any(item["status"] == "FAIL" for item in checks) else 0


def command_completion(shell: str) -> int:
    commands = " ".join(COMMANDS)
    if shell == "bash":
        print(f'_vitte() {{\n    local cur="${{COMP_WORDS[COMP_CWORD]}}"\n    COMPREPLY=( $(compgen -W "{commands}" -- "$cur") )\n}}\ncomplete -F _vitte vitte')
    elif shell == "zsh":
        print(f"#compdef vitte\n_arguments '1:command:({commands})' '*::argument:->args'")
    elif shell == "fish":
        for command in COMMANDS:
            print(f"complete -c vitte -f -a {command}")
    elif shell == "powershell":
        print(f"$vitteCommands = @({', '.join(repr(command) for command in COMMANDS)})\nRegister-ArgumentCompleter -Native -CommandName vitte -ScriptBlock {{ param($wordToComplete) $vitteCommands | Where-Object {{ $_ -like \"$wordToComplete*\" }} }}")
    else:
        print("usage: vitte completion bash|zsh|fish|powershell", file=sys.stderr)
        return 2
    return 0


def command_test(args: argparse.Namespace) -> int:
    if any(
        item in {"--discover", "--run"} or item.startswith("--run=")
        for item in args.test_args
    ):
        return command_project_test(args.driver, args.test_args)
    runner = args.root / "tests/infrastructure/run.py"
    if not runner.is_file():
        print("vitte test: this distribution does not include the repository test suite; run `make check` from a source checkout", file=sys.stderr)
        return 2
    command = [sys.executable, str(runner), "--root", str(args.root), "--driver", args.driver]
    if args.compiler:
        command.extend(("--compiler", args.compiler))
    test_args = ["--jobs" if item == "-j" else item for item in args.test_args]
    if os.environ.get("VITTE_JOBS") and "--jobs" not in test_args:
        command.extend(("--jobs", os.environ["VITTE_JOBS"]))
    command.extend(test_args)
    return subprocess.run(command, check=False).returncode


_PROJECT_TEST_MAX_DIRECTORIES = 16_384
_PROJECT_TEST_MAX_ENTRIES = 100_000
_PROJECT_TEST_MAX_FILES = 2_048
_PROJECT_TEST_MAX_FILE_BYTES = 1 << 20
_PROJECT_TEST_MAX_TOTAL_BYTES = 16 << 20


def _project_test_location(
    source: Path, deadline: float, remaining_bytes: int
) -> tuple[list[dict[str, object]], int, bool]:
    uri = source.as_uri()
    try:
        from vitte_source_index import declarations

        if time.monotonic() >= deadline:
            return [], 0, False
        byte_limit = min(_PROJECT_TEST_MAX_FILE_BYTES, remaining_bytes)
        with source.open("rb") as stream:
            raw = stream.read(byte_limit + 1)
        if len(raw) > byte_limit or time.monotonic() >= deadline:
            return [], len(raw), False
        contents = raw.decode("utf-8")
        procedures = [
            item for item in declarations(contents, "", str(source))
            if item["kind"] == "proc"
            and item["name"].startswith("test_")
            and re.fullmatch(
                rf"proc\s+{re.escape(str(item['name']))}\s*\(\s*\)\s*(?:->\s*Unit)?",
                str(item["signature"]),
            )
        ]
        if procedures:
            result = [
                {
                    "id": f"{source.name}#{item['name']}",
                    "name": str(item["name"]),
                    "entry": str(item["name"]),
                    "uri": uri,
                    "location": {"uri": uri, "line": max(0, int(item["line"]) - 1), "character": 0},
                }
                for item in procedures
            ]
        else:
            entry = next((item for item in declarations(contents, "", str(source))
                          if item["kind"] == "proc" and item["name"] == "main"), None)
            line = max(0, int(entry["line"]) - 1) if entry else 0
            result = [{
                "id": source.name,
                "name": source.stem,
                "uri": uri,
                "location": {"uri": uri, "line": line, "character": 0},
            }]
        if time.monotonic() >= deadline:
            return [], len(raw), False
    except (ImportError, OSError, UnicodeError, ValueError, KeyError, TypeError):
        return [], 0, False
    return result, len(raw), True


def discover_project_tests(project_root: Path) -> tuple[list[dict[str, object]], bool]:
    root = project_root.resolve(strict=True)
    tests: dict[str, dict[str, object]] = {}
    pending = [root]
    visited_directories = 0
    deadline = time.monotonic() + 5.0
    skipped = {".git", ".vitte", ".cache", "__pycache__", "build", "dist", "node_modules", "target", "vendor"}
    complete = True
    visited_entries = 0
    source_bytes = 0

    while pending:
        if (time.monotonic() >= deadline
                or visited_directories >= _PROJECT_TEST_MAX_DIRECTORIES
                or visited_entries >= _PROJECT_TEST_MAX_ENTRIES):
            complete = False
            break
        directory = pending.pop()
        visited_directories += 1
        try:
            entries = os.scandir(directory)
        except OSError:
            complete = False
            continue

        is_test_directory = directory.name.lower() in {"test", "tests"}
        try:
            for entry in entries:
                if time.monotonic() >= deadline or visited_entries >= _PROJECT_TEST_MAX_ENTRIES:
                    complete = False
                    break
                visited_entries += 1
                if is_test_directory:
                    if not entry.name.lower().endswith(".vit"):
                        continue
                    try:
                        if not entry.is_file(follow_symlinks=False):
                            continue
                        source = Path(entry.path)
                        resolved = source.resolve(strict=True)
                        relative = resolved.relative_to(root).as_posix()
                    except (OSError, ValueError):
                        complete = False
                        continue
                    descriptors, consumed_bytes, location_complete = _project_test_location(
                        resolved, deadline, _PROJECT_TEST_MAX_TOTAL_BYTES - source_bytes
                    )
                    source_bytes += consumed_bytes
                    if not location_complete:
                        complete = False
                    for descriptor in descriptors:
                        descriptor["fileId"] = relative
                        descriptor["id"] = (
                            f"{relative}#{descriptor['entry']}"
                            if descriptor.get("entry") else relative
                        )
                        tests[str(descriptor["id"])] = descriptor
                    if len(tests) > _PROJECT_TEST_MAX_FILES:
                        complete = False
                        break
                    continue

                try:
                    if not entry.is_dir(follow_symlinks=False):
                        continue
                except OSError:
                    complete = False
                    continue
                if entry.name.startswith(".") or entry.name.lower() in skipped:
                    continue
                pending.append(Path(entry.path))
        except OSError:
            complete = False
        finally:
            entries.close()

        if not complete:
            break

    return [tests[name] for name in sorted(tests)], complete


def _error_test_result(test_id: str, root: Path, message: str) -> dict[str, object]:
    uri = root.as_uri()
    name = Path(test_id).stem or test_id
    return {
        "id": test_id,
        "name": name,
        "uri": uri,
        "location": {"uri": uri, "line": 0, "character": 0},
        "state": "errored",
        "startedAt": datetime.now(timezone.utc).isoformat(timespec="milliseconds"),
        "durationMs": 0,
        "exitCode": None,
        "message": message,
        "output": {"text": "", "truncated": False},
    }


def _project_test_context(project_root: Path, source: Path) -> tuple[Path, dict[str, str]]:
    root = project_root.resolve(strict=True)
    current = source.parent.parent.resolve(strict=True)
    existing_path = os.environ.get("VITTE_PATH", "")
    while True:
        manifest = current / "vitte.toml"
        if manifest.is_file() and not manifest.is_symlink():
            try:
                package_name = manifest_value(manifest, "package", "name")
                module_root = manifest_value(manifest, "package", "module-root")
                if package_name:
                    module_root = module_root or f"package/{package_name}"
                    module_path = (current / module_root).resolve(strict=True)
                    module_path.relative_to(current.resolve(strict=True))
                    if module_path.is_dir():
                        package_store = current / ".vitte" / "packages"
                        path_entries = [str(module_path.parent)]
                        if package_store.is_dir() and not package_store.is_symlink():
                            path_entries.append(str(package_store.resolve()))
                        path_entries.extend(item for item in existing_path.split(os.pathsep) if item)
                        environment = dict(os.environ)
                        environment["VITTE_PATH"] = os.pathsep.join(dict.fromkeys(path_entries))
                        return current, environment
            except (OSError, ValueError):
                pass
        if current == root or current.parent == current:
            break
        try:
            current.relative_to(root)
        except ValueError:
            break
        current = current.parent
    return root, dict(os.environ)


def _project_test_timeout_default() -> float:
    try:
        return float(os.environ.get("VITTE_TEST_TIMEOUT", "60"))
    except ValueError:
        return 60.0


class _TestProcessTerminationError(OSError):
    pass


def _terminate_windows_descendants(root_pid: int) -> None:
    import ctypes
    from ctypes import wintypes

    class ProcessEntry32W(ctypes.Structure):
        _fields_ = [
            ("dwSize", wintypes.DWORD),
            ("cntUsage", wintypes.DWORD),
            ("th32ProcessID", wintypes.DWORD),
            ("th32DefaultHeapID", ctypes.c_size_t),
            ("th32ModuleID", wintypes.DWORD),
            ("cntThreads", wintypes.DWORD),
            ("th32ParentProcessID", wintypes.DWORD),
            ("pcPriClassBase", ctypes.c_long),
            ("dwFlags", wintypes.DWORD),
            ("szExeFile", wintypes.WCHAR * 260),
        ]

    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    snapshot_processes = kernel32.CreateToolhelp32Snapshot
    snapshot_processes.argtypes = [wintypes.DWORD, wintypes.DWORD]
    snapshot_processes.restype = wintypes.HANDLE
    first_process = kernel32.Process32FirstW
    first_process.argtypes = [wintypes.HANDLE, ctypes.POINTER(ProcessEntry32W)]
    first_process.restype = wintypes.BOOL
    next_process = kernel32.Process32NextW
    next_process.argtypes = [wintypes.HANDLE, ctypes.POINTER(ProcessEntry32W)]
    next_process.restype = wintypes.BOOL
    open_process = kernel32.OpenProcess
    open_process.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    open_process.restype = wintypes.HANDLE
    terminate_process = kernel32.TerminateProcess
    terminate_process.argtypes = [wintypes.HANDLE, wintypes.UINT]
    terminate_process.restype = wintypes.BOOL
    close_handle = kernel32.CloseHandle
    close_handle.argtypes = [wintypes.HANDLE]
    close_handle.restype = wintypes.BOOL

    snapshot = snapshot_processes(0x00000002, 0)
    if snapshot == wintypes.HANDLE(-1).value:
        raise OSError(ctypes.get_last_error(), "CreateToolhelp32Snapshot failed")
    children: dict[int, list[int]] = {}
    try:
        entry = ProcessEntry32W()
        entry.dwSize = ctypes.sizeof(entry)
        if not first_process(snapshot, ctypes.byref(entry)):
            error = ctypes.get_last_error()
            if error != 18:
                raise OSError(error, "Process32FirstW failed")
        else:
            while True:
                children.setdefault(entry.th32ParentProcessID, []).append(
                    entry.th32ProcessID
                )
                if not next_process(snapshot, ctypes.byref(entry)):
                    error = ctypes.get_last_error()
                    if error != 18:
                        raise OSError(error, "Process32NextW failed")
                    break
    finally:
        close_handle(snapshot)

    descendants: list[int] = []
    seen: set[int] = set()

    def visit(parent_pid: int) -> None:
        for child_pid in children.get(parent_pid, []):
            if child_pid in seen:
                continue
            seen.add(child_pid)
            visit(child_pid)
            descendants.append(child_pid)

    visit(root_pid)
    failures: list[str] = []
    for pid in descendants:
        handle = open_process(0x0001, False, pid)
        if not handle:
            error = ctypes.get_last_error()
            if error != 87:
                failures.append(f"OpenProcess({pid}) failed with Windows error {error}")
            continue
        try:
            if not terminate_process(handle, 1):
                error = ctypes.get_last_error()
                if error != 87:
                    failures.append(
                        f"TerminateProcess({pid}) failed with Windows error {error}"
                    )
        finally:
            close_handle(handle)
    if failures:
        raise OSError("; ".join(failures))


def _terminate_windows_test_process_tree(process: subprocess.Popen[bytes]) -> None:
    taskkill_error: Exception | None = None
    try:
        import ctypes

        system_directory = ctypes.create_unicode_buffer(32_768)
        length = ctypes.windll.kernel32.GetSystemDirectoryW(
            system_directory, len(system_directory)
        )
        if length == 0 or length >= len(system_directory):
            raise OSError(ctypes.get_last_error(), "GetSystemDirectoryW failed")
        taskkill = Path(system_directory.value) / "taskkill.exe"
        result = subprocess.run(
            [str(taskkill), "/PID", str(process.pid), "/T", "/F"],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=False,
            timeout=5,
            shell=False,
        )
        if result.returncode != 0:
            taskkill_error = OSError(f"taskkill exited with status {result.returncode}")
    except (AttributeError, OSError, subprocess.TimeoutExpired) as error:
        taskkill_error = error

    parent_error: Exception | None = None
    descendants_error: Exception | None = None
    fallback_needed = taskkill_error is not None or process.poll() is not None
    if fallback_needed:
        if taskkill_error is not None:
            try:
                process.kill()
            except OSError as error:
                if process.poll() is None:
                    parent_error = error
        try:
            _terminate_windows_descendants(process.pid)
        except (AttributeError, OSError) as error:
            descendants_error = error
        try:
            process.wait(timeout=1)
        except subprocess.TimeoutExpired:
            parent_error = parent_error or OSError(
                "parent process remained alive after fallback termination"
            )
        except OSError as error:
            parent_error = parent_error or error
        else:
            parent_error = None
        if parent_error is not None or descendants_error is not None:
            raise _TestProcessTerminationError(
                f"taskkill result was {taskkill_error or 'successful'}; fallback failed: "
                f"{parent_error or descendants_error}"
            )
    if taskkill_error is not None:
        print(
            f"vitte test: taskkill failed ({taskkill_error}); process-tree fallback completed",
            file=sys.stderr,
        )


def _terminate_test_process_tree(process: subprocess.Popen[bytes]) -> None:
    if os.name == "nt":
        _terminate_windows_test_process_tree(process)
        return

    try:
        os.killpg(process.pid, signal.SIGKILL)
    except ProcessLookupError:
        if process.poll() is None:
            process.kill()


def _test_output(output: str, already_truncated: bool = False, limit: int = 64 * 1024) -> dict[str, object]:
    truncated = already_truncated or len(output.encode("utf-8", errors="replace")) > limit
    if truncated:
        encoded = output.encode("utf-8", errors="replace")[:limit]
        output = encoded.decode("utf-8", errors="ignore")
    return {"text": output, "truncated": truncated}


def _lock_build_output(output: Path):
    normalized = os.path.normcase(os.path.realpath(output))
    owner = (
        str(os.getuid())
        if hasattr(os, "getuid")
        else os.path.normcase(os.path.abspath(Path.home()))
    )
    owner_hash = hashlib.sha256(os.fsencode(owner)).hexdigest()[:16]
    lock_root = Path(tempfile.gettempdir()) / f"vitte-build-locks-{owner_hash}"
    lock_root.mkdir(mode=0o700, parents=True, exist_ok=True)
    if lock_root.is_symlink():
        raise OSError(f"refusing to use a symlinked build-lock directory: {lock_root}")
    if hasattr(os, "getuid"):
        metadata = lock_root.stat()
        if metadata.st_uid != os.getuid():
            raise PermissionError(f"build-lock directory is not owned by this user: {lock_root}")
        if metadata.st_mode & 0o077:
            os.chmod(lock_root, 0o700)
    lock_path = lock_root / f"{hashlib.sha256(os.fsencode(normalized)).hexdigest()}.lock"
    lock_file = lock_path.open("a+b")
    if os.name == "nt":
        import msvcrt

        lock_file.seek(0, os.SEEK_END)
        if lock_file.tell() == 0:
            lock_file.write(b"\0")
            lock_file.flush()
        while True:
            lock_file.seek(0)
            try:
                msvcrt.locking(lock_file.fileno(), msvcrt.LK_NBLCK, 1)
                break
            except OSError as error:
                if error.errno not in {errno.EACCES, errno.EAGAIN, errno.EDEADLK}:
                    lock_file.close()
                    raise
                time.sleep(0.05)
    else:
        import fcntl

        fcntl.flock(lock_file.fileno(), fcntl.LOCK_EX)
    return lock_file


def _unlock_build_output(lock_file) -> None:
    try:
        if os.name == "nt":
            import msvcrt

            lock_file.seek(0)
            msvcrt.locking(lock_file.fileno(), msvcrt.LK_UNLCK, 1)
        else:
            import fcntl

            fcntl.flock(lock_file.fileno(), fcntl.LOCK_UN)
    finally:
        lock_file.close()


def _path_exists(path: Path) -> bool:
    return path.exists() or path.is_symlink()


def _remove_build_path(path: Path) -> None:
    if path.is_dir() and not path.is_symlink():
        shutil.rmtree(path)
    else:
        path.unlink(missing_ok=True)


def _backup_build_path(path: Path) -> Path | None:
    if not _path_exists(path):
        return None
    if path.is_dir() and not path.is_symlink():
        raise IsADirectoryError(f"refusing to replace directory: {path}")
    if not path.is_file() and not path.is_symlink():
        raise OSError(f"refusing to replace non-file build output: {path}")
    descriptor, backup_name = tempfile.mkstemp(
        prefix=f".{path.name}.vitte-backup.",
        dir=path.parent,
    )
    os.close(descriptor)
    backup = Path(backup_name)
    backup.unlink()
    if path.is_symlink():
        backup.symlink_to(os.readlink(path))
    else:
        try:
            os.link(path, backup)
        except OSError:
            shutil.copy2(path, backup)
    return backup


def publish_build_artifacts(
    output: Path,
    staged_output: Path,
    staged_map: Path | None,
    staged_debug_bundle: Path | None,
) -> None:
    """Publish a staged binary and its sidecars under a rollback-capable lock."""
    output = Path(os.path.abspath(output))
    staged_output = Path(os.path.abspath(staged_output))
    source_map = Path(f"{output}.vitte-map.json")
    debug_bundle = Path(f"{output}.dSYM")
    lock_file = _lock_build_output(output)
    backups: dict[Path, Path] = {}
    published: list[Path] = []
    try:
        if not staged_output.is_file():
            raise FileNotFoundError(f"staged executable or library is missing: {staged_output}")
        if staged_map is not None and not Path(staged_map).is_file():
            raise FileNotFoundError(f"staged source map is missing: {staged_map}")
        if staged_debug_bundle is not None:
            if not Path(staged_debug_bundle).is_dir():
                raise FileNotFoundError(f"staged debug bundle is missing: {staged_debug_bundle}")
            if _path_exists(debug_bundle):
                raise FileExistsError(f"refusing to overwrite existing debug bundle: {debug_bundle}")

        targets = [output, source_map]
        if staged_debug_bundle is not None:
            targets.append(debug_bundle)
        for target in targets:
            backup = _backup_build_path(target)
            if backup is not None:
                backups[target] = backup

        published.append(output)
        os.replace(staged_output, output)
        if staged_map is not None:
            published.append(source_map)
            os.replace(Path(staged_map), source_map)
        elif _path_exists(source_map):
            published.append(source_map)
            _remove_build_path(source_map)
        if staged_debug_bundle is not None:
            published.append(debug_bundle)
            os.replace(Path(staged_debug_bundle), debug_bundle)
    except (OSError, KeyboardInterrupt) as error:
        rollback_errors: list[str] = []
        for target in reversed(published):
            try:
                _remove_build_path(target)
            except OSError as rollback_error:
                rollback_errors.append(f"remove {target}: {rollback_error}")
        for target, backup in backups.items():
            try:
                os.replace(backup, target)
            except OSError as rollback_error:
                rollback_errors.append(f"restore {target}: {rollback_error}")
        if rollback_errors:
            raise RuntimeError(
                f"{error}; rollback also failed: {'; '.join(rollback_errors)}"
            ) from error
        raise
    else:
        for backup in backups.values():
            try:
                _remove_build_path(backup)
            except OSError as error:
                print(
                    f"vitte build: published outputs, but could not remove backup {backup}: {error}",
                    file=sys.stderr,
                )
    finally:
        try:
            _unlock_build_output(lock_file)
        except OSError as error:
            print(f"vitte build: could not release output lock: {error}", file=sys.stderr)


def _resolve_project_test_driver(driver: str, invocation_directory: Path) -> str:
    path = Path(driver)
    if path.is_absolute():
        return str(path)
    if path.parent != Path(".") or driver.startswith("."):
        return str((invocation_directory / path).resolve())
    return driver


def command_project_test(driver: str, raw_args: list[str]) -> int:
    driver = _resolve_project_test_driver(driver, Path.cwd())
    parser = argparse.ArgumentParser(prog="vitte test", add_help=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--discover", action="store_true", help="discover executable .vit files directly inside test/ or tests/ directories")
    mode.add_argument("--run", action="append", metavar="TEST_ID", help="run a discovered test; may be repeated")
    parser.add_argument("--format", choices=("json", "text"), default="text")
    parser.add_argument("--project-root", type=Path, default=Path.cwd())
    parser.add_argument("--timeout", type=float, default=_project_test_timeout_default())
    args = parser.parse_args(raw_args)
    try:
        root = args.project_root.resolve(strict=True)
        if not root.is_dir():
            raise NotADirectoryError(f"not a directory: {root}")
    except (OSError, RuntimeError) as error:
        root = args.project_root.absolute()
        message = f"Could not access project root {root}: {error}"
        if args.format == "json":
            if args.discover:
                payload = {
                    "schema": "vitte.test-discovery",
                    "schemaVersion": 1,
                    "complete": False,
                    "root": root.as_uri(),
                    "tests": [],
                    "error": message,
                }
            else:
                payload = {
                    "schema": "vitte.test-results",
                    "schemaVersion": 1,
                    "root": root.as_uri(),
                    "results": [
                        _error_test_result(test_id, root, message)
                        for test_id in args.run or []
                    ],
                }
            print(json.dumps(payload, ensure_ascii=False))
        else:
            print(f"vitte test: {message}", file=sys.stderr)
        return 2
    descriptors, complete = discover_project_tests(root)

    if args.discover:
        payload: dict[str, object] = {
            "schema": "vitte.test-discovery",
            "schemaVersion": 1,
            "complete": complete,
            "root": root.as_uri(),
            "tests": descriptors,
        }
        if not complete:
            payload["error"] = "Test discovery did not finish within its safe traversal limits."
        if args.format == "json":
            print(json.dumps(payload, ensure_ascii=False))
        else:
            for item in descriptors:
                location = item["location"]
                assert isinstance(location, dict)
                print(f"{item['id']}  {location['uri']}:{int(location['line']) + 1}")
            print(f"Discovered {len(descriptors)} test(s)." if complete else "Test discovery is incomplete.")
        return 0 if complete else 2

    if not complete:
        results = [
            _error_test_result(
                test_id, root,
                "Test discovery was incomplete; no tests were run.",
            )
            for test_id in (args.run or [])
        ]
        payload = {
            "schema": "vitte.test-results",
            "schemaVersion": 1,
            "root": root.as_uri(),
            "results": results,
        }
        if args.format == "json":
            print(json.dumps(payload, ensure_ascii=False))
        else:
            print("Test discovery was incomplete; no tests were run.", file=sys.stderr)
        return 2

    if not math.isfinite(args.timeout) or args.timeout <= 0 or args.timeout > 3_600:
        parser.error("--timeout must be greater than 0 and no more than 3600 seconds")
    selected_ids = args.run or []
    by_id = {str(item["id"]): item for item in descriptors}
    results: list[dict[str, object]] = []
    for test_id in selected_ids:
        item = by_id.get(test_id)
        if item is None:
            results.append(_error_test_result(
                test_id, root,
                "The test ID was not present in the complete discovery snapshot.",
            ))
            continue
        source = Path(url2pathname(urlsplit(str(item["uri"])).path))
        cwd, environment = _project_test_context(root, source)
        started = datetime.now(timezone.utc).isoformat(timespec="milliseconds")
        began = time.monotonic()
        test_directory: tempfile.TemporaryDirectory | None = None
        try:
            entry = item.get("entry")
            command = [driver, "run"]
            if isinstance(entry, str) and entry:
                if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", entry):
                    raise ValueError(f"Invalid Vitte test entry name: {entry}")
                test_directory = tempfile.TemporaryDirectory(prefix="vitte-test-entry-")
                launcher = Path(test_directory.name) / "test-main.c"
                launcher.write_text(
                    f"extern void {entry}(void);\n"
                    f"int main(void) {{ {entry}(); return 0; }}\n",
                    encoding="utf-8",
                )
                command.extend(("--main-symbol", entry))
                command.extend(("--link-file", str(launcher)))
            command.append(str(source))
            process = subprocess.Popen(
                # shell=False is intentional: the configured driver, command,
                # and source path remain separate argv entries.
                command,
                cwd=cwd,
                env=environment,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                shell=False,
                start_new_session=(os.name != "nt"),
                creationflags=(getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0) if os.name == "nt" else 0),
            )
            output_buffer = bytearray()
            capture_lock = threading.Lock()
            capture_closed = False
            captured_bytes = 0
            capture_truncated = False
            capture_error: str | None = None

            def drain(stream: object) -> None:
                nonlocal captured_bytes, capture_truncated, capture_error
                read = getattr(stream, "read")
                while True:
                    try:
                        chunk = read(8_192)
                    except (OSError, ValueError) as error:
                        with capture_lock:
                            capture_error = f"{type(error).__name__}: {error}"
                        return
                    if not chunk:
                        break
                    with capture_lock:
                        if capture_closed:
                            return
                        remaining = max(0, 64 * 1024 - captured_bytes)
                        accepted = chunk[:remaining]
                        output_buffer.extend(accepted)
                        captured_bytes += len(accepted)
                        if len(accepted) < len(chunk):
                            capture_truncated = True

            readers = [threading.Thread(target=drain, args=(process.stdout,), daemon=True)]
            for reader in readers:
                reader.start()
            timed_out = False
            try:
                exit_code = process.wait(timeout=args.timeout)
            except (subprocess.TimeoutExpired, KeyboardInterrupt) as error:
                timed_out = True
                _terminate_test_process_tree(process)
                exit_code = process.wait()
                if isinstance(error, KeyboardInterrupt):
                    raise
            for reader in readers:
                reader.join(timeout=2)
            if any(reader.is_alive() for reader in readers):
                _terminate_test_process_tree(process)
                for reader in readers:
                    reader.join(timeout=2)
            with capture_lock:
                if any(reader.is_alive() for reader in readers):
                    capture_truncated = True
                capture_failed = capture_error is not None
                capture_closed = True
                output_bytes = bytes(output_buffer)
            output = _test_output(
                output_bytes.decode("utf-8", errors="replace"),
                capture_truncated or capture_failed,
            )
            if timed_out:
                state = "errored"
                exit_code = None
                message = f"Test exceeded the {args.timeout:g} second timeout."
            elif capture_failed:
                state = "errored"
                exit_code = None
                message = f"Could not capture complete test output: {capture_error}"
            else:
                state = "passed" if exit_code == 0 else "failed"
                message = "" if state == "passed" else f"Test process exited with status {exit_code}."
        except _TestProcessTerminationError as error:
            state = "errored"
            exit_code = None
            message = f"Could not terminate the Vitte test process: {error}"
            output = {"text": "", "truncated": False}
        except OSError as error:
            state = "errored"
            exit_code = None
            message = f"Could not start the Vitte CLI: {error}"
            output = {"text": "", "truncated": False}
        except ValueError as error:
            state = "errored"
            exit_code = None
            message = str(error)
            output = {"text": "", "truncated": False}
        finally:
            if test_directory is not None:
                test_directory.cleanup()
        results.append({
            "id": test_id,
            "name": item["name"],
            "uri": item["uri"],
            "location": item["location"],
            "state": state,
            "startedAt": started,
            "durationMs": round((time.monotonic() - began) * 1000),
            "exitCode": exit_code,
            "message": message,
            "output": output,
        })

    payload = {
        "schema": "vitte.test-results",
        "schemaVersion": 1,
        "root": root.as_uri(),
        "results": results,
    }
    if args.format == "json":
        print(json.dumps(payload, ensure_ascii=False))
    else:
        for result in results:
            print(f"{str(result['state']).upper()} {result['id']} ({result.get('durationMs', 0)} ms)")
            output = result.get("output")
            if isinstance(output, dict) and output.get("text"):
                print(str(output["text"]))
    return 0 if all(item.get("state") == "passed" for item in results) else 1


def command_bench(args: argparse.Namespace) -> int:
    bench_args = list(args.bench_args)
    if bench_args and bench_args[0] == "compiler":
        industrial = len(bench_args) > 1 and bench_args[1] == "industrial"
        benchmark = args.root / (
            "benchmarks/compiler/industrial.py" if industrial
            else "benchmarks/compiler/measure.py"
        )
        if not benchmark.is_file():
            print("vitte bench compiler: compiler benchmarks are available from a source checkout", file=sys.stderr)
            return 2
        remaining = bench_args[2:] if industrial else bench_args[1:]
        command = [sys.executable, str(benchmark), "--root", str(args.root), *remaining]
        return subprocess.run(command, cwd=args.root, check=False).returncode
    if bench_args and bench_args[0] == "io":
        bench_args.pop(0)
    if bench_args:
        print("usage: vitte bench [io] | vitte bench compiler [--source FILE] [--iterations N] [--json FILE] | vitte bench compiler industrial [--iterations N] [--json FILE]", file=sys.stderr)
        return 2
    benchmark = args.root / "tests/io/benchmark.sh"
    if not benchmark.is_file():
        print("vitte bench: benchmark source is not installed; run this command from a source checkout", file=sys.stderr)
        return 2
    env = dict(os.environ, CC=os.environ.get("VITTE_CC", os.environ.get("CC", "cc")))
    return subprocess.run(["sh", str(benchmark)], cwd=args.root, env=env, check=False).returncode


def command_fmt(args: argparse.Namespace) -> int:
    candidates = [os.environ.get("VITTE_FMT", ""), str(args.root / ".bin/vitte-fmt")]
    formatter = next((candidate for candidate in candidates if candidate and Path(candidate).is_file() and os.access(candidate, os.X_OK)), None)
    formatter = formatter or shutil.which("vitte-fmt")
    if not formatter:
        print("vitte fmt: vitte-fmt is not installed; build it with make or install Vitte again", file=sys.stderr)
        return 2
    return subprocess.run([formatter, *args.fmt_args], cwd=args.root, check=False).returncode


def command_clean(root: Path, dry_run: bool, release_only: bool = False) -> int:
    manifest = root / ".vitte/artifacts.json"
    if not manifest.is_file():
        print("No Vitte build artifacts are registered for this project.")
        return 0
    if manifest.is_symlink() or manifest.parent.is_symlink():
        print("vitte clean: refusing a symlinked artifact manifest or directory", file=sys.stderr)
        return 1
    try:
        records = json.loads(manifest.read_text(encoding="utf-8"))
        if records.get("schemaVersion") != 1 or not isinstance(records.get("files"), list):
            raise ValueError("unsupported artifact manifest schema")
    except (OSError, ValueError, TypeError, AttributeError) as error:
        print(f"vitte clean: refusing invalid artifact manifest: {error}", file=sys.stderr)
        return 1
    root_real = root.resolve()
    safe_files = []
    remaining_files = []
    for value in records["files"]:
        if not isinstance(value, str):
            print("vitte clean: refusing non-string artifact path", file=sys.stderr)
            return 1
        relative = Path(value)
        if relative.is_absolute() or ".." in relative.parts or relative.parts[:1] == (".vitte",):
            print(f"vitte clean: refusing unsafe artifact path: {value}", file=sys.stderr)
            return 1
        if relative.parts[:1] != ("build",):
            print(f"vitte clean: refusing unowned path outside build/: {value}", file=sys.stderr)
            return 1
        candidate = root / relative
        try:
            parent_real = candidate.parent.resolve(strict=True)
            parent_real.relative_to(root_real)
        except (OSError, ValueError):
            print(f"vitte clean: refusing path outside the project or missing parent: {value}", file=sys.stderr)
            return 1
        if candidate.is_symlink() or (candidate.exists() and not candidate.is_file()):
            print(f"vitte clean: refusing symlink or non-file artifact: {value}", file=sys.stderr)
            return 1
        if release_only and "release" not in relative.parts:
            remaining_files.append(value)
            continue
        safe_files.append(candidate)
    for candidate in safe_files:
        print(f"{'Would remove' if dry_run else 'Removing'} {candidate}")
        if not dry_run and candidate.exists():
            candidate.unlink()
    if not dry_run:
        if release_only and remaining_files:
            payload = json.dumps({"schemaVersion": 1, "files": remaining_files}, indent=2) + "\n"
            with tempfile.NamedTemporaryFile("w", encoding="utf-8", dir=manifest.parent, delete=False) as stream:
                stream.write(payload)
                temporary = Path(stream.name)
            temporary.replace(manifest)
        else:
            manifest.unlink()
            try:
                manifest.parent.rmdir()
            except OSError:
                pass
    return 0


def record_artifact(root: Path, output: Path) -> int:
    manifest_file = root / "vitte.toml"
    if not manifest_file.is_file():
        return 0
    root_real = root.resolve()
    try:
        output_real = output.absolute().resolve(strict=True)
        relative = output_real.relative_to(root_real)
        if not output_real.is_file() or output.is_symlink() or relative.parts[:1] == (".vitte",):
            return 0
    except (OSError, ValueError):
        return 0
    manifest = root / ".vitte/artifacts.json"
    if manifest.parent.is_symlink() or manifest.is_symlink():
        print("vitte: refusing symlinked artifact manifest storage", file=sys.stderr)
        return 1
    manifest.parent.mkdir(parents=True, exist_ok=True)
    files = []
    if manifest.exists():
        try:
            parsed = json.loads(manifest.read_text(encoding="utf-8"))
            if parsed.get("schemaVersion") == 1 and isinstance(parsed.get("files"), list):
                files = [item for item in parsed["files"] if isinstance(item, str)]
        except (OSError, ValueError, TypeError, AttributeError):
            return 1
    value = relative.as_posix()
    if relative.parts[:1] != ("build",):
        return 0
    current = root_real
    for component in relative.parts[:-1]:
        current = current / component
        if current.is_symlink():
            return 0
    if value not in files:
        files.append(value)
    payload = json.dumps({"schemaVersion": 1, "files": files}, indent=2) + "\n"
    with tempfile.NamedTemporaryFile("w", encoding="utf-8", dir=manifest.parent, delete=False) as stream:
        stream.write(payload)
        temporary = Path(stream.name)
    temporary.replace(manifest)
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("help", "init", "new", "manifest", "check-all", "test", "bench", "fmt", "clean", "record-artifact", "publish-build", "info", "env", "target", "doctor", "completion", "packages"))
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--driver", default=shutil.which("vitte") or "vitte")
    parser.add_argument("--compiler", default=os.environ.get("VITTEC"))
    parser.add_argument("--kind", choices=("bin", "lib"), default="bin")
    parser.add_argument("--name")
    parser.add_argument("--path", type=Path, default=None)
    parser.add_argument("--create-root", action="store_true")
    parser.add_argument("--format", choices=("text", "json"), default="text")
    parser.add_argument("--section", choices=("compiler", "runtime", "packages", "backend"))
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--release", action="store_true")
    parser.add_argument("--installed", action="store_true")
    parser.add_argument("--shell")
    parser.add_argument("--target-action", choices=("host", "list", "info"))
    parser.add_argument("--target-name")
    parser.add_argument("--requested-env")
    parser.add_argument("--output")
    parser.add_argument("--staged-output")
    parser.add_argument("--staged-map")
    parser.add_argument("--staged-debug-bundle")
    parser.add_argument("--test-args", nargs=argparse.REMAINDER, default=[])
    parser.add_argument("--bench-args", nargs=argparse.REMAINDER, default=[])
    parser.add_argument("--fmt-args", nargs=argparse.REMAINDER, default=[])
    parser.add_argument("--paths", nargs=argparse.REMAINDER, default=[])
    args = parser.parse_args()
    root = args.root.expanduser().resolve()

    if args.command == "help":
        return command_help()
    if args.command == "packages":
        from vitte_packages import main as package_main
        return package_main(root, args.paths)
    if args.command in {"new", "init"}:
        if not args.name or not safe_project_name(args.name):
            print("vitte: project name must match [A-Za-z0-9][A-Za-z0-9_-]{0,62}", file=sys.stderr)
            return 2
        if args.path is None:
            print("vitte: missing project path", file=sys.stderr)
            return 2
        return create_project(args.path, args.name, args.kind, args.create_root, vitte_version(root))
    if args.command == "manifest":
        section, key = args.paths[:2] if len(args.paths) >= 2 else ("build", "entry")
        try:
            value = manifest_value(root / "vitte.toml", section, key)
        except (OSError, UnicodeError, ValueError) as error:
            print(f"vitte.toml: {error}", file=sys.stderr)
            return 7
        if value is None:
            return 1
        print(value)
        return 0
    if args.command == "check-all":
        return run_check_all(args)
    if args.command == "test":
        args.root = root
        args.test_args = args.test_args or args.paths
        args.paths = []
        return command_test(args)
    if args.command == "bench":
        args.root = root
        args.bench_args = args.bench_args or args.paths
        return command_bench(args)
    if args.command == "fmt":
        args.root = root
        args.fmt_args = args.fmt_args or args.paths
        return command_fmt(args)
    if args.command == "clean":
        return command_clean(root, args.dry_run, args.release)
    if args.command == "record-artifact":
        if not args.output:
            return 2
        return record_artifact(root, Path(args.output))
    if args.command == "publish-build":
        if not args.output or not args.staged_output:
            print("vitte build: output and staged output paths are required", file=sys.stderr)
            return 2
        try:
            publish_build_artifacts(
                Path(args.output),
                Path(args.staged_output),
                Path(args.staged_map) if args.staged_map else None,
                Path(args.staged_debug_bundle) if args.staged_debug_bundle else None,
            )
        except (OSError, RuntimeError) as error:
            print(f"vitte build: unable to publish output and source map: {error}", file=sys.stderr)
            return 1
        return 0
    if args.command == "info":
        return print_info(root, args.format, args.section)
    if args.command == "env":
        return print_env(root, args.format, args.requested_env)
    if args.command == "target":
        return print_targets(root, args.target_action or "list", args.target_name, args.format, args.installed)
    if args.command == "doctor":
        return command_doctor(root, args.driver, args.format, args.verbose)
    if args.command == "completion":
        return command_completion(args.shell or "")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
