#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""End-to-end package manager checks against a temporary static registry."""

from __future__ import annotations

import base64
import hashlib
import http.server
import io
import json
import os
import shutil
import ssl
import subprocess
import sys
import tarfile
import threading
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DRIVER = ROOT / "scripts/vitte"
sys.path.insert(0, str(ROOT / "scripts"))
import vitte_packages  # noqa: E402
from vitte_packages import Registry, is_compatible, parse_semver, version_satisfies  # noqa: E402


def fail(message: str) -> None:
    raise SystemExit(f"package manager test: {message}")


def run(args: list[str], cwd: Path, env: dict[str, str], expected: int = 0) -> subprocess.CompletedProcess[str]:
    result = subprocess.run([str(DRIVER), *args], cwd=cwd, env=env, text=True, capture_output=True, timeout=60)
    if result.returncode != expected:
        fail(f"`vitte {' '.join(args)}` returned {result.returncode}, expected {expected}\nstdout:\n{result.stdout}\nstderr:\n{result.stderr}")
    return result


def make_archive(path: Path, name: str, version: str, module_dir: str,
                 module_files: dict[str, str], dependencies: dict[str, str] | None = None,
                 extra: dict[str, str] | None = None) -> str:
    files = {
        f"{name}-{version}/package.toml": (
            f'name = "{name}"\nversion = "{version}"\nmodule_root = "{module_dir}"\n'
            + ("\n[dependencies]\n" + "".join(f'{dep} = "{constraint}"\n' for dep, constraint in sorted((dependencies or {}).items())) if dependencies else "")
        ),
        f"{name}-{version}/README.md": f"# {name}\n",
    }
    files.update({f"{name}-{version}/{module_dir}/{filename}": source for filename, source in module_files.items()})
    files.update({f"{name}-{version}/{filename}": source for filename, source in (extra or {}).items()})
    path.parent.mkdir(parents=True, exist_ok=True)
    with tarfile.open(path, "w:gz") as archive:
        for filename, content in sorted(files.items()):
            data = content.encode("utf-8")
            member = tarfile.TarInfo(filename)
            member.size = len(data)
            member.mode = 0o644
            archive.addfile(member, io.BytesIO(data))
    return hashlib.sha256(path.read_bytes()).hexdigest()


def make_zip_archive(path: Path, name: str, version: str, module_dir: str,
                     module_files: dict[str, str]) -> str:
    path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        archive.writestr(f"{name}-{version}/package.toml",
                         f'name = "{name}"\nversion = "{version}"\nmodule_root = "{module_dir}"\n')
        for filename, source in module_files.items():
            archive.writestr(f"{name}-{version}/{module_dir}/{filename}", source)
    return hashlib.sha256(path.read_bytes()).hexdigest()


def release(registry: Path, name: str, version: str, digest: str, archive_rel: str,
            dependencies: dict[str, str] | None = None, description: str = "Test release",
            signature: dict | None = None) -> None:
    manifest_path = registry / "packages" / name / version / "manifest.json"
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    manifest_path.write_text(json.dumps({
        "schemaVersion": 1,
        "name": name,
        "version": version,
        "description": description,
        "license": "MIT",
        "authors": ["Vitte test fixture"],
        "compatibility": {"vitte": "2.1_01.2026"},
        "dependencies": dependencies or {},
        "archive": archive_rel,
        "sha256": digest,
        **({"signature": signature} if signature else {}),
    }, indent=2) + "\n", encoding="utf-8")


def write_index(registry: Path, packages: dict[str, list[str]]) -> None:
    index = {"schemaVersion": 1, "packages": [
        {"name": name, "versions": [{"version": version} for version in versions]}
        for name, versions in sorted(packages.items())
    ]}
    path = registry / "index/packages.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(index, indent=2) + "\n", encoding="utf-8")


def reject_self_signed_tls(driver: Path, cwd: Path, env: dict[str, str], base: Path) -> None:
    openssl = shutil.which("openssl")
    if not openssl:
        fail("OpenSSL is required to exercise invalid-certificate rejection")
    certificate, key = base / "registry-cert.pem", base / "registry-key.pem"
    generated = subprocess.run([
        openssl, "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
        "-subj", "/CN=localhost", "-keyout", str(key), "-out", str(certificate),
    ], capture_output=True, text=True, timeout=30)
    if generated.returncode != 0:
        fail(f"could not create the local TLS test certificate: {generated.stderr}")
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), http.server.BaseHTTPRequestHandler)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(str(certificate), str(key))
    server.socket = context.wrap_socket(server.socket, server_side=True)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        url = f"https://localhost:{server.server_port}"
        result = subprocess.run([str(driver), "search", "--registry", url], cwd=cwd, env=env,
                                text=True, capture_output=True, timeout=20)
        if result.returncode == 0 or "certificate verify failed" not in result.stderr.lower():
            fail(f"self-signed registry certificate was not rejected: {result.stderr}")
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=5)


def main() -> int:
    if not DRIVER.is_file():
        fail("build .bin/vitte first")
    if not parse_semver("2.0.0-rc.1+build.8"):
        fail("Semantic Versioning prerelease/build metadata was rejected")
    for version, constraint, expected in (
        ("1.8.0", "^1.2.3", True), ("2.0.0", "^1.2.3", False),
        ("0.2.9", "^0.2.3", True), ("0.3.0", "^0.2.3", False),
        ("1.2.9", "~1.2.0", True), ("1.3.0", "~1.2.0", False),
        ("1.5.0", ">=1.0.0,<2.0.0", True), ("2.0.0", ">=1.0.0,<2.0.0", False),
        ("1.0.0-beta.1", "^1.0.0", False), ("1.0.0-beta.1", "^1.0.0-beta.1", True),
    ):
        if version_satisfies(version, constraint) is not expected:
            fail(f"SemVer constraint {version} {constraint} expected {expected}")
    for current, required, expected in (
        ("2.1_01.2026", "2.1_01.2026", True),
        ("2.1_01.2026", "2.0_12.2026", False),
        ("1.0_12.2026_3", "1.0_12.2026_2", True),
        ("1.0_12.2026_4", "1.0_12.2026_3", True),
        ("1.0_12.2026_2", "1.0_12.2026_3", False),
        ("1.0_13.2026_1", "1.0_12.2026_3", False),
    ):
        if is_compatible({"vitte": required}, current) is not expected:
            fail(f"calendar compiler compatibility {current} >= {required} expected {expected}")
    remote = Registry("https://registry.example", False)
    remote.read = lambda reference, limit=8 * 1024 * 1024: json.dumps({
        "schemaVersion": 1,
        "name": "remote-fixture",
        "version": "1.0.0",
        "compatibility": {"vitte": "2.1_01.2026"},
        "archive": "https://registry.example/registry/releases/remote-fixture-1.0.0.tar.gz",
        "sha256": "a" * 64,
    }).encode("utf-8")
    remote_records = remote._index_records({"schemaVersion": 1, "packages": [{
        "name": "remote-fixture", "metadata": {"description": "Remote fixture"},
        "versions": [{"version": "1.0.0"}],
    }]}, remote.index_url)
    if remote_records["remote-fixture"][0]["registrySource"] != "https://registry.example":
        fail("remote package records stored the index endpoint instead of the configured registry root")
    direct_index = Registry("https://registry.example/api/v1/packages/index.json", False)
    if direct_index.index_url != "https://registry.example/api/v1/packages/index.json" or direct_index.base_url != "https://registry.example":
        fail("direct JSON index configuration did not resolve back to its registry root")
    with tempfile.TemporaryDirectory(prefix="vitte-package-tests-") as temporary:
        base = Path(temporary)
        registry = base / "registry"
        project_parent = base / "projects"
        project_parent.mkdir()
        cache = base / "cache"
        env = dict(os.environ)
        env.update({"VITTE_ROOT": str(ROOT), "VITTEC": str(ROOT / ".bin/vittec"),
                    "VITTE_CC": os.environ.get("VITTE_CC", os.environ.get("CC", "cc")),
                    "VITTE_CACHE_DIR": str(cache), "VITTE_CONFIG_DIR": str(base / "config")})
        for standard_package_name in ("core", "io", "math"):
            try:
                vitte_packages.check_package_name(standard_package_name, project_parent)
            except vitte_packages.PackageError as error:
                fail(f"independently released standard package {standard_package_name} was blocked: {error}")

        helper_archive = registry / "packages/helper/1.0.0/helper.tar.gz"
        helper_hash = make_archive(helper_archive, "helper", "1.0.0", "package/helper", {
            "api.vitl": "proc helper_value() -> i32\n    return 40\n",
        })
        demo_archive = registry / "packages/demo/1.0.0/demo.tar.gz"
        demo_hash = make_archive(demo_archive, "demo", "1.0.0", "package/demo", {
            "api.vitl": "#import <helper>\nproc demo_value() -> i32\n    return helper_value() + 2\n",
        }, {"helper": "^1.0.0"})
        release(registry, "helper", "1.0.0", helper_hash, "packages/helper/1.0.0/helper.tar.gz")
        release(registry, "demo", "1.0.0", demo_hash, "packages/demo/1.0.0/demo.tar.gz", {"helper": "^1.0.0"}, "Demo package")
        zip_archive = registry / "packages/zip-fixture/1.0.0/zip-fixture.zip"
        zip_hash = make_zip_archive(zip_archive, "zip-fixture", "1.0.0", "package/zip_fixture", {
            "api.vitl": "proc zip_fixture_value() -> i32\n    return 7\n",
        })
        release(registry, "zip-fixture", "1.0.0", zip_hash, "packages/zip-fixture/1.0.0/zip-fixture.zip")
        write_index(registry, {"demo": ["1.0.0"], "helper": ["1.0.0"], "zip-fixture": ["1.0.0"]})

        # A single install request resolves and installs every listed root and
        # each root's transitive dependencies as one project operation.
        batch_project = project_parent / "batch-install"
        run(["new", "batch-install"], project_parent, env)
        run(["install", "demo@1.0.0", "helper@1.0.0", "--registry", str(registry)], batch_project, env)
        batch_lock = (batch_project / "vitte.lock").read_text(encoding="utf-8")
        if 'name = "demo"' not in batch_lock or 'name = "helper"' not in batch_lock:
            fail("multi-package install omitted a requested package or transitive dependency")
        blocked_remove = run(["uninstall", "helper"], batch_project, env, expected=1)
        if "required by direct dependencies" not in blocked_remove.stderr:
            fail("package removal did not explain a live dependent")
        run(["uninstall", "helper", "--force"], batch_project, env)
        if (batch_project / "vitte.lock").exists():
            fail("forced dependent removal left a lock after removing its package closure")

        project = project_parent / "sample"
        run(["new", "sample"], project_parent, env)
        for standard_package_name in ("io", "math"):
            missing_release = run(["install", standard_package_name, "--registry", str(registry)],
                                  project, env, expected=1)
            if ("reserved by the installed Vitte standard library" in missing_release.stderr
                    or f"no compatible dependency solution for {standard_package_name}" not in missing_release.stderr):
                fail(f"{standard_package_name} was blocked before registry resolution: {missing_release.stderr}")
        search = run(["search", "demo", "--registry", str(registry), "--json"], project, env)
        if '"name": "demo"' not in search.stdout:
            fail("registry JSON search did not return demo")
        publisher_search = run(["search", "demo", "--author", "Vitte test fixture", "--registry", str(registry), "--json"], project, env)
        if '"name": "demo"' not in publisher_search.stdout:
            fail("author search did not match package authors")
        info = run(["package", "info", "demo", "--registry", str(registry), "--json"], project, env)
        if '"authors": [\n    "Vitte test fixture"' not in info.stdout:
            fail("package info did not expose registered author metadata")
        run(["download", "demo@1.0.0", "--registry", str(registry), "--output", "downloads"], project, env)
        downloaded = project / "downloads/demo-1.0.0.tar.gz"
        if not downloaded.is_file() or not Path(str(downloaded) + ".sha256").is_file():
            fail("download did not write the archive and checksum sidecar")
        run(["package", "download", "demo@1.0.0", "--registry", str(registry), "--output", "package-downloads"], project, env)
        if not (project / "package-downloads/demo-1.0.0.tar.gz").is_file():
            fail("package download action did not write its verified archive")
        run(["download", "zip-fixture@1.0.0", "--registry", str(registry), "--output", "downloads"], project, env)
        zip_downloaded = project / "downloads/zip-fixture-1.0.0.zip"
        if not zip_downloaded.is_file() or not Path(str(zip_downloaded) + ".sha256").is_file():
            fail("ZIP download was not saved with its actual archive extension")
        run(["install", "demo@^1.0.0", "--registry", str(registry)], project, env)

        lock_path = project / "vitte.lock"
        if not lock_path.is_file() or "sha256:" + demo_hash not in lock_path.read_text(encoding="utf-8"):
            fail("lock file does not record the archive digest")
        if not (project / ".vitte/packages/demo/api.vitl").is_file() or not (project / ".vitte/packages/helper/api.vitl").is_file():
            fail("the package and its transitive dependency were not installed")
        listed = run(["list", "--json", "--verify"], project, env)
        if '"name": "demo"' not in listed.stdout or '"status": "verified"' not in listed.stdout:
            fail("installed package listing did not verify managed files")
        run(["verify", "demo", "--registry", str(registry)], project, env)
        package_info = run(["info", "demo", "--registry", str(registry), "--json"], project, env)
        if '"name": "demo"' not in package_info.stdout:
            fail("top-level info did not delegate to registry package info")
        (project / "src/main.vit").write_text(
            "#import <demo>\nproc main()\n    if demo_value() == 42\n        println(\"package-import-ok\")\n    else\n        println(\"package-import-failed\")\n",
            encoding="utf-8")
        saved_lock_before_offline = lock_path.read_bytes()
        run(["cache", "clean"], project, env)
        lock_path.write_text(saved_lock_before_offline.decode("utf-8").replace(
            f'registry = "{registry}"', 'registry = "https://offline.invalid/registry/packages.tsv"'), encoding="utf-8")
        built = run(["build", "--locked", "--offline"], project, env)
        if "package" in built.stderr.lower():
            fail("locked offline build reported a package error")
        lock_path.write_bytes(saved_lock_before_offline)
        result = run(["run", "--locked", "--offline"], project, env)
        if "package-import-ok" not in result.stdout:
            fail(f"installed package import did not execute: {result.stdout!r}")
        tree = run(["tree", "--registry", str(registry)], project, env)
        if "demo 1.0.0" not in tree.stdout or "helper 1.0.0" not in tree.stdout:
            fail("dependency tree omitted a transitive package")
        run(["fetch", "--locked", "--offline", "--registry", str(registry)], project, env)

        # Repair restores the exact locked release and moves local edits aside.
        damaged_module = project / ".vitte/packages/demo/api.vitl"
        damaged_module.write_text(damaged_module.read_text(encoding="utf-8") + "\n# local edit\n", encoding="utf-8")
        run(["verify", "demo", "--registry", str(registry)], project, env, expected=1)
        repair = run(["repair", "demo", "--registry", str(registry)], project, env)
        if "Preserved local changes" not in repair.stdout or not (project / ".vitte/orphaned-packages/demo-before-repair/api.vitl").is_file():
            fail("repair did not preserve edited files before restoring the locked release")
        run(["verify", "demo", "--registry", str(registry)], project, env)

        # A newer satisfying release is selected only by update, then locked.
        demo_archive_new = registry / "packages/demo/1.1.0/demo.tar.gz"
        demo_hash_new = make_archive(demo_archive_new, "demo", "1.1.0", "package/demo", {
            "api.vitl": "#import <helper>\nproc demo_value() -> i32\n    return helper_value() + 2\n",
        }, {"helper": "^1.0.0"})
        release(registry, "demo", "1.1.0", demo_hash_new, "packages/demo/1.1.0/demo.tar.gz", {"helper": "^1.0.0"})
        write_index(registry, {"demo": ["1.1.0", "1.0.0"], "helper": ["1.0.0"]})
        run(["upgrade", "demo", "--registry", str(registry)], project, env)
        if 'version = "1.1.0"' not in lock_path.read_text(encoding="utf-8"):
            fail("update did not advance the locked package")
        run(["build", "--locked", "--offline"], project, env)
        outdated = run(["outdated", "--registry", str(registry), "--json"], project, env)
        if '"name": "demo"' in outdated.stdout:
            fail("outdated reported the latest locked demo as outdated")

        saved_lock = lock_path.read_bytes()
        lock_path.write_text(saved_lock.decode("utf-8").replace(demo_hash_new, "0" * 64), encoding="utf-8")
        run(["fetch", "--locked", "--offline", "--registry", str(registry)], project, env, expected=1)
        lock_path.write_bytes(saved_lock)
        run(["fetch", "--locked", "--offline", "--registry", str(registry)], project, env)

        # Wrong checksums and traversal members must fail before installation.
        bad_archive = registry / "packages/bad/1.0.0/bad.tar.gz"
        bad_hash = make_archive(bad_archive, "bad", "1.0.0", "package/bad", {
            "bad.vitl": "proc bad() -> i32\n    return 0\n",
        })
        release(registry, "bad", "1.0.0", "0" * 64, "packages/bad/1.0.0/bad.tar.gz")
        write_index(registry, {"bad": ["1.0.0"], "demo": ["1.1.0", "1.0.0"], "helper": ["1.0.0"]})
        before_bad = (project / "vitte.toml").read_bytes()
        run(["add", "bad", "--registry", str(registry)], project, env, expected=1)
        if (project / "vitte.toml").read_bytes() != before_bad:
            fail("failed add left a dependency in vitte.toml")
        if (project / ".vitte/packages/bad").exists():
            fail("bad checksum package was installed")
        batch_rollback = project_parent / "batch-rollback"
        run(["new", "batch-rollback"], project_parent, env)
        run(["install", "demo", "bad", "--registry", str(registry)], batch_rollback, env, expected=1)
        if "demo" in (batch_rollback / "vitte.toml").read_text(encoding="utf-8") or (batch_rollback / ".vitte/packages/demo").exists():
            fail("failed multi-package install left a partial dependency or package")
        if len(bad_hash) != 64:
            fail("test fixture checksum generation failed")

        evil_archive = registry / "packages/evil/1.0.0/evil.tar.gz"
        evil_archive.parent.mkdir(parents=True, exist_ok=True)
        with tarfile.open(evil_archive, "w:gz") as archive:
            for name, content in (("evil-1.0.0/package.toml", 'name = "evil"\nversion = "1.0.0"\nmodule_root = "package/evil"\n'),
                                  ("../escape.vitl", "proc escape()\n    return\n")):
                data = content.encode()
                member = tarfile.TarInfo(name); member.size = len(data); archive.addfile(member, io.BytesIO(data))
        evil_hash = hashlib.sha256(evil_archive.read_bytes()).hexdigest()
        release(registry, "evil", "1.0.0", evil_hash, "packages/evil/1.0.0/evil.tar.gz")
        write_index(registry, {"evil": ["1.0.0"], "bad": ["1.0.0"], "demo": ["1.1.0", "1.0.0"], "helper": ["1.0.0"]})
        run(["add", "evil", "--registry", str(registry)], project, env, expected=1)
        if (base / "escape.vitl").exists():
            fail("archive traversal escaped its extraction directory")

        # A registry conflict is explained and leaves the manifest unchanged.
        conflict_archive = registry / "packages/conflict/1.0.0/conflict.tar.gz"
        conflict_hash = make_archive(conflict_archive, "conflict", "1.0.0", "package/conflict", {
            "api.vitl": "proc conflict_value() -> i32\n    return 0\n",
        }, {"helper": "^2.0.0"})
        release(registry, "conflict", "1.0.0", conflict_hash, "packages/conflict/1.0.0/conflict.tar.gz", {"helper": "^2.0.0"})
        write_index(registry, {"conflict": ["1.0.0"], "demo": ["1.1.0", "1.0.0"], "helper": ["1.0.0"]})
        before_conflict = (project / "vitte.toml").read_bytes()
        conflict = run(["add", "conflict", "--registry", str(registry)], project, env, expected=1)
        if "conflict" not in conflict.stderr.lower() or (project / "vitte.toml").read_bytes() != before_conflict:
            fail("version conflict was not rejected cleanly")

        cycle_a_archive = registry / "packages/cycle-a/1.0.0/cycle-a.tar.gz"
        cycle_a_hash = make_archive(cycle_a_archive, "cycle-a", "1.0.0", "package/cycle-a", {
            "api.vitl": "proc cycle_a() -> i32\n    return 1\n",
        }, {"cycle-b": "^1.0.0"})
        cycle_b_archive = registry / "packages/cycle-b/1.0.0/cycle-b.tar.gz"
        cycle_b_hash = make_archive(cycle_b_archive, "cycle-b", "1.0.0", "package/cycle-b", {
            "api.vitl": "proc cycle_b() -> i32\n    return 2\n",
        }, {"cycle-a": "^1.0.0"})
        release(registry, "cycle-a", "1.0.0", cycle_a_hash, "packages/cycle-a/1.0.0/cycle-a.tar.gz", {"cycle-b": "^1.0.0"})
        release(registry, "cycle-b", "1.0.0", cycle_b_hash, "packages/cycle-b/1.0.0/cycle-b.tar.gz", {"cycle-a": "^1.0.0"})
        write_index(registry, {"cycle-a": ["1.0.0"], "cycle-b": ["1.0.0"], "demo": ["1.1.0", "1.0.0"], "helper": ["1.0.0"]})
        cycle = run(["add", "cycle-a", "--registry", str(registry)], project, env, expected=1)
        if "cycle" not in cycle.stderr.lower():
            fail("dependency cycle was not diagnosed")

        insecure = run(["search", "demo", "--registry", "http://registry.invalid"], project, env, expected=1)
        if "HTTPS" not in insecure.stderr:
            fail("plain HTTP registry was not rejected")
        reject_self_signed_tls(DRIVER, project, env, base)

        # Remove deletes unchanged managed files and leaves user-edited files.
        module = project / ".vitte/packages/demo/api.vitl"
        module.write_text(module.read_text(encoding="utf-8") + "\n# user edit\n", encoding="utf-8")
        run(["uninstall", "demo"], project, env)
        if module.exists() or not (project / ".vitte/orphaned-packages/demo/api.vitl").is_file():
            fail("remove deleted rather than preserving the user-modified package file")
        if (project / "vitte.lock").exists():
            fail("removing the final direct dependency left a lock file")
        run(["check", "src/main.vit"], project, env, expected=4)

        # Manual archive installation requires an independently supplied digest.
        manual_archive = base / "manual-1.0.0.tar.gz"
        manual_hash = make_archive(manual_archive, "manual", "1.0.0", "package/manual", {
            "api.vitl": "proc manual_value() -> i32\n    return 7\n",
        })
        manual_project = project_parent / "manual-project"
        run(["new", "manual-project"], project_parent, env)
        run(["add", "--archive", str(manual_archive), "--sha256", manual_hash], manual_project, env)
        if not (manual_project / ".vitte/packages/manual/api.vitl").is_file():
            fail("manual archive was not installed")
        (manual_project / "src/main.vit").write_text(
            "#import <manual>\nproc main()\n    if manual_value() == 7\n        println(\"manual-package-ok\")\n",
            encoding="utf-8")
        manual_run = run(["run", "--locked", "--offline"], manual_project, env)
        if "manual-package-ok" not in manual_run.stdout:
            fail("manual archive package did not compile and run from its locked local install")

        # The public TSV adapter handles the actual five-column static format.
        legacy = registry / "packages.tsv"
        legacy.write_text(
            "demo|1.0.0|1.0_12.2026|packages/demo/1.0.0/demo.tar.gz|" + demo_hash + "\n"
            "helper|1.0.0|1.0_12.2026|packages/helper/1.0.0/helper.tar.gz|" + helper_hash + "\n",
            encoding="utf-8")
        legacy_project = project_parent / "legacy-project"
        run(["new", "legacy-project"], project_parent, env)
        run(["add", "demo", "--registry", str(legacy)], legacy_project, env)
        if "demo" not in (legacy_project / "vitte.lock").read_text(encoding="utf-8"):
            fail("static five-column TSV registry was not installed")

        # Versioned static routes can publish package metadata and versions separately.
        api_registry = base / "api-registry"
        endpoint_archive = api_registry / "packages/endpoint/1.0.0/endpoint.tar.gz"
        endpoint_hash = make_archive(endpoint_archive, "endpoint", "1.0.0", "package/endpoint", {
            "api.vitl": "proc endpoint_value() -> i32\n    return 3\n",
        })
        release(api_registry, "endpoint", "1.0.0", endpoint_hash,
                "packages/endpoint/1.0.0/endpoint.tar.gz", description="Release manifest")
        (api_registry / "index/packages.json").parent.mkdir(parents=True, exist_ok=True)
        (api_registry / "index/packages.json").write_text(
            json.dumps({"schemaVersion": 1, "packages": [{"name": "endpoint"}]}), encoding="utf-8")
        (api_registry / "packages/endpoint/versions.json").write_text(
            json.dumps({"versions": ["1.0.0"]}), encoding="utf-8")
        (api_registry / "packages/endpoint/metadata.json").write_text(
            json.dumps({"description": "Endpoint metadata", "categories": ["network"], "documentation": "https://example.test/endpoint"}),
            encoding="utf-8")
        api_project = project_parent / "api-project"
        run(["new", "api-project"], project_parent, env)
        result = run(["search", "endpoint", "--registry", str(api_registry), "--category", "network", "--json"], api_project, env)
        if "Endpoint metadata" not in result.stdout:
            fail("separate static metadata/versions endpoints were not read")
        run(["add", "endpoint", "--registry", str(api_registry)], api_project, env)
        if not (api_project / ".vitte/packages/endpoint/api.vitl").is_file():
            fail("versioned static registry API package was not installed")

        # Detached Ed25519 signatures are checked against an independently
        # configured trusted public key, and a mismatched signature is refused.
        openssl = shutil.which("openssl")
        if not openssl:
            fail("OpenSSL is required by the signature integration test")
        private_key, public_key = base / "test-signing.pem", base / "test-signing.pub.pem"
        generated = subprocess.run([openssl, "genpkey", "-algorithm", "ED25519", "-out", str(private_key)],
                                   capture_output=True, check=False)
        if generated.returncode:
            fail(f"could not create test release key: {generated.stderr.decode(errors='replace')}")
        os.chmod(private_key, 0o600)
        generated = subprocess.run([openssl, "pkey", "-in", str(private_key), "-pubout", "-out", str(public_key)],
                                   capture_output=True, check=False)
        der_path, signature_path = base / "test-signing.pub.der", base / "test-signature.bin"
        generated = subprocess.run([openssl, "pkey", "-pubin", "-in", str(public_key), "-outform", "DER", "-out", str(der_path)],
                                   capture_output=True, check=False)
        if generated.returncode:
            fail("could not derive test public-key fingerprint")
        key_id = hashlib.sha256(der_path.read_bytes()).hexdigest()

        # Exercise the actual static-site publisher without writing test keys
        # or generated release files into the repository checkout.
        publish_registry = base / "publish-registry"
        publish_index = publish_registry / "api/v1/packages/index.json"
        publish_index.parent.mkdir(parents=True)
        publish_index.write_text(json.dumps({"schemaVersion": 1, "packages": []}), encoding="utf-8")
        publish_catalogue = publish_registry / "_data/package_registry.json"
        publish_catalogue.parent.mkdir(parents=True)
        publish_catalogue.write_text(json.dumps({"categories": [{"slug": "system", "count": 0}], "packages": []}), encoding="utf-8")
        (publish_registry / "registry").mkdir()
        (publish_registry / "registry/packages.tsv").write_text("", encoding="utf-8")
        saved_helper_path = vitte_packages.__file__
        saved_signing_key = os.environ.get("VITTE_PACKAGE_SIGNING_KEY")
        vitte_packages.__file__ = str(base / "isolated-helper/vitte_packages.py")
        os.environ["VITTE_PACKAGE_SIGNING_KEY"] = str(private_key)
        try:
            core = ROOT / "package/core"
            vitte_packages.command_publish(core, ["--registry", str(publish_registry)])
        finally:
            vitte_packages.__file__ = saved_helper_path
            if saved_signing_key is None:
                os.environ.pop("VITTE_PACKAGE_SIGNING_KEY", None)
            else:
                os.environ["VITTE_PACKAGE_SIGNING_KEY"] = saved_signing_key
        if (publish_registry / "packages/core/documentation.txt").read_bytes() != (core / "documentation.txt").read_bytes():
            fail("static publisher did not copy Core documentation to the website")
        published_manifest = json.loads((publish_registry / "api/v1/packages/core/1.0.0/manifest.json").read_text(encoding="utf-8"))
        published_metadata = json.loads((publish_registry / "api/v1/packages/core/metadata.json").read_text(encoding="utf-8"))
        published_catalogue = json.loads(publish_catalogue.read_text(encoding="utf-8"))
        if published_manifest.get("documentation") != "/packages/core/documentation.txt":
            fail("release manifest did not link to the published Core documentation")
        if published_metadata.get("license_url") != "https://www.gnu.org/licenses/gpl-3.0.html":
            fail("Core website metadata does not link to its declared GPL license")
        if published_catalogue.get("packages_by_name", {}).get("core", {}).get("documentation_url") != "https://vitte-lang.org/packages/core/documentation.txt":
            fail("site package detail lookup did not expose Core's published documentation")
        # Exercise the generalized publisher through a different package name,
        # including a stable latest manifest and a generated detail route.
        io_fixture = base / "test-packages/io"
        io_fixture.mkdir(parents=True)
        (io_fixture / "vitte.toml").write_text(
            'schema-version = 1\n\n[package]\nname = "io"\nversion = "0.1.0"\n'
            'type = "lib"\ndescription = "IO publisher fixture"\nauthors = ["Vitte test fixture"]\n'
            'license = "MIT"\nmodule-root = "."\nminimum-vitte-version = "1.0_12.2026"\n'
            'platforms = ["macos"]\narchitectures = ["aarch64"]\n', encoding="utf-8")
        (io_fixture / "io.vitl").write_text("proc io_fixture_value() -> i32\n    return 7\n", encoding="utf-8")
        (io_fixture / "README.md").write_text("# IO publisher fixture\n", encoding="utf-8")
        (io_fixture / "CHANGELOG.txt").write_text("0.1.0 - 2026-12-20\n  - Publisher integration fixture.\n", encoding="utf-8")
        (io_fixture / "documentation.txt").write_text("IO publisher documentation fixture.\n", encoding="utf-8")
        vitte_packages.__file__ = str(base / "isolated-helper/vitte_packages.py")
        os.environ["VITTE_PACKAGE_SIGNING_KEY"] = str(private_key)
        try:
            vitte_packages.command_publish(io_fixture, ["--registry", str(publish_registry)])
            io_latest = json.loads((publish_registry / "api/v1/packages/io/latest.json").read_text(encoding="utf-8"))
            io_catalogue = json.loads(publish_catalogue.read_text(encoding="utf-8"))
            if io_latest.get("name") != "io" or io_latest.get("version") != "0.1.0":
                fail("publisher did not expose IO's latest stable release")
            if not (publish_registry / "packages/generated/package-io.html").is_file():
                fail("publisher did not generate the IO package page")
            if (publish_registry / "packages/io/documentation.txt").read_text(encoding="utf-8") != "IO publisher documentation fixture.\n":
                fail("publisher did not copy IO documentation")
            if not io_catalogue.get("packages_by_name", {}).get("io", {}).get("changelog_url"):
                fail("publisher did not expose IO's changelog URL")
            (io_fixture / "io.vitl").write_text("proc io_fixture_value() -> i32\n    return 8\n", encoding="utf-8")
            try:
                vitte_packages.command_publish(io_fixture, ["--registry", str(publish_registry)])
            except vitte_packages.PackageError:
                pass
            else:
                fail("publisher overwrote an already published package version")
        except Exception as error:
            fail(f"generalized IO release publication failed: {error}")
        finally:
            vitte_packages.__file__ = saved_helper_path
            if saved_signing_key is None:
                os.environ.pop("VITTE_PACKAGE_SIGNING_KEY", None)
            else:
                os.environ["VITTE_PACKAGE_SIGNING_KEY"] = saved_signing_key

        signature_archive = registry / "packages/signed/1.0.0/signed.tar.gz"
        signature_hash = make_archive(signature_archive, "signed", "1.0.0", "package/signed", {
            "api.vitl": "proc signed_value() -> i32\n    return 17\n",
        })
        generated = subprocess.run([openssl, "pkeyutl", "-sign", "-inkey", str(private_key), "-rawin",
                                    "-in", str(signature_archive), "-out", str(signature_path)],
                                   capture_output=True, check=False)
        if generated.returncode:
            fail("could not sign test release archive")
        signature_record = {"algorithm": "ed25519", "keyId": key_id,
                            "value": base64.b64encode(signature_path.read_bytes()).decode("ascii")}
        release(registry, "signed", "1.0.0", signature_hash, "packages/signed/1.0.0/signed.tar.gz",
                signature=signature_record)
        write_index(registry, {"signed": ["1.0.0"]})
        signed_trust = base / "trusted-keys"
        signed_trust.mkdir()
        shutil.copyfile(public_key, signed_trust / f"{key_id}.pem")
        signed_project = project_parent / "signed-project"
        run(["new", "signed-project"], project_parent, env)
        signed_env = dict(env, VITTE_TRUSTED_KEYS_DIR=str(signed_trust))
        run(["install", "signed", "--registry", str(registry)], signed_project, signed_env)
        run(["verify", "signed", "--registry", str(registry)], signed_project, signed_env)
        invalid_archive = registry / "packages/invalid-signature/1.0.0/invalid-signature.tar.gz"
        invalid_hash = make_archive(invalid_archive, "invalid-signature", "1.0.0", "package/invalid_signature", {
            "api.vitl": "proc invalid_signature() -> i32\n    return 18\n",
        })
        release(registry, "invalid-signature", "1.0.0", invalid_hash,
                "packages/invalid-signature/1.0.0/invalid-signature.tar.gz",
                signature={"algorithm": "ed25519", "keyId": key_id,
                           "value": base64.b64encode(bytes(64)).decode("ascii")})
        write_index(registry, {"invalid-signature": ["1.0.0"]})
        invalid_project = project_parent / "invalid-signature-project"
        run(["new", "invalid-signature-project"], project_parent, env)
        run(["install", "invalid-signature", "--registry", str(registry)], invalid_project, signed_env, expected=1)

        package_parent = project_parent / "package-scaffold"
        package_parent.mkdir()
        run(["package", "init", "example-lib"], package_parent, env)
        scaffold = package_parent / "example-lib"
        run(["package", "validate"], scaffold, env)
        run(["package", "version", "--patch"], scaffold, env)
        if 'version = "0.1.1"' not in (scaffold / "vitte.toml").read_text(encoding="utf-8"):
            fail("package version --patch did not update the manifest")
        run(["package", "version", "--prerelease", "rc.1"], scaffold, env)
        if 'version = "0.1.1-rc.1"' not in (scaffold / "vitte.toml").read_text(encoding="utf-8"):
            fail("package version --prerelease did not create a valid prerelease")
        run(["package", "version", "--set", "0.1.1"], scaffold, env)
        if 'version = "0.1.1"' not in (scaffold / "vitte.toml").read_text(encoding="utf-8"):
            fail("package version --set did not restore an earlier prepared version")
        packed = run(["package", "pack"], scaffold, env)
        archive = scaffold / "dist/example-lib-0.1.1.tar.gz"
        if not archive.is_file() or "SHA-256:" not in packed.stdout:
            fail("package pack did not create an archive and digest")
        run(["publish", "--dry-run"], scaffold, env)

        # Core package commands compile modules individually and run the actual
        # Vitte integration program. Repeated deterministic builds must match.
        run(["package", "check"], core, env)
        run(["package", "test"], core, env)
        first_core_archive = base / "core-first.tar.gz"
        second_core_archive = base / "core-second.tar.gz"
        run(["package", "build", "--output", str(first_core_archive)], core, env)
        run(["package", "build", "--output", str(second_core_archive)], core, env)
        if first_core_archive.read_bytes() != second_core_archive.read_bytes():
            fail("Core package builds are not reproducible")
        with tarfile.open(first_core_archive, "r:gz") as archive:
            if not any(name.endswith("/documentation.txt") for name in archive.getnames()):
                fail("Core package archive omitted documentation.txt")
            if not any(name.endswith("/COPYING") for name in archive.getnames()):
                fail("Core package archive omitted its declared license text")

        run(["registry", "add", "fixture", str(registry)], project, env)
        run(["registry", "add", "fixture-default", str(registry), "--default"], project, env)
        registry_list = run(["registry", "list"], project, env)
        if "fixture" not in registry_list.stdout or "fixture-default" not in registry_list.stdout or "yes" not in registry_list.stdout:
            fail("registry add did not configure a default source")
        run(["registry", "update", "fixture"], project, env)
        run(["registry", "remove", "fixture"], project, env)
        run(["cache", "list"], project, env)

        run(["cache", "clean", "--dry-run"], project, env)
        user_cache_file = cache / "user-data.txt"
        user_cache_file.write_text("preserve", encoding="utf-8")
        run(["cache", "clean"], project, env)
        if user_cache_file.read_text(encoding="utf-8") != "preserve":
            fail("cache clean removed data outside Vitte-owned cache directories")
        print("PASS SemVer, registry configuration, metadata filters, deterministic Core packaging, version bumps, multi-package atomic install, license/documentation inclusion, package check/test/build, signed release verification, downloads, transitive install/import, repair, locks, offline build, updates, checksum/TLS/traversal/conflict/cycle refusal, ownership, manual install, and cache")
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
