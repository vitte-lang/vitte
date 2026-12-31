#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Exercise the end-to-end Clang/LLD LTO and instrumentation PGO path."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import tempfile
import time


def command_output(arguments: list[str], *, env: dict[str, str] | None = None) -> str:
    result = subprocess.run(arguments, text=True, capture_output=True, env=env)
    if result.returncode:
        raise RuntimeError(
            f"command failed ({result.returncode}): {' '.join(arguments)}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return result.stdout


def find_tool(explicit: str | None, bindir: Path, name: str, major: str) -> str:
    candidates = [explicit] if explicit else []
    candidates += [str(bindir / f"{name}-{major}"), str(bindir / name)]
    from_path = shutil.which(name)
    if from_path:
        candidates.append(from_path)
    for candidate in candidates:
        if not candidate:
            continue
        resolved = shutil.which(candidate)
        if resolved:
            return resolved
        if Path(candidate).is_file() and os.access(candidate, os.X_OK):
            return candidate
    raise RuntimeError(
        f"cannot find {name} for LLVM {major}; set {name.upper().replace('-', '_')}"
    )


def run_checked(arguments: list[str], *, env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(arguments, text=True, capture_output=True, env=env)
    if result.returncode:
        raise RuntimeError(
            f"command failed ({result.returncode}): {' '.join(arguments)}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return result


def expect_rejection(arguments: list[str], diagnostic: str) -> None:
    result = subprocess.run(arguments, text=True, capture_output=True)
    message = result.stdout + result.stderr
    if result.returncode == 0 or diagnostic not in message:
        raise RuntimeError(
            f"expected rejection containing {diagnostic!r}: {' '.join(arguments)}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--llvm-config", required=True)
    parser.add_argument("--compiler", required=True)
    args = parser.parse_args()

    llvm_version = command_output([args.llvm_config, "--version"]).strip()
    match = re.match(r"(\d+)", llvm_version)
    if not match:
        raise RuntimeError(f"cannot parse llvm-config version: {llvm_version}")
    major = match.group(1)
    bindir = Path(command_output([args.llvm_config, "--bindir"]).strip())
    clang = find_tool(os.environ.get("VITTE_LTO_CLANG"), bindir, "clang", major)
    profdata = find_tool(os.environ.get("LLVM_PROFDATA"), bindir, "llvm-profdata", major)

    source = Path(__file__).with_name("llvm-lto-workload.vit").resolve()
    expected_output = "24995000\n"
    compiler = str(Path(args.compiler).resolve())
    samples: dict[str, list[float]] = {"off": [], "full": [], "thin": []}
    sizes: dict[str, int] = {}
    pgo_build_times: dict[str, float] = {}
    pgo_sizes: dict[str, int] = {}

    with tempfile.TemporaryDirectory(prefix="vitte-lto-check-") as temporary:
        root = Path(temporary)
        cache = root / "thin-cache"
        cache.mkdir()
        linker_option = f"--linker={clang}"

        expect_rejection(
            [compiler, "build", str(source), "--emit=obj", "--lto=thin"],
            "requires --emit=exe or --emit=sharedlib",
        )
        expect_rejection(
            [compiler, "build", str(source), "--emit=exe", "--lto=off",
             "--profile-generate"],
            "PGO cannot be combined with --lto=off",
        )
        expect_rejection(
            [compiler, "build", str(source), "--emit=exe", "--profile-use",
             str(root / "missing.profdata")],
            "cannot read PGO profile",
        )

        def build_and_run(mode: str, iteration: int) -> Path:
            executable = root / f"{mode}-{iteration}"
            command = [compiler, "build", str(source), "--emit=exe", "-O2", linker_option]
            if mode == "off":
                command.append("--lto=off")
            elif mode == "full":
                command.append("--lto=full")
            else:
                command += ["--lto=thin", f"--thinlto-cache-dir={cache}"]
            command += ["-o", str(executable)]
            start = time.perf_counter()
            run_checked(command)
            elapsed = time.perf_counter() - start
            output = run_checked([str(executable)]).stdout
            if output != expected_output:
                raise RuntimeError(f"{mode} output differs: {output!r}")
            samples[mode].append(elapsed)
            sizes[mode] = executable.stat().st_size
            return executable

        for mode in ("off", "full", "thin"):
            for iteration in range(5):
                build_and_run(mode, iteration)

        cache_files = [path for path in cache.rglob("*") if path.is_file()]
        if not cache_files:
            raise RuntimeError("ThinLTO did not leave files in its requested cache")

        missing_cache = subprocess.run(
            [compiler, "build", str(source), "--emit=exe", "--lto=thin",
             f"--thinlto-cache-dir={root / 'missing-cache'}", linker_option,
             "-o", str(root / "missing-cache-output")],
            text=True,
            capture_output=True,
        )
        if missing_cache.returncode == 0 or "ThinLTO cache directory does not exist" not in missing_cache.stderr:
            raise RuntimeError("a missing ThinLTO cache directory was not rejected clearly")

        instrumented = root / "profile-generate"
        start = time.perf_counter()
        run_checked([
            compiler, "build", str(source), "--emit=exe", "-O2", linker_option,
            "--profile-generate", "-o", str(instrumented),
        ])
        pgo_build_times["generate"] = time.perf_counter() - start
        pgo_sizes["generate"] = instrumented.stat().st_size
        profile_env = os.environ.copy()
        profile_env["LLVM_PROFILE_FILE"] = str(root / "run-%p.profraw")
        output = run_checked([str(instrumented)], env=profile_env).stdout
        if output != expected_output:
            raise RuntimeError(f"instrumented executable output differs: {output!r}")
        raw_profiles = sorted(root.glob("run-*.profraw"))
        if not raw_profiles:
            raise RuntimeError("instrumented executable did not write a raw profile")
        profile = root / "merged.profdata"
        run_checked([profdata, "merge", "-o", str(profile), *map(str, raw_profiles)])
        summary = run_checked([profdata, "show", str(profile)]).stdout
        if not summary.strip():
            raise RuntimeError("llvm-profdata produced an empty profile summary")

        profile_use = root / "profile-use"
        start = time.perf_counter()
        run_checked([
            compiler, "build", str(source), "--emit=exe", "-O2", linker_option,
            f"--profile-use={profile}", "-o", str(profile_use),
        ])
        pgo_build_times["use"] = time.perf_counter() - start
        pgo_sizes["use"] = profile_use.stat().st_size
        output = run_checked([str(profile_use)]).stdout
        if output != expected_output:
            raise RuntimeError(f"profile-use executable output differs: {output!r}")

        invalid_profile = root / "invalid.profdata"
        invalid_profile.write_text("not an LLVM profile\n", encoding="utf-8")
        protected_output = root / "preserved-output"
        protected_output.write_text("keep this file\n", encoding="utf-8")
        rejected = subprocess.run([
            compiler, "build", str(source), "--emit=exe", "-O2", linker_option,
            f"--profile-use={invalid_profile}", "-o", str(protected_output),
        ], text=True, capture_output=True)
        if rejected.returncode == 0:
            raise RuntimeError("an invalid PGO profile was accepted")
        if not rejected.stderr.strip():
            raise RuntimeError("invalid PGO profile failed without a linker diagnostic")
        if protected_output.read_text(encoding="utf-8") != "keep this file\n":
            raise RuntimeError("failed profile-use linking replaced the existing output")

    print(f"llvm-lto-check: LLVM {llvm_version}; clang={clang}; llvm-profdata={profdata}")
    for mode in ("off", "full", "thin"):
        median = statistics.median(samples[mode])
        if mode == "thin":
            warm = statistics.median(samples[mode][1:])
            print(
                f"llvm-lto-check: thin cold={samples[mode][0]:.3f}s, "
                f"warm median={warm:.3f}s (4 runs), executable={sizes[mode]} bytes"
            )
        else:
            print(
                f"llvm-lto-check: {mode:>4} build+link median={median:.3f}s "
                f"(5 runs), executable={sizes[mode]} bytes"
            )
    print(
        f"llvm-lto-check: PGO generate build={pgo_build_times['generate']:.3f}s "
        f"({pgo_sizes['generate']} bytes); profile-use build="
        f"{pgo_build_times['use']:.3f}s ({pgo_sizes['use']} bytes)"
    )
    print("llvm-lto-check: Full LTO, ThinLTO/cache, PGO generate/merge/use, and invalid-profile rejection passed")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError) as error:
        print(f"llvm-lto-check: {error}", file=__import__("sys").stderr)
        raise SystemExit(1)
