#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Black-box regression tests for the native Vitte formatter."""

from __future__ import annotations

import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def run(binary: str, *args: str, input_text: bytes | None = None, cwd: Path | None = None) -> subprocess.CompletedProcess[bytes]:
    return subprocess.run([binary, *args], input=input_text, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, cwd=cwd, check=False)


def require(condition: bool, message: str, result: subprocess.CompletedProcess[bytes] | None = None) -> None:
    if condition:
        return
    details = ""
    if result is not None:
        details = f"\nexit={result.returncode}\nstdout={result.stdout!r}\nstderr={result.stderr!r}"
    raise SystemExit(message + details)


def main() -> int:
    binary = str(Path(sys.argv[1]).resolve())
    driver = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None
    repository = Path(__file__).resolve().parents[2]
    with tempfile.TemporaryDirectory(prefix="vitte-formatter-") as temporary:
        root = Path(temporary)
        sample = root / "sample.vit"
        source = (
            b"#import<io>\n"
            b"# copyright  keep spacing\n"
            b"proc main()\n"
            b"  const text=\"  # unchanged\"\n"
            b"  const unicode=\"\xe2\x98\x83\"\n"
            b"  const hex=0x2a\n"
            b"  mut amount:i32=1+2*3\n"
            b"  mut pointer:*i32=&mut amount\n"
            b"  *pointer=amount\n"
            b"  const grid:i32[2][2]=[[1,2],[3,4]]\n"
            b"  # body comment unchanged\n"
            b"  if amount>0\n"
            b"      println(text) # inline  comment preserved\n"
        )
        expected = (
            b"#import <io>\n"
            b"# copyright  keep spacing\n"
            b"proc main()\n"
            b"    const text = \"  # unchanged\"\n"
            b"    const unicode = \"\xe2\x98\x83\"\n"
            b"    const hex = 0x2a\n"
            b"    mut amount: i32 = 1 + 2 * 3\n"
            b"    mut pointer: *i32 = &mut amount\n"
            b"    *pointer = amount\n"
            b"    const grid: i32[2][2] = [[1, 2], [3, 4]]\n"
            b"    # body comment unchanged\n"
            b"    if amount > 0\n"
            b"        println(text)  # inline  comment preserved\n"
        )
        sample.write_bytes(source)

        result = run(binary, "--stdout", str(sample))
        require(result.returncode == 0 and result.stdout == expected, "formatting snapshot mismatch", result)

        generic = root / "generic.vitl"
        generic.write_bytes(
            b"struct Box<T>\n"
            b"  value:T\n"
            b"\n"
            b"proc accept_box(box:Box<i32>)\n"
            b"  return\n"
        )
        generic_expected = (
            b"struct Box<T>\n"
            b"    value: T\n"
            b"\n"
            b"proc accept_box(box: Box<i32>)\n"
            b"    return\n"
        )
        result = run(binary, "--stdout", str(generic))
        require(result.returncode == 0 and result.stdout == generic_expected,
                "generic declaration or type formatting failed", result)

        control_flow_expected = (
            b"# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0\n"
            b"# VITTEFOUNDATION PUBLIC LICENSE\n"
            b"# Version 1.0 \xe2\x80\x94 2026\n"
            b"# Copyright (C) 2026 VitteFoundation\n"
            b"# https://vitte-lang.org/\n"
            b"\n"
            b"proc add(left: i32, right: i32) -> i32\n"
            b"    return left + right\n"
            b"\n"
            b"proc loop_sum() -> i32\n"
            b"    mut total: i32 = 0\n"
            b"    for i in 0 .. 5\n"
            b"        total += i\n"
            b"    while total > 10\n"
            b"        total -= 1\n"
            b"    return total\n"
            b"\n"
            b"proc main()\n"
            b"    mut value: i32 = add(19, 23)\n"
            b"    if value == 42\n"
            b"        return\n"
            b"    else\n"
            b"        return\n"
        )
        result = run(binary, "--stdout", str(repository / "tests/vitte/basic.vit"))
        require(result.returncode == 0 and result.stdout == control_flow_expected,
                "procedures or control-flow formatting failed", result)

        # Deterministic grammar-aware fuzz smoke: vary whitespace and legal
        # indentation while keeping the significant token stream fixed.
        rng = random.Random(0x56495454)
        canonical_lines = [
            "proc main()",
            "mut amount: i32 = 10 + 20 * 3",
            "const flag = amount > 0 and amount < 100",
            "if flag",
            "println(amount)",
        ]
        for iteration in range(64):
            width = rng.choice((2, 3, 4, 8))
            fuzz_lines = []
            for depth, line in enumerate(canonical_lines):
                line = re.sub(
                    r"\s*(->|==|!=|<=|>=|\+=|-=|\*=|/=|=|\+|-|\*|/|<|>|:|,)\s*",
                    lambda match: match.group(1), line,
                )
                fuzz_lines.append(" " * (width * (2 if depth == 4 else 1) if depth else 0) + line)
            fuzz_source = ("\n".join(fuzz_lines) + ("" if iteration % 2 else "\n")).encode()
            formatted = run(binary, "--stdin", input_text=fuzz_source)
            require(formatted.returncode == 0, f"fuzz input {iteration} was rejected", formatted)
            repeated = run(binary, "--stdin", input_text=formatted.stdout)
            require(repeated.returncode == 0 and repeated.stdout == formatted.stdout,
                    f"fuzz input {iteration} was not idempotent", repeated)
            require(formatted.stdout == (
                "\n".join([
                    canonical_lines[0],
                    "    " + canonical_lines[1],
                    "    " + canonical_lines[2],
                    "    " + canonical_lines[3],
                    "        " + canonical_lines[4],
                ]) + "\n"
            ).encode(), f"fuzz input {iteration} changed the expected layout", formatted)

        if driver and driver.is_file():
            runtime_source = (
                b"extern proc putchar(value:i32)->i32\n"
                b"\n"
                b"proc main()\n"
                b"    const status=putchar(65+7)\n"
            )
            before_dir, after_dir = root / "before", root / "after"
            before_dir.mkdir()
            after_dir.mkdir()
            before_source = before_dir / "program.vit"
            after_source = after_dir / "program.vit"
            before_source.write_bytes(runtime_source)
            result = run(binary, "--stdout", str(before_source))
            require(result.returncode == 0, "semantic fixture could not be formatted", result)
            after_source.write_bytes(result.stdout)
            executions = []
            environment = {
                **os.environ,
                "VITTE_ROOT": str(repository),
                "VITTE_PATH": os.pathsep.join((
                    str(repository / "tests/vitte/modules"),
                    str(repository / "package"),
                )),
            }
            for label, source_path in (("before", before_source), ("after", after_source)):
                executable = root / f"semantic-{label}"
                built = subprocess.run(
                    [str(driver), "build", "-o", str(executable), str(source_path)],
                    cwd=repository, env=environment,
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False,
                )
                require(built.returncode == 0, f"semantic fixture failed to compile ({label})", built)
                executions.append(subprocess.run(
                    [str(executable)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False,
                ))
            require(
                (executions[0].returncode, executions[0].stdout, executions[0].stderr)
                == (executions[1].returncode, executions[1].stdout, executions[1].stderr)
                and executions[0].stdout == b"H",
                "runtime behavior changed after formatting",
                executions[1],
            )

        require(run(binary, "--diff", str(sample)).returncode == 0, "--diff failed")
        result = run(binary, "--diff", str(sample))
        require(b"--- " in result.stdout and b"+++ " in result.stdout and b"@@ " in result.stdout,
                "--diff did not emit unified diff headers", result)
        require(sample.read_bytes() == source, "--diff modified its input")

        result = run(binary, "--check", str(sample))
        require(result.returncode == 1 and str(sample).encode() in result.stdout,
                "--check did not report unformatted input", result)
        result = run(binary, str(sample))
        require(result.returncode == 0 and sample.read_bytes() == expected,
                "in-place formatting failed", result)
        result = run(binary, "--stdout", str(sample))
        require(result.returncode == 0 and result.stdout == expected,
                "--stdout did not emit an already-formatted file", result)
        result = run(binary, "--check", str(sample))
        require(result.returncode == 0, "formatted source is not idempotent", result)

        result = run(binary, "--stdin", input_text=source)
        require(result.returncode == 0 and result.stdout == expected and not result.stderr,
                "stdin formatting mixed output or changed source", result)

        bad = root / "bad.vit"
        invalid = b"proc main()\n    const value =\n"
        bad.write_bytes(invalid)
        result = run(binary, str(bad))
        require(result.returncode == 3 and b"syntax error" in result.stderr,
                "invalid syntax did not return the documented syntax status", result)
        require(bad.read_bytes() == invalid, "invalid source was modified")
        bad.unlink()

        crlf = root / "windows-lines.vit"
        crlf.write_bytes(b"proc main()\r\n  const value=42\r\n")
        result = run(binary, "--stdout", str(crlf))
        require(result.returncode == 0 and result.stdout == b"proc main()\r\n    const value = 42\r\n",
                "CRLF preservation failed", result)

        cr_only = root / "classic-lines.vit"
        cr_only.write_bytes(b"proc main()\r  const value=42\r")
        result = run(binary, "--stdout", str(cr_only))
        require(result.returncode == 0 and result.stdout == b"proc main()\r    const value = 42\r",
                "CR-only line ending preservation failed", result)

        tabbed = root / "tabs.vit"
        tabbed.write_bytes(b"proc main()\n\tconst value=42\n")
        result = run(binary, "--stdout", str(tabbed))
        require(result.returncode == 0 and result.stdout == b"proc main()\n    const value = 42\n",
                "tab indentation was not normalized to four spaces", result)

        bom = root / "bom.vit"
        bom.write_bytes(b"\xef\xbb\xbfproc main()\n  const value=42")
        result = run(binary, "--stdout", str(bom))
        require(result.returncode == 0 and result.stdout == b"\xef\xbb\xbfproc main()\n    const value = 42\n",
                "UTF-8 BOM or final newline handling failed", result)

        invalid_utf8 = root / "invalid-utf8.vit"
        invalid_utf8.write_bytes(b'proc main()\n    const text = "\xff"\n')
        result = run(binary, "--stdout", str(invalid_utf8))
        require(result.returncode == 3 and b"invalid UTF-8" in result.stderr,
                "invalid UTF-8 was not rejected cleanly", result)
        require(invalid_utf8.read_bytes() == b'proc main()\n    const text = "\xff"\n',
                "invalid UTF-8 source was modified")
        invalid_utf8.unlink()

        custom = root / "with spaces"
        custom.mkdir()
        permission_file = custom / "permission.vit"
        permission_file.write_bytes(b"proc main()\n  const value=42\n")
        permission_file.chmod(0o640)
        result = run(binary, str(permission_file))
        require(result.returncode == 0 and permission_file.stat().st_mode & 0o777 == 0o640,
                "atomic write did not preserve file permissions", result)

        excluded = root / ".cache"
        excluded.mkdir()
        (excluded / "invalid.vit").write_bytes(invalid)
        result = run(binary, "--all", str(root))
        require(result.returncode == 0, "recursive mode did not exclude generated caches", result)

        help_result = run(binary, "--help")
        require(help_result.returncode == 0 and b"--check" in help_result.stdout,
                "formatter help is missing", help_result)
    print("Native formatter tests passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
