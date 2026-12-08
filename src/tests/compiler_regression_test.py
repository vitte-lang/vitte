#!/usr/bin/env python3
"""Check compiler diagnostics, generated C17, and runtime regressions."""

from __future__ import annotations

import json
import os
from pathlib import Path
import shlex
import signal
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
TESTS = ROOT / "src/tests"

# The nested match fixture protects a native C17 lowering regression. The
# remaining acceptance fixtures exercise features shared by both compilers.
NATIVE_ONLY_FIXTURES = ("nested_match_codegen_regression.vit",)
SHARED_FIXTURES = (
    "generic_pick_runtime.vit",
    "generic_pick_multi_parameter_runtime.vit",
    "generic_trait_method_dispatch_runtime.vit",
    "generic_impl_trait_method_runtime.vit",
    "nullable_coalesce_runtime.vit",
    "optional_reference_runtime.vit",
    "range_for_runtime.vit",
    "defer_runtime.vit",
    "aggregate_runtime.vit",
)

INTEGER_TRAPS = (
    ("signed addition overflow", "i64", "left + right", "9223372036854775807, 1"),
    ("signed multiplication overflow", "i64", "left * right", "4611686018427387904, 2"),
    ("unsigned subtraction underflow", "u64", "left - right", "0, 1"),
    ("division by zero", "i64", "left / right", "42, 0"),
    ("signed division overflow", "i64", "left / right", "-9223372036854775807 - 1, -1"),
    ("signed shift overflow", "i64", "left << right", "1, 63"),
    ("invalid shift count", "i64", "left >> right", "1, 64"),
)


def run(
    command: list[str], environment: dict[str, str], expected_status: int | tuple[int, ...] = 0
) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(
        command,
        capture_output=True,
        text=True,
        check=False,
        env=environment,
        timeout=120,
    )
    allowed_statuses = (expected_status,) if isinstance(expected_status, int) else expected_status
    if result.returncode not in allowed_statuses:
        raise AssertionError(
            f"expected exit {expected_status}, got {result.returncode}: {shlex.join(command)}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return result


def verify_fixture(
    compiler: Path,
    source: Path,
    c_compiler: list[str],
    c_flags: list[str],
    environment: dict[str, str],
    expected_status: int | tuple[int, ...] = 0,
    compile_flags: tuple[str, ...] = (),
) -> None:
    if not source.is_file():
        raise AssertionError(f"valid-program regression fixture is missing: {source}")

    with tempfile.TemporaryDirectory(
        prefix=f"vitte-regression-{compiler.name}-"
    ) as directory:
        work = Path(directory)
        generated_c = work / "regression.c"
        executable = work / ("regression.exe" if os.name == "nt" else "regression")

        run(
            [str(compiler), "check", str(source), "--quiet", "--no-color"],
            environment,
        )
        run(
            [
                str(compiler),
                "compile",
                str(source),
                "--emit-c",
                "--quiet",
                "--no-color",
                *compile_flags,
                "-o",
                str(generated_c),
            ],
            environment,
        )
        if not generated_c.is_file() or generated_c.stat().st_size == 0:
            raise AssertionError(
                f"{compiler.name} emitted no C17 source for {source.name}"
            )

        run(
            c_compiler
            + c_flags
            + (["-pedantic-errors"] if source.name == "optional_reference_runtime.vit" else [])
            + ["-std=c17", str(generated_c), "-o", str(executable)],
            environment,
        )
        run([str(executable)], environment, expected_status)


def verify_readonly_reference(compiler: Path, environment: dict[str, str]) -> None:
    with tempfile.TemporaryDirectory(prefix="vitte-readonly-reference-") as directory:
        generated_c = Path(directory) / "readonly.c"
        result = run(
            [str(compiler), "compile", str(TESTS / "optional_reference_readonly.vit"),
             "--emit-c", "--quiet", "--no-color", "--diagnostic=json", "-o", str(generated_c)],
            environment,
            expected_status=1,
        )
        diagnostics = json.loads(result.stderr or result.stdout)["diagnostics"]
        if not any(item["code"] == "E0513" for item in diagnostics) or generated_c.exists():
            raise AssertionError(f"{compiler.name} did not reject a write through a read-only reference: {result.stderr}")


def verify_lexer_parity(native: Path, bootstrap: Path) -> None:
    environment = os.environ.copy()

    def tokens(result: subprocess.CompletedProcess[str]) -> list[list[str]]:
        return [line.split() for line in result.stdout.splitlines()]

    with tempfile.TemporaryDirectory(prefix="vitte-lexer-regression-") as directory:
        source = Path(directory) / "lexer.vit"
        expected = [line.split() for line in (
            "0 identifier [26, 28) 1:27",
            "1 integer_literal [30, 32) 2:1",
            "2 ..= [32, 35) 2:3",
            "3 integer_literal [35, 37) 2:6",
            "4 ?? [38, 40) 2:9",
            "5 string_literal [41, 49) 2:12",
            "6 eof [49, 49) 2:20",
        )]
        for compiler in (native, bootstrap):
            # This token stream is intentionally not a valid translation unit.
            source.write_bytes(
                b'\xef\xbb\xbf\t /* ok /* inner */ */ \xce\xbb\r\n42..=43 ?? "\\u00e9"'
            )
            lex = [str(compiler), "lex", str(source), "--no-color"]
            compile_source = [str(compiler), "compile", str(source), "--no-color"]
            assert tokens(run(lex, environment)) == expected, compiler
            assert tokens(run(compile_source + ["--stop-after-lexer", "--emit-tokens"], environment)) == expected, compiler
            assert not run(compile_source + ["--stop-after-lexer"], environment).stdout, compiler
            assert tokens(run(compile_source + ["--emit-tokens"], environment, 1)) == expected, compiler

            source.write_bytes(b"use intentionally_missing::module;")
            assert tokens(run(compile_source + ["--stop-after-lexer", "--emit-tokens"], environment)) == tokens(run(lex, environment)), compiler

            source.write_bytes(b'/* \xf0\x9f\x98\x80 */ "\\uD7FF\\uE000" \'\\U0010FFFF\'')
            assert [row[1] for row in tokens(run(lex, environment))] == [
                "string_literal", "character_literal", "eof"
            ], compiler

            source.write_bytes(b"identifier\n" * 12000)
            rows = tokens(run(lex, environment))
            assert len(rows) == 12001 and rows[6000] == [
                "6000", "identifier", "[66000,", "66010)", "6001:1"
            ] and rows[-1] == ["12000", "eof", "[132000,", "132000)", "12001:1"], compiler

            for content, expected_diagnostics in (
                (b'// \xff\n/* /* \xc0\xaf */ */ good',
                 [("E0006", 3, 4)] if compiler == bootstrap else
                 [("E0108", 3, 4), ("E0108", 11, 12), ("E0108", 12, 13)]),
                (b'"\\uD800" \'\\U00110000\' "\\UFFFFFFFF"', [
                    ("E0103", 1, 7), ("E0103", 10, 20), ("E0103", 23, 33),
                ]),
                (b'"\\x1\'" \'\\u12"\' 1__2', [
                    ("E0103", 1, 5), ("E0103", 8, 13), ("E0112", 15, 19),
                ]),
                (b'"\\x\xc3\xa9" 1__2', [("E0103", 1, 5), ("E0112", 7, 11)]),
            ):
                source.write_bytes(content)
                result = run(lex + ["--diagnostic=json"], environment, 1)
                assert not result.stdout, (compiler, content, result.stdout)
                diagnostics = json.loads(result.stderr)["diagnostics"]
                position_key = "position" if compiler == bootstrap else "location"
                actual = [
                    (item["code"], item[position_key]["start_byte"], item[position_key]["end_byte"])
                    for item in diagnostics if item["severity"] == "error"
                ]
                assert actual == expected_diagnostics, (compiler, content, actual, diagnostics)

            source.write_bytes(b"// \xf0\x9f\nnext")
            terminal = run(lex, environment, 1)
            assert terminal.stderr.startswith("error[E0"), (compiler, terminal.stderr)
            sarif = run(lex + ["--diagnostic=sarif"], environment, 1)
            assert json.loads(sarif.stderr)["runs"][0]["results"], (compiler, sarif.stderr)
            lsp = run(lex + ["--diagnostic=lsp"], environment, 1)
            assert isinstance(json.loads(lsp.stderr), list), (compiler, lsp.stderr)

            program = (
                b"proc main() -> int { /* \xce\xbb /* nested */ */ "
                b"let count = 0x2_A + 0B1_01 + 0o0_7 + 0_9; "
                b"let score = 0x1.4p+0_3 + 1.2_5e+0_1; "
                b"if count == 63 and score == 22.5 { return 0; } return 1; }\r\n"
            )
            for prefix in (b"", b"proc read_reference(value: &i64) -> i64 { return *value; }\n"):
                source.write_bytes(prefix + program)
                run([str(compiler), "run", str(source), "--quiet", "--no-color"], environment)
    print("  passed: lexer tokens, lexical diagnostics, and execution on both frontends")


def verify_integer_runtime(
    compiler: Path, c_compiler: list[str], c_flags: list[str], environment: dict[str, str]
) -> None:
    with tempfile.TemporaryDirectory(prefix="vitte-integer-regression-") as directory:
        work = Path(directory)
        abort_status = (3, 0xC0000409, -1073740791) if os.name == "nt" else -signal.SIGABRT
        for use_ast in (False, True):
            # A reference parameter selects the native AST compatibility backend.
            marker = "proc read_reference(value: &i64) -> i64 { return *value; }\n" if use_ast else ""
            mode = "ast" if use_ast else "default"
            source = work / f"integer_runtime_{mode}.vit"
            source.write_text(
                marker + (TESTS / "checked_integer_runtime.vit").read_text(encoding="utf-8"),
                encoding="utf-8",
            )
            verify_fixture(compiler, source, c_compiler, c_flags, environment)
            for label, type_name, operation, arguments in INTEGER_TRAPS:
                source.write_text(
                    marker
                    + f"proc calculate(left: {type_name}, right: {type_name}) -> {type_name} "
                    + f"{{ return {operation}; }}\n"
                    + f"proc main() -> i64 {{ let _ = calculate({arguments}); return 0; }}\n",
                    encoding="utf-8",
                )
                try:
                    verify_fixture(compiler, source, c_compiler, c_flags, environment, abort_status)
                except AssertionError as error:
                    raise AssertionError(f"{compiler.name} {mode}: {label}\n{error}") from error

            source.write_text(
                marker + "proc narrow(value: f64) -> i8 { return value as i8; }\n"
                "proc main() -> i64 { let _ = narrow(128.0); return 0; }\n",
                encoding="utf-8",
            )
            verify_fixture(compiler, source, c_compiler, c_flags, environment, abort_status)

            source.write_text(
                marker + "proc shift(value: i32, count: u64) -> i32 { return value >> count; }\n"
                "proc main() -> i64 { let _ = shift(1, 4294967297); return 0; }\n",
                encoding="utf-8",
            )
            verify_fixture(compiler, source, c_compiler, c_flags, environment, abort_status)

            source.write_text(
                marker + "proc increment(value: i64) -> i64 {\n"
                "    let mut result = value; set result += 1; return result;\n"
                "}\n"
                "proc main() -> i64 { let _ = increment(9223372036854775807); return 0; }\n",
                encoding="utf-8",
            )
            verify_fixture(compiler, source, c_compiler, c_flags, environment, abort_status)

            source.write_text(
                marker + "proc add(left: i64, right: i64) -> i64 { return left + right; }\n"
                "proc main() -> i64 {\n"
                "    if add(9223372036854775807, 1) == (-9223372036854775807 - 1) { return 0; }\n"
                "    return 1;\n"
                "}\n",
                encoding="utf-8",
            )
            verify_fixture(
                compiler, source, c_compiler, c_flags, environment,
                compile_flags=("--no-overflow-checks",),
            )

        source = work / "exit_status.vit"
        source.write_text("proc main() -> i64 { return 37; }\n", encoding="utf-8")
        run([str(compiler), "run", str(source), "--quiet", "--no-color"], environment, 37)


def verify_compiler(
    compiler: Path,
    fixture_names: tuple[str, ...],
    c_compiler: list[str],
    c_flags: list[str],
) -> None:
    environment = os.environ.copy()
    environment["VITTE_MODULE_PATH"] = os.pathsep.join(
        [str(ROOT / "modules/core/src"), str(ROOT / "src")]
    )
    for fixture_name in fixture_names:
        verify_fixture(compiler, TESTS / fixture_name, c_compiler, c_flags, environment)
        print(f"  passed: {fixture_name}")
    verify_readonly_reference(compiler, environment)
    verify_integer_runtime(compiler, c_compiler, c_flags, environment)


def main() -> int:
    if len(sys.argv) != 3:
        print(
            f"usage: {Path(sys.argv[0]).name} NATIVE_COMPILER BOOTSTRAP_COMPILER",
            file=sys.stderr,
        )
        return 2

    c_compiler = shlex.split(os.environ.get("VITTE_C17_CC", "cc"))
    if not c_compiler:
        print("VITTE_C17_CC must name a C compiler", file=sys.stderr)
        return 2
    c_flags = shlex.split(os.environ.get("VITTE_C17_CFLAGS", ""))

    native = Path(sys.argv[1]).resolve()
    bootstrap = Path(sys.argv[2]).resolve()
    verify_lexer_parity(native, bootstrap)
    print(f"compiler regressions: {native.name}")
    verify_compiler(
        native,
        NATIVE_ONLY_FIXTURES + SHARED_FIXTURES,
        c_compiler,
        c_flags,
    )
    print(f"compiler regressions: {bootstrap.name}")
    verify_compiler(bootstrap, SHARED_FIXTURES, c_compiler, c_flags)
    print("compiler regressions passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
