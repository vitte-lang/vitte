#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Exercise native C/Vitte calls and static/shared linking on the host."""

from __future__ import annotations

import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile


def run(command: list[str], *, cwd: Path, env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(command, cwd=cwd, env=env, text=True, capture_output=True, check=False)
    if result.returncode:
        raise RuntimeError(
            f"command failed ({result.returncode}): {' '.join(command)}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return result


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: run.py VITTE_DRIVER CC", file=sys.stderr)
        return 2
    driver = str(Path(sys.argv[1]).resolve())
    cc = shutil.which(sys.argv[2]) or sys.argv[2]
    root = Path(__file__).resolve().parents[2]
    os.environ["VITTE_ROOT"] = str(root)
    host = platform.system()
    with tempfile.TemporaryDirectory(prefix="vitte-ffi-") as temporary:
        work = Path(temporary)
        native_dir = work / "native lib"
        native_dir.mkdir()
        native_c = native_dir / "host.c"
        native_c.write_text(
            "#include <stdbool.h>\n#include <stdint.h>\n"
            "int32_t host_sum(int32_t a, int32_t b) { return a + b; }\n"
            "int32_t *host_pointer_identity(int32_t *value) { return value; }\n"
            "double host_scale(double value) { return value * 2.0; }\n"
            "bool host_truth(int32_t value) { return value == 42; }\n"
            "void host_unit(void) {}\n",
            encoding="utf-8",
        )
        extra_c = native_dir / "extra.c"
        extra_c.write_text(
            "#include <stdint.h>\nint32_t host_twice(int32_t value) { return value * 2; }\n",
            encoding="utf-8",
        )
        obj = native_dir / "host.o"
        extra_obj = native_dir / "extra.o"
        archive = native_dir / "libhostsum.a"
        run([cc, "-c", str(native_c), "-o", str(obj)], cwd=work)
        run([cc, "-c", str(extra_c), "-o", str(extra_obj)], cwd=work)
        run([os.environ.get("AR", "ar"), "rcs", str(archive), str(obj), str(extra_obj)], cwd=work)

        vitte_app = work / "call_c.vit"
        vitte_app.write_text(
            "extern proc host_sum(left: i32, right: i32) -> i32\n"
            "extern proc host_twice(value: i32) -> i32\n\n"
            "extern proc host_scale(value: f64) -> f64\n"
            "extern proc host_truth(value: i32) -> Bool\n"
            "extern proc host_unit()\n\n"
            "proc main()\n"
            "    host_unit()\n"
            "    if host_sum(19, 23) == 42 and host_twice(21) == 42 and host_scale(2.5) == 5.0 and host_truth(42)\n"
            "        println(\"vitte-to-c-ok\")\n"
            "    else\n"
            "        println(\"vitte-to-c-failed\")\n",
            encoding="utf-8",
        )
        app = work / "call-c"
        run(
            [driver, "build", "-o", str(app), "--link-file", str(obj), "--link-file", str(extra_obj), str(vitte_app)],
            cwd=root,
        )
        output = run([str(app)], cwd=work).stdout
        if output != "vitte-to-c-ok\n":
            raise RuntimeError(f"Vitte-to-C object-link output mismatch: {output!r}")

        pointer_app_source = work / "pointer-roundtrip.vit"
        pointer_app_source.write_text(
            "extern proc host_pointer_identity(value: *i32) -> *i32\n\n"
            "proc main()\n"
            "    mut value: i32 = 41\n"
            "    const pointer = host_pointer_identity(&mut value)\n"
            "    *pointer = *pointer + 1\n"
            "    if *pointer == 42 and value == 42\n"
            "        println(\"pointer-abi-ok\")\n"
            "    else\n"
            "        println(\"pointer-abi-failed\")\n",
            encoding="utf-8",
        )
        pointer_app = work / "pointer-roundtrip"
        run([driver, "build", "-o", str(pointer_app), "--link-file",
             str(obj), str(pointer_app_source)], cwd=root)
        pointer_output = run([str(pointer_app)], cwd=work).stdout
        if pointer_output != "pointer-abi-ok\n":
            raise RuntimeError(f"Vitte/C pointer ABI result mismatch: {pointer_output!r}")

        archive_app = work / "call-c-archive"
        run(
            [driver, "build", "-o", str(archive_app), "-L", str(native_dir), "-l", "hostsum", str(vitte_app)],
            cwd=root,
        )
        if run([str(archive_app)], cwd=work).stdout != "vitte-to-c-ok\n":
            raise RuntimeError("Vitte-to-C static library result mismatch")

        shared_suffix = ".dylib" if host == "Darwin" else ".so"
        shared_flag = "-dynamiclib" if host == "Darwin" else "-shared"
        shared_c = native_dir / f"libhostdyn{shared_suffix}"
        run([cc, "-fPIC", shared_flag, str(native_c), str(extra_c), "-o", str(shared_c)], cwd=work)
        shared_app = work / "call-c-shared"
        run(
            [driver, "build", "-o", str(shared_app), "-L", str(native_dir), "-l", "hostdyn", str(vitte_app)],
            cwd=root,
        )
        library_env = os.environ.copy()
        loader_variable = "DYLD_LIBRARY_PATH" if host == "Darwin" else "LD_LIBRARY_PATH"
        library_env[loader_variable] = str(native_dir)
        if run([str(shared_app)], cwd=work, env=library_env).stdout != "vitte-to-c-ok\n":
            raise RuntimeError("Vitte-to-C shared library result mismatch")

        for source_name, host_name, expected in (
            ("native_extern.vit", "native_host.c", "extern-unit\ninterop-ok\n"),
            ("native_struct.vit", "native_struct_host.c", "struct-interop-ok\n"),
        ):
            executable = work / source_name.removesuffix(".vit")
            run(
                [driver, "build", "-o", str(executable), "--link-file",
                 str(root / "tests/vitte" / host_name), str(root / "tests/vitte" / source_name)],
                cwd=root,
            )
            actual = run([str(executable)], cwd=work).stdout
            if actual != expected:
                raise RuntimeError(f"existing ABI fixture {source_name} output mismatch: {actual!r}")

        exported = work / "exported.vit"
        exported.write_text(
            "struct FfiPoint\n"
            "    x: i32\n"
            "    y: i32\n\n"
            "proc vitte_point_sum(point: FfiPoint) -> i32\n"
            "    return 42\n\n"
            "proc vitte_add(left: i32, right: i32) -> i32\n"
            "    return left + right\n\n"
            "proc vitte_increment(value: *i32) -> i32\n"
            "    *value = *value + 1\n"
            "    return *value\n\n"
            "proc vitte_scale(value: f64) -> f64\n"
            "    return value * 2.0\n\n"
            "proc vitte_unit()\n"
            "    return\n",
            encoding="utf-8",
        )
        harness = work / "host.c"
        harness.write_text(
            "#include <stddef.h>\n#include <stdint.h>\n#include <stdio.h>\n"
            "struct FfiPoint { int32_t x; int32_t y; };\n"
            "_Static_assert(sizeof(struct FfiPoint) == 8, \"FfiPoint size\");\n"
            "_Static_assert(_Alignof(struct FfiPoint) == 4, \"FfiPoint alignment\");\n"
            "_Static_assert(offsetof(struct FfiPoint, y) == 4, \"FfiPoint offset\");\n"
            "int32_t vitte_point_sum(struct FfiPoint);\n"
            "int32_t vitte_add(int32_t, int32_t);\n"
            "int32_t vitte_increment(int32_t *);\n"
            "double vitte_scale(double);\nvoid vitte_unit(void);\n"
            "int main(void) { int32_t n = 41; "
            "struct FfiPoint p = {20, 22}; "
            "if (vitte_point_sum(p) != 42 || vitte_add(19, 23) != 42 || "
            "vitte_increment(&n) != 42 || n != 42 || "
            "vitte_scale(2.5) != 5.0) return 1; vitte_unit(); "
            "puts(\"c-to-vitte-ok\"); return 0; }\n",
            encoding="utf-8",
        )

        static_lib = work / "libvitteffi.a"
        run(
            [driver, "build", "--static-lib", "--export", "vitte_point_sum",
             "--export", "vitte_add", "--export", "vitte_increment",
             "--export", "vitte_scale", "--export", "vitte_unit",
             "-o", str(static_lib), str(exported)],
            cwd=root,
        )
        static_host = work / "host-static"
        run([cc, str(harness), str(static_lib), "-lm", "-o", str(static_host)], cwd=work)
        if run([str(static_host)], cwd=work).stdout != "c-to-vitte-ok\n":
            raise RuntimeError("C-to-Vitte static-library result mismatch")

        shared_lib = work / f"libvitteffi{shared_suffix}"
        run(
            [driver, "build", "--shared-lib", "--export", "vitte_point_sum",
             "--export", "vitte_add", "--export", "vitte_increment",
             "--export", "vitte_scale", "--export", "vitte_unit",
             "-o", str(shared_lib), str(exported)],
            cwd=root,
        )
        shared_host = work / "host-shared"
        run(
            [cc, str(harness), f"-L{work}", "-lvitteffi", f"-Wl,-rpath,{work}", "-o", str(shared_host)],
            cwd=work,
        )
        if run([str(shared_host)], cwd=work).stdout != "c-to-vitte-ok\n":
            raise RuntimeError("C-to-Vitte shared-library result mismatch")

        # A missing export is expected to fail with a useful compiler diagnostic.
        failed = subprocess.run(
            [driver, "build", "--static-lib", "--export", "not_a_vitte_proc", "-o",
             str(work / "missing.a"), str(exported)],
            cwd=root, text=True, capture_output=True, check=False,
        )
        if failed.returncode == 0 or "no Vitte procedure named" not in failed.stderr:
            raise RuntimeError(f"missing export was not diagnosed: {failed.stderr}")

    print("FFI ABI checks passed: Vitte↔C scalars, Bool, f64, void, pointers, simple struct arguments, object/static/shared linking")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError) as error:
        print(f"ffi test failed: {error}", file=sys.stderr)
        raise SystemExit(1)
