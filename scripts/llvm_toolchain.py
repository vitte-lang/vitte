#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Select and validate a local LLVM C API toolchain without downloading it."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile


REQUIRED_COMPONENTS = {
    "analysis", "bitwriter", "core", "mc", "native", "nativecodegen",
    "passes", "target", "targetparser"
}
OPTIONAL_COMPONENTS = {
    "host_jit": "orcjit",
    "bitcode_reader": "bitreader",
    "module_linker": "linker",
    "object_inspection": "object",
}
LLVM_C_BASE_HEADERS = (
    "llvm-c/Core.h",
    "llvm-c/Analysis.h",
    "llvm-c/Target.h",
    "llvm-c/TargetMachine.h",
    "llvm-c/BitWriter.h",
    "llvm-c/DebugInfo.h",
    "llvm-c/Transforms/PassBuilder.h",
    "llvm-c/Error.h",
)
LLVM_C_OPTIONAL_HEADERS = {
    "bitcode_reader": ("llvm-c/BitReader.h",),
    "module_linker": ("llvm-c/Linker.h",),
    "object_inspection": ("llvm-c/Object.h",),
}
LLVM_C_JIT_HEADERS = ("llvm-c/Orc.h", "llvm-c/LLJIT.h")
LLVM_CXX_REQUIRED_HEADERS = (
    "llvm/MC/MCSubtargetInfo.h",
    "llvm/MC/TargetRegistry.h",
    "llvm/TargetParser/Triple.h",
)

LLVM_C_API_PROBE = r'''#include <llvm-c/Core.h>
#include <llvm-c/Analysis.h>
#include <llvm-c/Target.h>
#include <llvm-c/TargetMachine.h>
#include <llvm-c/BitWriter.h>
#include <llvm-c/DebugInfo.h>
#include <llvm-c/Transforms/PassBuilder.h>
#include <llvm-c/Error.h>
#if defined(VITTE_PROBE_LLVM_BITREADER)
#include <llvm-c/BitReader.h>
#endif
#if defined(VITTE_PROBE_LLVM_LINKER)
#include <llvm-c/Linker.h>
#endif
#if defined(VITTE_PROBE_LLVM_OBJECT)
#include <llvm-c/Object.h>
#endif
#if defined(VITTE_PROBE_LLVM_ORC)
#include <llvm-c/Orc.h>
#include <llvm-c/LLJIT.h>
#endif

void vitte_llvm_c_api_probe(void) {
  unsigned major = 0, minor = 0, patch = 0;
  LLVMGetVersion(&major, &minor, &patch);
  LLVMContextRef context = LLVMContextCreate();
  LLVMModuleRef module = LLVMModuleCreateWithNameInContext("probe", context);
  char *message = 0;
  (void)LLVMVerifyModule(module, LLVMReturnStatusAction, &message);
  if (message) LLVMDisposeMessage(message);
  LLVMSetIsNewDbgInfoFormat(module, 1);
  LLVMDIBuilderRef debug_builder = LLVMCreateDIBuilder(module);
  if (debug_builder) LLVMDisposeDIBuilder(debug_builder);

  (void)LLVMInitializeNativeTarget();
  (void)LLVMInitializeNativeAsmPrinter();
  LLVMTargetMachineOptionsRef machine_options = LLVMCreateTargetMachineOptions();
  LLVMTargetMachineOptionsSetCPU(machine_options, "");
  LLVMTargetMachineOptionsSetFeatures(machine_options, "");
  LLVMTargetMachineOptionsSetABI(machine_options, "");
  LLVMTargetMachineOptionsSetCodeGenOptLevel(machine_options, LLVMCodeGenLevelNone);
  LLVMTargetMachineOptionsSetRelocMode(machine_options, LLVMRelocDefault);
  LLVMTargetMachineOptionsSetCodeModel(machine_options, LLVMCodeModelDefault);
  LLVMTargetRef target = 0;
  (void)LLVMGetTargetFromTriple("unknown-unknown-unknown", &target, &message);
  LLVMTargetMachineRef machine = LLVMCreateTargetMachineWithOptions(
      target, "unknown-unknown-unknown", machine_options);
  LLVMMemoryBufferRef object_buffer = 0;
  (void)LLVMTargetMachineEmitToMemoryBuffer(
      machine, module, LLVMObjectFile, &message, &object_buffer);
  LLVMDisposeTargetMachineOptions(machine_options);
  if (machine) LLVMDisposeTargetMachine(machine);

  LLVMMemoryBufferRef buffer = LLVMWriteBitcodeToMemoryBuffer(module);
#if defined(VITTE_PROBE_LLVM_BITREADER)
  LLVMModuleRef parsed = 0;
  (void)LLVMParseBitcodeInContext2(context, buffer, &parsed);
#endif
#if defined(VITTE_PROBE_LLVM_LINKER)
  LLVMModuleRef link_input = LLVMModuleCreateWithNameInContext("link", context);
  (void)LLVMLinkModules2(module, link_input);
#endif
#if defined(VITTE_PROBE_LLVM_OBJECT)
  LLVMBinaryRef binary = LLVMCreateBinary(buffer, context, &message);
  if (binary) LLVMDisposeBinary(binary);
  if (message) LLVMDisposeMessage(message);
#endif

  LLVMPassBuilderOptionsRef pass_options = LLVMCreatePassBuilderOptions();
  LLVMErrorRef error = LLVMRunPasses(module, "default<O0>", 0, pass_options);
  if (error) LLVMConsumeError(error);
  LLVMDisposePassBuilderOptions(pass_options);

#if defined(VITTE_PROBE_LLVM_ORC)
  LLVMOrcThreadSafeContextRef safe_context =
      LLVMOrcCreateNewThreadSafeContextFromLLVMContext(context);
  LLVMOrcThreadSafeModuleRef safe_module =
      LLVMOrcCreateNewThreadSafeModule(module, safe_context);
  if (safe_module) LLVMOrcDisposeThreadSafeModule(safe_module);
  if (safe_context) LLVMOrcDisposeThreadSafeContext(safe_context);
  LLVMOrcLLJITRef jit = 0;
  error = LLVMOrcCreateLLJIT(&jit, 0);
  if (error) LLVMConsumeError(error);
#endif
}
'''


def _configs_from_bindir(bindir: Path) -> list[Path]:
    candidates = [bindir / "llvm-config", bindir / "llvm-config.exe"]
    candidates.extend(bindir.glob("llvm-config-[0-9]*"))
    return [
        candidate for candidate in candidates
        if candidate.is_file() and os.access(candidate, os.X_OK)
    ]


def _configs_from_prefix(prefix: Path) -> list[Path]:
    return _configs_from_bindir(prefix / "bin")


def _default_prefixes() -> set[Path]:
    prefixes = {
        Path("/opt/homebrew/opt/llvm"),
        Path("/usr/local/opt/llvm"),
        Path("C:/Program Files/LLVM"),
    }
    for pattern in ("/usr/lib/llvm-*", "/usr/local/lib/llvm*"):
        prefixes.update(Path("/").glob(pattern.lstrip("/")))
    homebrew = shutil.which("brew")
    if homebrew:
        result = subprocess.run(
            [homebrew, "--prefix", "llvm"], check=False,
            capture_output=True, text=True,
        )
        if result.returncode == 0 and result.stdout.strip():
            prefixes.add(Path(result.stdout.strip()))
    return prefixes


def _prefix_from_llvm_dir(value: str) -> Path | None:
    directory = Path(value).expanduser().resolve()
    if not (directory / "LLVMConfig.cmake").is_file():
        return None
    # LLVM_DIR normally names <prefix>/lib/cmake/llvm.
    for parent in directory.parents:
        candidates = _configs_from_prefix(parent)
        if candidates:
            return max(
                candidates,
                key=lambda item: _version_tuple(_run(str(item), "--version")),
            )
    return None


def select_llvm_config(
    explicit: str | None, llvm_dir: str | None, cmake_prefix_path: str | None,
    exact_version: str | None,
) -> str | None:
    def require_exact(candidate: str) -> str:
        if exact_version and _version_tuple(_run(candidate, "--version")) != _version_tuple(exact_version):
            raise ValueError(
                f"selected LLVM {_run(candidate, '--version')} does not match requested "
                f"LLVM version {exact_version}"
            )
        return candidate

    requested = explicit or os.environ.get("LLVM_CONFIG")
    if requested:
        resolved = shutil.which(requested) if not os.path.sep in requested else requested
        if resolved and Path(resolved).is_file() and os.access(resolved, os.X_OK):
            return require_exact(str(Path(resolved).resolve()))
        raise ValueError(f"LLVM_CONFIG does not name an executable: {requested}")

    requested_llvm_dir = llvm_dir or os.environ.get("LLVM_DIR")
    if requested_llvm_dir:
        resolved = _prefix_from_llvm_dir(requested_llvm_dir)
        if resolved is not None:
            return require_exact(str(resolved.resolve()))
        raise ValueError(
            f"LLVM_DIR has no adjacent llvm-config executable: {requested_llvm_dir}; "
            "use CMake for this LLVM package"
        )

    prefixes = cmake_prefix_path or os.environ.get("CMAKE_PREFIX_PATH", "")
    prefixes = prefixes.replace(";", os.pathsep)
    candidates: set[str] = set()
    for prefix_text in prefixes.split(os.pathsep):
        if not prefix_text:
            continue
        candidates.update(str(path.resolve()) for path in
            _configs_from_prefix(Path(prefix_text).expanduser()))
    for prefix in _default_prefixes():
        candidates.update(str(path.resolve()) for path in _configs_from_prefix(prefix))

    for path_entry in os.environ.get("PATH", "").split(os.pathsep):
        if path_entry:
            candidates.update(
                str(path.resolve()) for path in _configs_from_bindir(Path(path_entry))
            )
    resolved = shutil.which("llvm-config")
    if resolved:
        candidates.add(str(Path(resolved).resolve()))
    if not candidates:
        return None
    if exact_version:
        candidates = {
            candidate for candidate in candidates
            if _version_tuple(_run(candidate, "--version")) == _version_tuple(exact_version)
        }
        if not candidates:
            raise ValueError(f"no local llvm-config matches requested LLVM version {exact_version}")
    return max(candidates, key=lambda candidate: _version_tuple(_run(candidate, "--version")))


def _run(config: str, *args: str) -> str:
    result = subprocess.run(
        [config, *args], check=False, capture_output=True, text=True
    )
    if result.returncode:
        detail = result.stderr.strip() or result.stdout.strip()
        raise ValueError(f"{Path(config).name} {' '.join(args)} failed: {detail}")
    return result.stdout.strip()


def _compiler_arguments(value: str) -> list[str]:
    # Preserve an executable path with spaces; otherwise allow wrapper/compiler
    # arguments such as "ccache clang --target=...".
    executable = Path(value).expanduser()
    if executable.is_file():
        return [str(executable)]
    return shlex.split(value)


def _version_tuple(value: str) -> tuple[int, int, int]:
    match = re.match(r"^(\d+)\.(\d+)(?:\.(\d+))?", value)
    if not match:
        raise ValueError(f"cannot parse LLVM version: {value}")
    return tuple(int(part or 0) for part in match.groups())  # type: ignore[return-value]


def _probe_c_api(
    config: str, jit_enabled: bool, optional_components: dict[str, bool]
) -> dict[str, object]:
    include_dir = Path(_run(config, "--includedir"))
    required_headers = list(LLVM_C_BASE_HEADERS)
    required_headers.extend(LLVM_CXX_REQUIRED_HEADERS)
    enabled_optional_headers: list[str] = []
    for capability, headers in LLVM_C_OPTIONAL_HEADERS.items():
        if optional_components.get(capability, False):
            enabled_optional_headers.extend(headers)
    if jit_enabled:
        required_headers.extend(LLVM_C_JIT_HEADERS)
    required_headers.extend(enabled_optional_headers)
    missing_headers = [
        header for header in required_headers if not (include_dir / header).is_file()
    ]
    if missing_headers:
        raise ValueError(
            "LLVM installation is missing required LLVM headers: "
            + ", ".join(missing_headers)
        )

    configured_compiler = os.environ.get("CC", "").strip()
    compiler = _compiler_arguments(configured_compiler) if configured_compiler else []
    if not compiler:
        for candidate in ("clang", "cc", "gcc"):
            resolved = shutil.which(candidate)
            if resolved:
                compiler = [resolved]
                break
    if not compiler:
        raise ValueError(
            "cannot probe LLVM C API declarations: no C compiler found (set CC)"
        )

    compiler_name = Path(compiler[0]).name.lower()
    with tempfile.TemporaryDirectory(prefix="vitte-llvm-api-") as temporary:
        source = Path(temporary) / "llvm_api_probe.c"
        source.write_text(LLVM_C_API_PROBE, encoding="utf-8")
        if compiler_name in {"cl", "cl.exe", "clang-cl", "clang-cl.exe"}:
            command = [
                *compiler, "/nologo", "/Zs", "/TC", f"/I{include_dir}", str(source)
            ]
        else:
            command = [
                *compiler, "-std=c11", "-Werror", "-fsyntax-only",
                "-I", str(include_dir), str(source),
            ]
        defines = []
        if jit_enabled:
            defines.append("VITTE_PROBE_LLVM_ORC")
        optional_probe_defines = {
            "bitcode_reader": "VITTE_PROBE_LLVM_BITREADER",
            "module_linker": "VITTE_PROBE_LLVM_LINKER",
            "object_inspection": "VITTE_PROBE_LLVM_OBJECT",
        }
        defines.extend(
            define for capability, define in optional_probe_defines.items()
            if optional_components.get(capability, False)
        )
        for define in defines:
            if compiler_name in {"cl", "cl.exe", "clang-cl", "clang-cl.exe"}:
                command.insert(-1, f"/D{define}")
            else:
                command.insert(-1, f"-D{define}")
        result = subprocess.run(command, check=False, capture_output=True, text=True)
        if result.returncode:
            detail = result.stderr.strip() or result.stdout.strip()
            raise ValueError(
                "LLVM C API compile probe failed; the selected headers do not "
                f"provide the required declarations: {detail}"
            )
    return {
        "required_headers": required_headers,
        "optional_headers_checked": enabled_optional_headers
        + (list(LLVM_C_JIT_HEADERS) if jit_enabled else []),
        "compile_probe": "passed",
        "compiler": compiler[0],
    }


def _native_target(host_triple: str) -> str | None:
    arch = host_triple.split("-", 1)[0].lower()
    if arch in {"aarch64", "arm64"}:
        return "aarch64"
    if arch in {"x86_64", "amd64", "i386", "i486", "i586", "i686"}:
        return "x86"
    if arch.startswith("arm"):
        return "arm"
    if arch.startswith("riscv32") or arch.startswith("riscv64"):
        return "riscv"
    if arch.startswith("ppc") or arch.startswith("powerpc"):
        return "powerpc"
    if arch.startswith("wasm"):
        return "webassembly"
    return None


def inspect_toolchain(
    config: str, minimum: str, link_mode: str, exact_version: str | None,
    jit_mode: str,
) -> dict[str, object]:
    if link_mode not in {"shared", "static"}:
        raise ValueError("LLVM_LINK_MODE must be 'shared' or 'static'")
    if jit_mode not in {"auto", "on", "off"}:
        raise ValueError("LLVM_JIT must be 'auto', 'on', or 'off'")
    if not Path(config).is_file() or not os.access(config, os.X_OK):
        resolved = shutil.which(config)
        if resolved is None:
            raise ValueError(f"llvm-config was not found or is not executable: {config}")
        config = resolved

    version = _run(config, "--version")
    if _version_tuple(version) < _version_tuple(minimum):
        raise ValueError(
            f"LLVM {version} is older than the configured minimum {minimum}; "
            "set LLVM_CONFIG or LLVM_DIR to a compatible installation"
        )
    if exact_version and _version_tuple(version) != _version_tuple(exact_version):
        raise ValueError(f"LLVM {version} does not match requested LLVM version {exact_version}")

    components = set(_run(config, "--components").split())
    missing = sorted(REQUIRED_COMPONENTS - components)
    if missing:
        raise ValueError("LLVM installation lacks required components: " + ", ".join(missing))
    jit_enabled = "orcjit" in components and jit_mode != "off"
    if jit_mode == "on" and "orcjit" not in components:
        raise ValueError("LLVM_JIT=on requires the LLVM ORC JIT component")
    optional_components = {
        capability: component in components
        for capability, component in OPTIONAL_COMPONENTS.items()
    }
    api_probe = _probe_c_api(config, jit_enabled, optional_components)

    host_triple = _run(config, "--host-target")
    targets = _run(config, "--targets-built").split()
    expected_target = _native_target(host_triple)
    normalized_targets = {target.lower() for target in targets}
    if expected_target and expected_target not in normalized_targets:
        raise ValueError(
            f"LLVM {version} does not include its host target {expected_target} "
            f"(host triple {host_triple}; built targets: {', '.join(targets)})"
        )

    link_flag = "--link-static" if link_mode == "static" else "--link-shared"
    libraries = _run(
        config, link_flag, "--ldflags", "--system-libs", "--libs", *sorted(REQUIRED_COMPONENTS)
    )
    if not libraries:
        raise ValueError(f"LLVM {version} returned no linker flags for {link_mode} mode")
    return {
        "llvm_config": str(Path(config).resolve()),
        "version": version,
        "minimum_version": minimum,
        "requested_version": exact_version,
        "host_triple": host_triple,
        "built_targets": targets,
        "required_components": sorted(REQUIRED_COMPONENTS),
        "optional_components": optional_components,
        "jit_enabled": jit_enabled,
        "jit_mode": jit_mode,
        "llvm_c_api": api_probe,
        "link_mode": link_mode,
        "link_flags": libraries,
    }


def system_link_directories(config: str, link_mode: str) -> list[str]:
    link_flag = "--link-static" if link_mode == "static" else "--link-shared"
    directories: set[str] = set()
    for argument in shlex.split(_run(config, link_flag, "--system-libs")):
        if argument.startswith("-L") and len(argument) > 2:
            directories.add(argument[2:])
        elif os.path.isabs(argument) and Path(argument).is_file():
            directories.add(str(Path(argument).parent))
    return [f"-L{directory}" for directory in sorted(directories)]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--select", action="store_true", help="print the best local llvm-config path")
    parser.add_argument("--llvm-config", help="select one exact llvm-config executable")
    parser.add_argument("--llvm-dir", help="select a CMake LLVM package directory")
    parser.add_argument("--cmake-prefix-path", help="semicolon- or path-separated LLVM prefixes")
    parser.add_argument("--minimum", default="23.1.8", help="minimum LLVM version (default: 23.1.8)")
    parser.add_argument("--llvm-version", help="select or require one exact LLVM version")
    parser.add_argument("--link-mode", default="shared", choices=("shared", "static"))
    parser.add_argument("--jit", default="auto", choices=("auto", "on", "off"),
        help="enable, disable, or auto-detect the optional ORC LLJIT component")
    parser.add_argument("--system-link-dirs", action="store_true", help="print search paths required by LLVM system libraries")
    args = parser.parse_args()
    try:
        selected = select_llvm_config(
            args.llvm_config, args.llvm_dir, args.cmake_prefix_path, args.llvm_version
        )
        if args.select:
            if selected is None:
                print("llvm-config", end="")
            else:
                print(selected, end="")
            return 0
        if selected is None:
            raise ValueError(
                "no llvm-config was found; set LLVM_CONFIG, LLVM_DIR, "
                "or CMAKE_PREFIX_PATH to select a local LLVM installation"
            )
        if args.system_link_dirs:
            print(" ".join(system_link_directories(selected, args.link_mode)), end="")
            return 0
        print(json.dumps(inspect_toolchain(
            selected, args.minimum, args.link_mode, args.llvm_version, args.jit
        ), indent=2))
        return 0
    except ValueError as error:
        print(f"LLVM configuration error: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
