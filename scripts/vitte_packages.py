#!/usr/bin/env python3
"""Package and static registry support for the Vitte command line."""

from __future__ import annotations

import fnmatch
import hashlib
import io
import json
import os
import platform
import re
import shutil
import stat
import sys
import tarfile
import tempfile
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path, PurePosixPath


OFFICIAL_REGISTRY = "https://vitte-lang.org/registry/packages.tsv"
MAX_METADATA_SIZE = 8 * 1024 * 1024
MAX_ARCHIVE_SIZE = 100 * 1024 * 1024
MAX_EXTRACTED_SIZE = 250 * 1024 * 1024
MAX_ARCHIVE_FILES = 20_000
PACKAGE_NAME = re.compile(r"[a-z][a-z0-9_-]{0,62}\Z")
SEMVER = re.compile(
    r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)"
    r"(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?"
    r"(?:\+([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?\Z"
)


class PackageError(Exception):
    pass


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _strip_toml_comment(line: str) -> str:
    quote = ""
    escaped = False
    for index, character in enumerate(line):
        if escaped:
            escaped = False
            continue
        if quote == '"' and character == "\\":
            escaped = True
            continue
        if character in ('"', "'"):
            if not quote:
                quote = character
            elif quote == character:
                quote = ""
        elif character == "#" and not quote:
            return line[:index]
    return line


def _parse_toml_value(raw: str):
    raw = raw.strip()
    if not raw:
        raise ValueError("empty TOML value")
    if raw[0] in ('"', "'"):
        if len(raw) < 2 or raw[-1] != raw[0]:
            raise ValueError("unterminated TOML string")
        if raw[0] == "'":
            return raw[1:-1]
        try:
            value = json.loads(raw)
        except json.JSONDecodeError as error:
            raise ValueError("invalid TOML string") from error
        if not isinstance(value, str):
            raise ValueError("expected a TOML string")
        return value
    if raw.startswith("[") and raw.endswith("]"):
        inner = raw[1:-1].strip()
        if not inner:
            return []
        items, start, quote, escaped, depth = [], 0, "", False, 0
        for index, character in enumerate(inner):
            if escaped:
                escaped = False
                continue
            if quote == '"' and character == "\\":
                escaped = True
                continue
            if character in ('"', "'"):
                if not quote:
                    quote = character
                elif quote == character:
                    quote = ""
            elif not quote:
                if character == "[":
                    depth += 1
                elif character == "]":
                    depth -= 1
                elif character == "," and depth == 0:
                    items.append(_parse_toml_value(inner[start:index]))
                    start = index + 1
        items.append(_parse_toml_value(inner[start:]))
        return items
    if raw in ("true", "false"):
        return raw == "true"
    if re.fullmatch(r"-?(?:0|[1-9]\d*)", raw):
        return int(raw)
    raise ValueError(f"unsupported TOML value: {raw}")


def parse_toml(text: str) -> dict:
    """Parse the scalar/table/array subset used by Vitte manifests, on Python 3.10+."""
    result: dict = {}
    current: dict = result
    for number, untrimmed in enumerate(text.splitlines(), 1):
        line = _strip_toml_comment(untrimmed).strip()
        if not line:
            continue
        array_table = re.fullmatch(r"\[\[([A-Za-z0-9_.-]+)\]\]", line)
        if array_table:
            keys = array_table.group(1).split(".")
            parent = result
            for key in keys[:-1]:
                parent = parent.setdefault(key, {})
                if not isinstance(parent, dict):
                    raise ValueError(f"invalid table at line {number}")
            values = parent.setdefault(keys[-1], [])
            if not isinstance(values, list):
                raise ValueError(f"invalid array table at line {number}")
            current = {}
            values.append(current)
            continue
        table = re.fullmatch(r"\[([A-Za-z0-9_.-]+)\]", line)
        if table:
            current = result
            for key in table.group(1).split("."):
                current = current.setdefault(key, {})
                if not isinstance(current, dict):
                    raise ValueError(f"invalid table at line {number}")
            continue
        assignment = re.fullmatch(r"([A-Za-z0-9_-]+)\s*=\s*(.+)", line)
        if not assignment:
            raise ValueError(f"invalid TOML assignment at line {number}")
        key, raw = assignment.groups()
        if key in current:
            raise ValueError(f"duplicate TOML key {key!r} at line {number}")
        current[key] = _parse_toml_value(raw)
    return result


def quote_toml(value: str) -> str:
    return json.dumps(value, ensure_ascii=False)


def toml_scalar(value) -> str:
    if isinstance(value, str):
        return quote_toml(value)
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, int):
        return str(value)
    if isinstance(value, list):
        return "[" + ", ".join(toml_scalar(item) for item in value) + "]"
    raise ValueError(f"cannot serialize TOML value {type(value).__name__}")


def atomic_write(path: Path, data: bytes, mode: int = 0o644) -> None:
    if path.is_symlink():
        raise PackageError(f"refusing to replace symlink: {path}")
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.parent.is_symlink():
        raise PackageError(f"refusing symlinked directory: {path.parent}")
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".vitte-tmp-", delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(temporary, mode)
        temporary.replace(path)
    finally:
        if temporary and temporary.exists():
            temporary.unlink()


def parse_semver(value: str):
    match = SEMVER.fullmatch(value)
    if not match:
        return None
    major, minor, patch, prerelease, build = match.groups()
    pre_parts = prerelease.split(".") if prerelease else []
    if any(len(part) > 1 and part.isdigit() and part[0] == "0" for part in pre_parts):
        return None
    return int(major), int(minor), int(patch), tuple(pre_parts), build


def _compare_semver(left: str, right: str) -> int:
    a, b = parse_semver(left), parse_semver(right)
    if a is None or b is None:
        raise ValueError("not a semantic version")
    core_a, core_b = a[:3], b[:3]
    if core_a != core_b:
        return 1 if core_a > core_b else -1
    pre_a, pre_b = a[3], b[3]
    if not pre_a and not pre_b:
        return 0
    if not pre_a:
        return 1
    if not pre_b:
        return -1
    for item_a, item_b in zip(pre_a, pre_b):
        if item_a == item_b:
            continue
        num_a, num_b = item_a.isdigit(), item_b.isdigit()
        if num_a and num_b:
            return 1 if int(item_a) > int(item_b) else -1
        if num_a != num_b:
            return -1 if num_a else 1
        return 1 if item_a > item_b else -1
    if len(pre_a) == len(pre_b):
        return 0
    return 1 if len(pre_a) > len(pre_b) else -1


def version_satisfies(version: str, constraint: str) -> bool:
    if constraint in ("", "*", "latest"):
        return bool(parse_semver(version)) and "-" not in version
    if not parse_semver(version):
        return version == constraint
    terms = [term.strip() for term in constraint.split(",") if term.strip()]
    if not terms:
        return True
    candidate_pre = "-" in version
    if candidate_pre:
        candidate_core = parse_semver(version)[:3]
        prerelease_cores = set()
        for term in terms:
            target = term.lstrip("^~<>= ")
            parsed_target = parse_semver(target)
            if parsed_target and parsed_target[3]:
                prerelease_cores.add(parsed_target[:3])
        if candidate_core not in prerelease_cores:
            return False
    candidate = version
    for term in terms:
        if term.startswith("^") or term.startswith("~"):
            operator, target = term[0], term[1:]
            parsed = parse_semver(target)
            if not parsed:
                return False
            major, minor, patch = parsed[:3]
            if operator == "^":
                if major > 0:
                    upper = f"{major + 1}.0.0"
                elif minor > 0:
                    upper = f"0.{minor + 1}.0"
                else:
                    upper = f"0.0.{patch + 1}"
            else:
                upper = f"{major}.{minor + 1}.0"
            if _compare_semver(candidate, target) < 0 or _compare_semver(candidate, upper) >= 0:
                return False
            continue
        match = re.fullmatch(r"(>=|<=|>|<|==|=)?\s*(.+)", term)
        if not match or not parse_semver(match.group(2)):
            return False
        operator, target = match.groups()
        comparison = _compare_semver(candidate, target)
        operator = operator or "="
        if operator in ("=", "==") and comparison != 0:
            return False
        if operator == ">=" and comparison < 0:
            return False
        if operator == "<=" and comparison > 0:
            return False
        if operator == ">" and comparison <= 0:
            return False
        if operator == "<" and comparison >= 0:
            return False
    return True


def cache_directory() -> Path:
    override = os.environ.get("VITTE_CACHE_DIR")
    if override:
        return Path(override).expanduser()
    system = platform.system()
    if system == "Darwin":
        return Path.home() / "Library/Caches/Vitte"
    if system == "Windows":
        return Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData/Local")) / "Vitte/Cache"
    return Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache")) / "vitte"


def _is_local_url(value: str) -> bool:
    return value.startswith("file://")


class Registry:
    def __init__(self, source: str | None, offline: bool):
        self.source = source or os.environ.get("VITTE_REGISTRY") or OFFICIAL_REGISTRY
        self.offline = offline
        self.local_root: Path | None = None
        self.tsv_url: str | None = None
        self.base_url: str | None = None
        self.index_url: str | None = None
        if self.source.startswith("https://"):
            if self.source.endswith(".tsv"):
                self.tsv_url = self.source
                self.base_url = self.source.rsplit("/", 1)[0]
            else:
                self.base_url = self.source.rstrip("/")
                self.index_url = self.base_url + "/api/v1/packages/index.json"
                self.tsv_url = self.base_url + "/registry/packages.tsv"
        elif self.source.startswith("http://"):
            raise PackageError("registry URLs must use HTTPS; use a local directory for tests")
        else:
            source_path = Path(self.source.removeprefix("file://")).expanduser().resolve()
            if source_path.is_file():
                self.local_root = source_path.parent
                if source_path.suffix == ".tsv":
                    self._local_tsv = source_path
                elif source_path.suffix == ".json":
                    self._local_index = source_path
                else:
                    raise PackageError("a local registry file must be .tsv or .json")
            else:
                self.local_root = source_path
            self._local_tsv = getattr(self, "_local_tsv", None)
            self._local_index = getattr(self, "_local_index", None)
        self._records: dict[str, list[dict]] | None = None

    def _cache_path(self, key: str) -> Path:
        return cache_directory() / "registry" / (sha256(key.encode("utf-8")) + ".body")

    def read(self, reference: str | Path, limit: int = MAX_METADATA_SIZE) -> bytes:
        if isinstance(reference, Path):
            if self.local_root is None:
                raise PackageError("internal registry path error")
            candidate = reference if reference.is_absolute() else self.local_root / reference
            try:
                candidate = candidate.resolve(strict=True)
                candidate.relative_to(self.local_root.resolve(strict=True))
            except (OSError, ValueError) as error:
                raise PackageError(f"registry file escapes its root or is missing: {reference}") from error
            if candidate.is_symlink() or not candidate.is_file():
                raise PackageError(f"registry entry is not a regular file: {reference}")
            if candidate.stat().st_size > limit:
                raise PackageError(f"registry resource exceeds the {limit}-byte limit")
            return candidate.read_bytes()
        url = str(reference)
        if self.local_root is not None:
            parsed = urllib.parse.urlparse(url)
            if parsed.scheme == "file":
                return self.read(Path(urllib.request.url2pathname(parsed.path)), limit)
            if parsed.scheme in ("", "local"):
                return self.read(Path(url), limit)
            raise PackageError("a local registry cannot reference remote downloads")
        cache = self._cache_path(url)
        if self.offline:
            if cache.is_file() and not cache.is_symlink():
                data = cache.read_bytes()
                if len(data) <= limit:
                    return data
            raise PackageError(f"offline mode: registry resource is not cached: {url}")
        request = urllib.request.Request(url, headers={"User-Agent": "vitte-package-manager/1"})
        try:
            with urllib.request.urlopen(request, timeout=20) as response:
                final_url = response.geturl()
                if urllib.parse.urlparse(final_url).scheme != "https":
                    raise PackageError("registry redirected away from HTTPS")
                length = response.headers.get("Content-Length")
                if length and int(length) > limit:
                    raise PackageError(f"registry resource exceeds the {limit}-byte limit")
                data = response.read(limit + 1)
        except (OSError, urllib.error.URLError, ValueError) as error:
            raise PackageError(f"cannot fetch {url}: {error}") from error
        if len(data) > limit:
            raise PackageError(f"registry resource exceeds the {limit}-byte limit")
        atomic_write(cache, data)
        return data

    def _local_resource(self, *parts: str) -> Path:
        assert self.local_root is not None
        return self.local_root.joinpath(*parts)

    def _load_json_index(self) -> tuple[dict, str | Path] | None:
        if self.local_root is not None:
            candidates = []
            if self._local_index:
                candidates.append(self._local_index)
            candidates.extend((
                self._local_resource("index", "packages.json"),
                self._local_resource("registry", "index", "packages.json"),
                self._local_resource("packages.json"),
            ))
            for candidate in candidates:
                if candidate.is_file():
                    try:
                        payload = json.loads(self.read(candidate).decode("utf-8"))
                    except (UnicodeError, json.JSONDecodeError) as error:
                        raise PackageError(f"invalid registry index JSON: {error}") from error
                    return payload, candidate
            return None
        if not self.index_url:
            return None
        try:
            payload = json.loads(self.read(self.index_url).decode("utf-8"))
        except PackageError as error:
            if "404" in str(error) or "HTTP Error 404" in str(error):
                return None
            raise
        except (UnicodeError, json.JSONDecodeError) as error:
            raise PackageError(f"invalid registry index JSON: {error}") from error
        return payload, self.index_url

    def _load_tsv(self) -> dict[str, list[dict]]:
        if self.local_root is not None:
            candidates = []
            if self._local_tsv:
                candidates.append(self._local_tsv)
            candidates.extend((
                self._local_resource("packages.tsv"),
                self._local_resource("registry", "packages.tsv"),
                self._local_resource("registry", "packages" + ".tsv"),
            ))
            reference = next((candidate for candidate in candidates if candidate.is_file()), None)
            if reference is None:
                raise PackageError(f"no packages.tsv or index/packages.json in local registry: {self.local_root}")
        else:
            reference = self.tsv_url or OFFICIAL_REGISTRY
        try:
            text = self.read(reference).decode("utf-8")
        except UnicodeError as error:
            raise PackageError("registry index is not valid UTF-8") from error
        records: dict[str, list[dict]] = {}
        for number, line in enumerate(text.splitlines(), 1):
            if not line.strip() or line.lstrip().startswith("#"):
                continue
            fields = line.rstrip("\r").split("|")
            if len(fields) != 5:
                if number == 1 and fields[0].lower() in ("name", "package"):
                    continue
                raise PackageError(f"registry TSV line {number}: expected five pipe-separated fields")
            name, version, vitte_version, archive, checksum = (field.strip() for field in fields)
            self._validate_release(name, version, archive, checksum)
            if not vitte_version:
                raise PackageError(f"registry TSV line {number}: missing compatible Vitte version")
            if self.local_root is None and not archive.startswith("https://"):
                raise PackageError(f"registry TSV line {number}: archive URL must use HTTPS")
            record = {
                "name": name, "version": version, "vitte": vitte_version,
                "archive": archive, "sha256": checksum.lower(),
                "manifest": None, "metadata": {}, "dependencies": {},
                "dependenciesKnown": False, "registrySource": str(reference),
                "recordSource": str(reference),
            }
            records.setdefault(name, []).append(record)
        for name in records:
            records[name].sort(key=lambda row: self._sort_key(row["version"]), reverse=True)
        return records

    @staticmethod
    def _sort_key(version: str):
        parsed = parse_semver(version)
        return (1, parsed[:3], tuple((0, int(x)) if x.isdigit() else (1, x) for x in parsed[3])) if parsed else (0, (), ())

    @staticmethod
    def _validate_release(name: str, version: str, archive: str, checksum: str) -> None:
        if not PACKAGE_NAME.fullmatch(name):
            raise PackageError(f"invalid registry package name: {name!r}")
        if not parse_semver(version):
            raise PackageError(f"invalid semantic version for {name}: {version!r}")
        checksum = checksum.removeprefix("sha256:")
        if not re.fullmatch(r"[0-9a-fA-F]{64}", checksum):
            raise PackageError(f"invalid SHA-256 for {name}@{version}")
        if not archive:
            raise PackageError(f"missing download URL for {name}@{version}")
        archive_path = urllib.parse.urlparse(archive).path or archive
        if not archive_path.lower().endswith((".tar.gz", ".zip")):
            raise PackageError(f"unsupported package archive format for {name}@{version}; expected .tar.gz or .zip")

    def _index_records(self, payload: dict, reference: str | Path) -> dict[str, list[dict]]:
        schema_version = payload.get("schemaVersion", payload.get("version")) if isinstance(payload, dict) else None
        if type(schema_version) is not int or schema_version != 1:
            raise PackageError("unsupported registry JSON schema; expected schemaVersion = 1")
        packages = payload.get("packages")
        if not isinstance(packages, list):
            raise PackageError("registry index must contain a packages array")
        base = urllib.parse.urljoin(str(reference), "./") if isinstance(reference, str) else None
        records: dict[str, list[dict]] = {}
        for package in packages:
            if not isinstance(package, dict) or not isinstance(package.get("name"), str):
                raise PackageError("registry package entries need a name")
            name = package["name"]
            if not PACKAGE_NAME.fullmatch(name):
                raise PackageError(f"invalid registry package name: {name!r}")
            metadata = package.get("metadata", {})
            metadata_ref = package.get("metadataUrl", metadata if isinstance(metadata, str) else None)
            if metadata_ref:
                location = Path(metadata_ref) if isinstance(reference, Path) else urllib.parse.urljoin(base, str(metadata_ref))
                try:
                    loaded = json.loads(self.read(location).decode("utf-8"))
                    if isinstance(loaded, dict):
                        metadata = loaded
                except PackageError as error:
                    if isinstance(reference, Path) or ("404" not in str(error) and "HTTP Error 404" not in str(error)):
                        raise
                except (UnicodeError, json.JSONDecodeError) as error:
                    raise PackageError(f"invalid package metadata for {name}: {error}") from error
            elif isinstance(reference, Path):
                optional = self.local_root / "packages" / name / "metadata.json"
                if optional.is_file():
                    try:
                        metadata = json.loads(self.read(optional).decode("utf-8"))
                    except (UnicodeError, json.JSONDecodeError) as error:
                        raise PackageError(f"invalid package metadata for {name}: {error}") from error
            elif isinstance(metadata, dict) and not metadata:
                try:
                    loaded = json.loads(self.read(urllib.parse.urljoin(base, f"{name}/metadata.json")).decode("utf-8"))
                    if isinstance(loaded, dict):
                        metadata = loaded
                except PackageError as error:
                    if "404" not in str(error) and "HTTP Error 404" not in str(error):
                        raise
                except (UnicodeError, json.JSONDecodeError) as error:
                    raise PackageError(f"invalid package metadata for {name}: {error}") from error
            versions = package.get("versions")
            if versions is None:
                location = (self.local_root / "packages" / name / "versions.json" if isinstance(reference, Path)
                            else urllib.parse.urljoin(base, f"{name}/versions.json"))
                try:
                    version_data = json.loads(self.read(location).decode("utf-8"))
                except (PackageError, UnicodeError, json.JSONDecodeError) as error:
                    raise PackageError(f"cannot read versions for {name}: {error}") from error
                versions = version_data.get("versions") if isinstance(version_data, dict) else version_data
            if not isinstance(versions, list):
                raise PackageError(f"versions for {name} must be an array")
            for item in versions:
                entry = {"version": item} if isinstance(item, str) else item
                if not isinstance(entry, dict) or not isinstance(entry.get("version"), str):
                    raise PackageError(f"invalid version entry for {name}")
                manifest_ref = entry.get("manifest")
                if not manifest_ref:
                    manifest_ref = (f"packages/{name}/{entry['version']}/manifest.json" if isinstance(reference, Path)
                                    else f"{name}/{entry['version']}/manifest.json")
                if isinstance(reference, Path):
                    manifest_location: str | Path = Path(manifest_ref)
                else:
                    manifest_location = urllib.parse.urljoin(base, str(manifest_ref))
                try:
                    details = json.loads(self.read(manifest_location).decode("utf-8"))
                except (UnicodeError, json.JSONDecodeError) as error:
                    raise PackageError(f"invalid release manifest for {name}@{entry['version']}: {error}") from error
                if not isinstance(details, dict):
                    raise PackageError(f"invalid release manifest for {name}@{entry['version']}")
                if type(details.get("schemaVersion")) is not int or details.get("schemaVersion") != 1:
                    raise PackageError(f"unsupported release manifest schema for {name}@{entry['version']}")
                if details.get("name", name) != name or details.get("version") != entry["version"]:
                    raise PackageError(f"release manifest identity mismatch for {name}@{entry['version']}")
                archive = details.get("downloadUrl", details.get("archive", details.get("download")))
                checksum = details.get("sha256", details.get("checksum", ""))
                if not archive and details.get("archivePath"):
                    archive = str(details["archivePath"])
                self._validate_release(name, entry["version"], str(archive or ""), str(checksum))
                if isinstance(reference, Path):
                    if urllib.parse.urlparse(str(archive)).scheme == "":
                        archive = Path(str(archive))
                else:
                    archive = urllib.parse.urljoin(str(manifest_location), str(archive))
                compatibility = details.get("compatibility", {})
                vitte = compatibility.get("vitte", details.get("vitteVersion", details.get("compatibleVitte", ""))) if isinstance(compatibility, dict) else ""
                if isinstance(vitte, list):
                    vitte = list(vitte)
                record = {
                    "name": name, "version": entry["version"], "vitte": vitte,
                    "archive": archive, "sha256": str(checksum).removeprefix("sha256:").lower(),
                    "manifest": details, "metadata": {**details, **(metadata if isinstance(metadata, dict) else {})},
                    "dependencies": details.get("dependencies", {}),
                    "dependenciesKnown": True,
                    "registrySource": str(reference), "recordSource": str(manifest_location),
                }
                if not isinstance(record["dependencies"], dict):
                    raise PackageError(f"dependencies for {name}@{entry['version']} must be an object")
                records.setdefault(name, []).append(record)
        for name in records:
            records[name].sort(key=lambda row: self._sort_key(row["version"]), reverse=True)
        return records

    def records(self) -> dict[str, list[dict]]:
        if self._records is not None:
            return self._records
        modern = self._load_json_index()
        if modern is not None:
            self._records = self._index_records(*modern)
        else:
            self._records = self._load_tsv()
        return self._records

    def archive_bytes(self, record: dict) -> bytes:
        digest = record["sha256"]
        destination = cache_directory() / "downloads" / "sha256" / digest
        if destination.is_file() and not destination.is_symlink():
            if sha256(destination.read_bytes()) == digest:
                return destination.read_bytes()
            destination.unlink()
        if self.local_root is not None:
            reference = record["archive"]
            if isinstance(reference, Path):
                data = self.read(reference, MAX_ARCHIVE_SIZE)
            else:
                parsed = urllib.parse.urlparse(str(reference))
                if parsed.scheme == "file":
                    data = self.read(Path(urllib.request.url2pathname(parsed.path)), MAX_ARCHIVE_SIZE)
                elif parsed.scheme in ("", "local"):
                    data = self.read(Path(str(reference)), MAX_ARCHIVE_SIZE)
                else:
                    raise PackageError("local registry archive must use a registry-relative path")
        else:
            data = self.read(str(record["archive"]), MAX_ARCHIVE_SIZE)
        actual = sha256(data)
        if actual != digest:
            raise PackageError(f"SHA-256 mismatch for {record['name']}@{record['version']}: expected {digest}, got {actual}")
        atomic_write(destination, data)
        return data

    def package_manifest(self, record: dict) -> dict:
        data = self.archive_bytes(record)
        with tempfile.TemporaryDirectory(prefix="vitte-package-inspect-") as temporary:
            stage = Path(temporary)
            extracted = safe_extract(data, stage)
            package_root = find_package_root(extracted)
            manifest_path, manifest = read_package_manifest(package_root)
            if package_identity(manifest) != (record["name"], record["version"]):
                raise PackageError(f"archive manifest identity does not match {record['name']}@{record['version']}")
            if not record["dependenciesKnown"]:
                record = dict(record)
                dependencies = manifest.get("dependencies", {})
                if not isinstance(dependencies, dict):
                    raise PackageError(f"invalid dependencies in {manifest_path}")
                record["dependencies"] = dependencies
            record["archiveManifest"] = manifest
            record["moduleRoot"] = manifest.get("module_root", manifest.get("module-root", "."))
            return record


def safe_archive_path(name: str) -> PurePosixPath:
    normalized = name.replace("\\", "/")
    path = PurePosixPath(normalized)
    if path.is_absolute() or any(part in ("", ".", "..") for part in path.parts) or re.match(r"^[A-Za-z]:", normalized):
        raise PackageError(f"unsafe archive path: {name!r}")
    return path


def safe_extract(data: bytes, destination: Path) -> Path:
    if len(data) > MAX_ARCHIVE_SIZE:
        raise PackageError("package archive exceeds the download size limit")
    destination.mkdir(parents=True, exist_ok=True)
    total, count = 0, 0
    try:
        if zipfile.is_zipfile(io.BytesIO(data)):
            with zipfile.ZipFile(io.BytesIO(data)) as archive:
                for member in archive.infolist():
                    count += 1
                    if count > MAX_ARCHIVE_FILES:
                        raise PackageError("package archive contains too many entries")
                    rel = safe_archive_path(member.filename.rstrip("/")) if member.filename.rstrip("/") else None
                    if rel is None:
                        continue
                    mode = member.external_attr >> 16
                    if stat.S_ISLNK(mode) or (mode and not (stat.S_ISREG(mode) or stat.S_ISDIR(mode))):
                        raise PackageError(f"archive contains a link or special file: {member.filename}")
                    total += member.file_size
                    if total > MAX_EXTRACTED_SIZE:
                        raise PackageError("package archive exceeds the extracted size limit")
                    target = destination.joinpath(*rel.parts)
                    target.parent.mkdir(parents=True, exist_ok=True)
                    if target.exists() or target.is_symlink():
                        raise PackageError(f"archive contains duplicate path: {member.filename}")
                    if member.is_dir():
                        target.mkdir(exist_ok=True)
                    else:
                        with archive.open(member) as source, target.open("xb") as output:
                            shutil.copyfileobj(source, output, length=1024 * 1024)
        else:
            with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as archive:
                for member in archive:
                    count += 1
                    if count > MAX_ARCHIVE_FILES:
                        raise PackageError("package archive contains too many entries")
                    rel = safe_archive_path(member.name)
                    if not (member.isfile() or member.isdir()):
                        raise PackageError(f"archive contains a link or special file: {member.name}")
                    total += member.size if member.isfile() else 0
                    if total > MAX_EXTRACTED_SIZE:
                        raise PackageError("package archive exceeds the extracted size limit")
                    target = destination.joinpath(*rel.parts)
                    target.parent.mkdir(parents=True, exist_ok=True)
                    if target.exists() or target.is_symlink():
                        raise PackageError(f"archive contains duplicate path: {member.name}")
                    if member.isdir():
                        target.mkdir(exist_ok=True)
                    else:
                        extracted = archive.extractfile(member)
                        if extracted is None:
                            raise PackageError(f"cannot read archive member: {member.name}")
                        with extracted, target.open("xb") as output:
                            shutil.copyfileobj(extracted, output, length=1024 * 1024)
                        os.chmod(target, 0o755 if member.mode & 0o111 else 0o644)
    except (tarfile.TarError, zipfile.BadZipFile, OSError) as error:
        if isinstance(error, PackageError):
            raise
        raise PackageError(f"invalid package archive: {error}") from error
    entries = [path for path in destination.iterdir()]
    if len(entries) == 1 and entries[0].is_dir() and not entries[0].is_symlink():
        return entries[0]
    return destination


def find_package_root(extracted: Path) -> Path:
    candidates = [extracted]
    if extracted.is_dir():
        candidates.extend(path for path in extracted.iterdir() if path.is_dir() and not path.is_symlink())
    for candidate in candidates:
        for name in ("vitte.toml", "package.toml", "manifest.toml"):
            if (candidate / name).is_file() and not (candidate / name).is_symlink():
                return candidate
    raise PackageError("archive has no vitte.toml, package.toml, or manifest.toml")


def read_package_manifest(package_root: Path) -> tuple[Path, dict]:
    for name in ("vitte.toml", "package.toml", "manifest.toml"):
        path = package_root / name
        if path.is_file() and not path.is_symlink():
            try:
                return path, parse_toml(path.read_text(encoding="utf-8"))
            except (OSError, UnicodeError, ValueError) as error:
                raise PackageError(f"invalid package manifest {path}: {error}") from error
    raise PackageError(f"package manifest not found under {package_root}")


def package_identity(manifest: dict) -> tuple[str | None, str | None]:
    package = manifest.get("package", {})
    if not isinstance(package, dict):
        package = {}
    return (manifest.get("name", package.get("name")), manifest.get("version", package.get("version")))


def package_dependencies(manifest: dict) -> dict[str, str]:
    package = manifest.get("package", {})
    if not isinstance(package, dict):
        package = {}
    dependencies = manifest.get("dependencies", package.get("dependencies", {}))
    if not isinstance(dependencies, dict):
        return {}
    result = {}
    for name, constraint in dependencies.items():
        if not PACKAGE_NAME.fullmatch(name) or not isinstance(constraint, str):
            raise PackageError(f"invalid dependency declaration: {name!r} = {constraint!r}")
        result[name] = constraint
    return result


def manifest_dependencies(root: Path, include_dev: bool = True) -> tuple[Path, dict[str, str], dict[str, str]]:
    path = root / "vitte.toml"
    if not path.is_file() or path.is_symlink():
        raise PackageError("no regular vitte.toml found; run `vitte init` first")
    try:
        data = parse_toml(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, ValueError) as error:
        raise PackageError(f"invalid vitte.toml: {error}") from error
    regular = data.get("dependencies", {})
    development = data.get("dev-dependencies", data.get("dev_dependencies", {}))
    if not isinstance(regular, dict) or not isinstance(development, dict):
        raise PackageError("[dependencies] and [dev-dependencies] must be tables")
    for table in (regular, development):
        for name, constraint in table.items():
            if not PACKAGE_NAME.fullmatch(name) or not isinstance(constraint, str):
                raise PackageError(f"invalid dependency declaration: {name!r} = {constraint!r}")
    return path, regular, development if include_dev else {}


def update_project_dependency(manifest_path: Path, name: str, constraint: str | None, dev: bool) -> None:
    if manifest_path.is_symlink() or manifest_path.parent.is_symlink():
        raise PackageError("refusing to edit a symlinked project manifest")
    text = manifest_path.read_text(encoding="utf-8")
    table_name = "dev-dependencies" if dev else "dependencies"
    lines = text.splitlines()
    header_re = re.compile(r"^\[" + re.escape(table_name) + r"\]\s*(?:#.*)?$")
    any_header = re.compile(r"^\[[^]]+\]\s*(?:#.*)?$")
    start = next((i for i, line in enumerate(lines) if header_re.match(line.strip())), None)
    if start is None:
        if constraint is None:
            return
        if lines and lines[-1].strip():
            lines.append("")
        lines.extend((f"[{table_name}]", f"{name} = {quote_toml(constraint)}"))
    else:
        end = next((i for i in range(start + 1, len(lines)) if any_header.match(lines[i].strip())), len(lines))
        found = False
        updated = []
        for line in lines[start + 1:end]:
            assignment = re.match(r"^\s*([A-Za-z0-9_-]+)\s*=", line)
            if assignment and assignment.group(1) == name:
                found = True
                if constraint is not None:
                    updated.append(f"{name} = {quote_toml(constraint)}")
            else:
                updated.append(line)
        if constraint is not None and not found:
            updated.append(f"{name} = {quote_toml(constraint)}")
        lines = lines[:start + 1] + updated + lines[end:]
    atomic_write(manifest_path, ("\n".join(lines).rstrip() + "\n").encode("utf-8"))


def get_vitte_version(project_root: Path) -> str:
    override = os.environ.get("VITTE_PACKAGE_TEST_COMPILER_VERSION")
    if override:
        return override
    root = Path(os.environ.get("VITTE_ROOT", project_root)).expanduser()
    for candidate in (root / "VERSION", root / "lib/vitte/VERSION", project_root / "VERSION"):
        if candidate.is_file() and not candidate.is_symlink():
            return candidate.read_text(encoding="utf-8").strip()
    return "unknown"


def is_compatible(record: dict, current: str) -> bool:
    required = record.get("vitte", "")
    if isinstance(required, list):
        return current in required
    if not isinstance(required, str) or not required:
        return False
    if parse_semver(current):
        return version_satisfies(current, required)
    return current == required


def project_cache(root: Path) -> Path:
    path = root / ".vitte"
    if path.is_symlink():
        raise PackageError("refusing symlinked .vitte directory")
    return path


def read_lock(root: Path) -> dict | None:
    path = root / "vitte.lock"
    if not path.exists():
        return None
    if path.is_symlink():
        raise PackageError("refusing symlinked vitte.lock")
    try:
        data = parse_toml(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, ValueError) as error:
        raise PackageError(f"invalid vitte.lock: {error}") from error
    if data.get("version") != 1 or not isinstance(data.get("package", []), list):
        raise PackageError("unsupported vitte.lock schema; expected version = 1 and [[package]] entries")
    return data


def lock_dependencies(data: dict | None) -> tuple[dict[str, str], dict[str, str]]:
    if not data:
        return {}, {}
    regular = data.get("project-dependencies", [])
    development = data.get("project-dev-dependencies", [])
    def decode(records):
        result = {}
        if not isinstance(records, list):
            return result
        for record in records:
            if isinstance(record, str) and "=" in record:
                name, value = record.split("=", 1)
                result[name] = value
        return result
    return decode(regular), decode(development)


def render_lock(records: dict[str, dict], regular: dict[str, str], development: dict[str, str], registry: str) -> bytes:
    lines = ["version = 1", f"registry = {quote_toml(registry)}"]
    lines.append("project-dependencies = " + toml_scalar([f"{name}={regular[name]}" for name in sorted(regular)]))
    lines.append("project-dev-dependencies = " + toml_scalar([f"{name}={development[name]}" for name in sorted(development)]))
    for name in sorted(records):
        record = records[name]
        lines.extend(("", "[[package]]", f"name = {quote_toml(name)}", f"version = {quote_toml(record['version'])}",
                      f"source = {quote_toml(str(record.get('archive', '')))}", f"checksum = {quote_toml('sha256:' + record['sha256'])}",
                      f"vitte = {toml_scalar(record.get('vitte', ''))}"))
        deps = record.get("dependencies", {})
        if isinstance(deps, dict):
            dependencies = [f"{dep}@{deps[dep]}" for dep in sorted(deps)]
        elif isinstance(deps, list):
            dependencies = deps
        else:
            dependencies = []
        lines.append("dependencies = " + toml_scalar(dependencies))
    return ("\n".join(lines) + "\n").encode("utf-8")


def write_lock(root: Path, records: dict[str, dict], regular: dict[str, str], development: dict[str, str], registry: str) -> None:
    atomic_write(root / "vitte.lock", render_lock(records, regular, development, registry))


def reserved_packages(root: Path) -> set[str]:
    runtime = Path(os.environ.get("VITTE_ROOT", root)).expanduser()
    for candidate in (runtime / "package", runtime / "lib/vitte/package", root / "package"):
        if candidate.is_dir() and not candidate.is_symlink():
            return {path.name for path in candidate.iterdir() if path.is_dir() and not path.is_symlink()}
    return {"core", "io", "math", "string", "mem", "array", "fs", "os", "time"}


def check_package_name(name: str, root: Path) -> None:
    if not PACKAGE_NAME.fullmatch(name):
        raise PackageError(f"invalid package name {name!r}; use lowercase ASCII letters, digits, _ or -")
    if name in reserved_packages(root):
        raise PackageError(f"{name!r} is reserved by the installed Vitte standard library")


def requirements_for(root: Path, include_dev: bool = True) -> tuple[Path, dict[str, str], dict[str, str]]:
    manifest_path, regular, development = manifest_dependencies(root, include_dev)
    conflicts = set(regular) & set(development)
    if conflicts:
        name = sorted(conflicts)[0]
        raise PackageError(f"dependency {name!r} appears in both [dependencies] and [dev-dependencies]")
    for name in (*regular, *development):
        check_package_name(name, root)
    return manifest_path, regular, development


def load_records(registry: Registry, current_version: str) -> dict[str, list[dict]]:
    records = registry.records()
    for name, versions in records.items():
        for record in versions:
            if not is_compatible(record, current_version):
                record["incompatible"] = True
    return records


def choose_release(registry: Registry, records: dict[str, list[dict]], name: str, constraint: str,
                   current_version: str, offline: bool) -> dict:
    releases = records.get(name)
    if not releases:
        raise PackageError(f"package not found in registry: {name}")
    for record in releases:
        if record.get("incompatible") or not is_compatible(record, current_version):
            continue
        if not version_satisfies(record["version"], constraint):
            continue
        verified = registry.package_manifest(record)
        module_root = verified.get("moduleRoot", ".")
        if not isinstance(module_root, str) or module_root.startswith("/") or ".." in Path(module_root).parts:
            raise PackageError(f"unsafe module_root in {name}@{record['version']}")
        return verified
    available = ", ".join(record["version"] for record in releases) or "none"
    if any(version_satisfies(record["version"], constraint) for record in releases):
        raise PackageError(f"no compatible release of {name} for Vitte {current_version}; registry versions: {available}")
    raise PackageError(f"no release of {name} satisfies {constraint!r}; registry versions: {available}")


def resolve(registry: Registry, regular: dict[str, str], development: dict[str, str], current_version: str) -> dict[str, dict]:
    all_requirements = dict(regular)
    all_requirements.update(development)
    records = load_records(registry, current_version)
    if not all_requirements:
        return {}
    failures: list[str] = []

    def visit(assignments: dict[str, dict], requirements: dict[str, list[tuple[str, str]]], edges: dict[str, dict[str, str]]):
        for name, selected in assignments.items():
            if any(not version_satisfies(selected["version"], constraint) for constraint, _ in requirements.get(name, [])):
                causes = ", ".join(f"{source} requires {name} {constraint}" for constraint, source in requirements.get(name, []))
                failures.append(f"version conflict for {name}: {causes}; selected {selected['version']}")
                return None
        unresolved = sorted(name for name in requirements if name not in assignments)
        if not unresolved:
            return assignments, edges
        name = unresolved[0]
        candidates = records.get(name, [])
        all_specs = requirements[name]
        compatible = [r for r in candidates if is_compatible(r, current_version)]
        matching = [r for r in compatible if all(version_satisfies(r["version"], c) for c, _ in all_specs)]
        version_matches = [r for r in candidates if all(version_satisfies(r["version"], c) for c, _ in all_specs)]
        if not matching and version_matches and not compatible:
            failures.append(f"no compatible release of {name} for Vitte {current_version}; registry versions: {', '.join(r['version'] for r in version_matches)}")
        elif not matching and candidates:
            causes = ", ".join(f"{source} requires {name} {constraint}" for constraint, source in all_specs)
            failures.append(f"version conflict for {name}: {causes}; published versions: {', '.join(r['version'] for r in candidates)}")
        for candidate in matching:
            try:
                candidate = registry.package_manifest(candidate)
            except PackageError as error:
                failures.append(str(error))
                continue
            dependencies = candidate.get("dependencies", {})
            if not isinstance(dependencies, dict):
                failures.append(f"invalid dependencies in {name}@{candidate['version']}")
                continue
            next_assignments = dict(assignments)
            next_assignments[name] = candidate
            next_requirements = {key: list(value) for key, value in requirements.items()}
            next_edges = {key: dict(value) for key, value in edges.items()}
            next_edges[name] = {}
            invalid = False
            for dep, constraint in sorted(dependencies.items()):
                if not PACKAGE_NAME.fullmatch(dep) or not isinstance(constraint, str):
                    failures.append(f"invalid dependency in {name}@{candidate['version']}: {dep!r}")
                    invalid = True
                    break
                if dep == name:
                    failures.append(f"dependency cycle: {name} -> {name}")
                    invalid = True
                    break
                next_edges[name][dep] = constraint
                next_requirements.setdefault(dep, []).append((constraint, name))
            if invalid:
                continue
            result = visit(next_assignments, next_requirements, next_edges)
            if result:
                return result
        return None

    requirements = {name: [(constraint, "project") ] for name, constraint in sorted(all_requirements.items())}
    resolved = visit({}, requirements, {})
    if not resolved:
        if failures:
            raise PackageError(f"dependency resolution failed: {failures[-1]}")
        for name, specs in requirements.items():
            matching_versions = [r["version"] for r in records.get(name, []) if all(version_satisfies(r["version"], c) for c, _ in specs)]
            if matching_versions:
                causes = ", ".join(f"{source} requires {name} {spec}" for spec, source in specs)
                raise PackageError(f"version conflict for {name}: {causes}; published versions: {', '.join(matching_versions)}")
        cause = ", ".join(f"{name} {constraint}" for name, constraint in sorted(all_requirements.items()))
        raise PackageError(f"no compatible dependency solution for {cause}")
    assignments, edges = resolved
    if has_cycle(edges):
        cycle = " -> ".join(find_cycle(edges))
        raise PackageError(f"dependency cycle: {cycle}")
    for name, record in assignments.items():
        record["dependencies"] = edges.get(name, {})
    return assignments


def has_cycle(edges: dict[str, dict[str, str]]) -> bool:
    return bool(find_cycle(edges))


def find_cycle(edges: dict[str, dict[str, str]]) -> list[str]:
    visiting: list[str] = []
    visited: set[str] = set()
    def walk(name: str):
        if name in visiting:
            return visiting[visiting.index(name):] + [name]
        if name in visited:
            return []
        visiting.append(name)
        for child in sorted(edges.get(name, {})):
            cycle = walk(child)
            if cycle:
                return cycle
        visiting.pop()
        visited.add(name)
        return []
    for name in sorted(edges):
        cycle = walk(name)
        if cycle:
            return cycle
    return []


def read_installed(root: Path) -> dict:
    path = project_cache(root) / "installed.json"
    if not path.exists():
        return {"schemaVersion": 1, "packages": {}}
    if path.is_symlink():
        raise PackageError("refusing symlinked .vitte/installed.json")
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        raise PackageError(f"invalid installed package manifest: {error}") from error
    if data.get("schemaVersion") != 1 or not isinstance(data.get("packages"), dict):
        raise PackageError("unsupported .vitte/installed.json schema")
    return data


def _safe_owned_file(root: Path, relative: str) -> Path:
    candidate_rel = PurePosixPath(relative)
    if candidate_rel.is_absolute() or ".." in candidate_rel.parts or not candidate_rel.parts:
        raise PackageError(f"unsafe installed file record: {relative!r}")
    candidate = root.joinpath(*candidate_rel.parts)
    if candidate.is_symlink():
        raise PackageError(f"refusing symlinked installed file: {candidate}")
    try:
        candidate.resolve(strict=False).relative_to(root.resolve(strict=True))
    except (OSError, ValueError) as error:
        raise PackageError(f"installed file escapes package directory: {candidate}") from error
    return candidate


def remove_owned_package(root: Path, name: str, record: dict) -> list[str]:
    package_dir = root / ".vitte/packages" / name
    if package_dir.is_symlink() or package_dir.parent.is_symlink() or package_dir.parent.parent.is_symlink():
        raise PackageError(f"refusing symlinked installation path for {name}")
    modified = []
    files = record.get("files", [])
    if not isinstance(files, list):
        raise PackageError(f"invalid installed file list for {name}")
    for item in files:
        if not isinstance(item, dict) or not isinstance(item.get("path"), str) or not isinstance(item.get("sha256"), str):
            raise PackageError(f"invalid installed file record for {name}")
        path = _safe_owned_file(package_dir, item["path"])
        if not path.exists():
            continue
        if not path.is_file():
            raise PackageError(f"refusing to remove non-file package content: {path}")
        if sha256(path.read_bytes()) != item["sha256"]:
            modified.append(str(path))
            continue
        path.unlink()
    for directory, _, _ in os.walk(package_dir, topdown=False, followlinks=False):
        current = Path(directory)
        if current.is_symlink():
            continue
        try:
            current.rmdir()
        except OSError:
            pass
    return modified


def installed_files(package_dir: Path) -> list[dict]:
    records = []
    for path in sorted(package_dir.rglob("*")):
        if path.is_symlink():
            raise PackageError(f"refusing symlinked installed package content: {path}")
        if path.is_file():
            records.append({"path": path.relative_to(package_dir).as_posix(), "sha256": sha256(path.read_bytes())})
    return records


def verify_installed_record(package_dir: Path, record: dict, name: str) -> None:
    expected = {item.get("path"): item.get("sha256") for item in record.get("files", []) if isinstance(item, dict)}
    actual = {item["path"]: item["sha256"] for item in installed_files(package_dir)}
    if expected != actual:
        raise PackageError(f"installed package {name} has modified or untracked files; run `vitte repair` after restoring its locked archive")


def install_release(root: Path, record: dict, registry: Registry, installed: dict) -> dict:
    name = record["name"]
    check_package_name(name, root)
    package_base = root / ".vitte/packages"
    metadata_dir = project_cache(root)
    for directory in (metadata_dir, package_base):
        if directory.is_symlink():
            raise PackageError(f"refusing symlinked package directory: {directory}")
    package_base.mkdir(parents=True, exist_ok=True)
    destination = package_base / name
    old = installed["packages"].get(name)
    data = registry.archive_bytes(record)
    with tempfile.TemporaryDirectory(prefix="vitte-package-install-") as temporary:
        stage = Path(temporary)
        extracted = safe_extract(data, stage)
        package_root = find_package_root(extracted)
        manifest_path, manifest = read_package_manifest(package_root)
        identity = package_identity(manifest)
        if identity != (name, record["version"]):
            raise PackageError(f"archive manifest says {identity[0]}@{identity[1]}, expected {name}@{record['version']}")
        module_root_value = record.get("moduleRoot") or manifest.get("module_root", manifest.get("module-root", "."))
        module_root = (package_root / module_root_value).resolve(strict=True)
        try:
            module_root.relative_to(package_root.resolve(strict=True))
        except ValueError as error:
            raise PackageError(f"module_root escapes the archive for {name}") from error
        if module_root.is_symlink() or not module_root.is_dir():
            raise PackageError(f"invalid module_root for {name}: {module_root_value}")
        modules = [path for path in module_root.rglob("*.vitl") if path.is_file() and not path.is_symlink()]
        if not modules:
            raise PackageError(f"{name}@{record['version']} contains no .vitl modules supported by this compiler")
        package_stage = stage / "installed"
        package_stage.mkdir()
        for source in modules:
            relative = source.relative_to(module_root)
            target = package_stage / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
        for filename in ("README.md", "LICENSE", "COPYING", "CHANGELOG.md", "DOCUMENTATION.md"):
            source = package_root / filename
            if source.is_file() and not source.is_symlink():
                shutil.copyfile(source, package_stage / filename)
        source_tree = package_stage / "sources"
        source_tree.mkdir()
        for source in package_root.rglob("*"):
            if source.is_symlink() or source == source_tree or source_tree in source.parents:
                continue
            relative = source.relative_to(package_root)
            if relative.parts[0] in (".git", ".vitte", "build", "target"):
                continue
            target = source_tree / relative
            if source.is_dir():
                target.mkdir(parents=True, exist_ok=True)
            elif source.is_file():
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, target)
        if destination.exists() or destination.is_symlink():
            if not old:
                raise PackageError(f"unmanaged files already exist at {destination}; refusing to overwrite them")
            expected = {item.get("path"): item.get("sha256") for item in old.get("files", []) if isinstance(item, dict)}
            actual = {item["path"]: item["sha256"] for item in installed_files(destination)}
            if expected != actual:
                raise PackageError(f"local modifications or untracked files prevent updating {name}; existing files were preserved")
            backup = Path(tempfile.mkdtemp(prefix=f".{name}.backup-", dir=package_base))
            backup.rmdir()
            destination.rename(backup)
            try:
                package_stage.replace(destination)
            except OSError:
                backup.rename(destination)
                raise
            shutil.rmtree(backup)
        else:
            destination.parent.mkdir(parents=True, exist_ok=True)
            package_stage.replace(destination)
    result = dict(record)
    result["files"] = installed_files(destination)
    result["archive"] = str(result.get("archive", ""))
    result.pop("manifest", None)
    result.pop("archiveManifest", None)
    result.pop("moduleRoot", None)
    return result


def ensure_project_store(root: Path) -> None:
    project_cache(root).mkdir(parents=True, exist_ok=True)
    if (root / ".vitte/packages").is_symlink():
        raise PackageError("refusing symlinked .vitte/packages")


def perform_resolution(root: Path, registry_source: str | None, offline: bool,
                       locked: bool, update_names: set[str] | None = None,
                       update_all: bool = False) -> dict[str, dict]:
    _, regular, development = requirements_for(root)
    lock = read_lock(root)
    locked_regular, locked_dev = lock_dependencies(lock)
    is_fresh = lock is not None and locked_regular == regular and locked_dev == development
    if locked and not is_fresh:
        raise PackageError("--locked refuses to create or change vitte.lock; run `vitte fetch` or `vitte update` first")
    current_version = get_vitte_version(root)
    force_update = update_all or bool(update_names)
    if lock and is_fresh and not force_update:
        installed = read_installed(root)
        records: dict[str, dict] = {}
        complete = True
        for item in lock.get("package", []):
            if not isinstance(item, dict):
                raise PackageError("invalid [[package]] record in vitte.lock")
            name, version = item.get("name"), item.get("version")
            checksum = str(item.get("checksum", "")).removeprefix("sha256:")
            if not isinstance(name, str) or not isinstance(version, str) or not PACKAGE_NAME.fullmatch(name) or not parse_semver(version):
                raise PackageError("invalid package record in vitte.lock")
            if not re.fullmatch(r"[0-9a-f]{64}", checksum):
                raise PackageError(f"invalid checksum in lock for {name}@{version}")
            if not is_compatible({"vitte": item.get("vitte", "")}, current_version):
                raise PackageError(f"locked package {name}@{version} is incompatible with Vitte {current_version}")
            installed_record = installed["packages"].get(name)
            package_dir = root / ".vitte/packages" / name
            if (not installed_record or installed_record.get("version") != version or
                    installed_record.get("sha256") != checksum or not package_dir.is_dir() or package_dir.is_symlink()):
                complete = False
                continue
            verify_installed_record(package_dir, installed_record, name)
            records[name] = {"name": name, "version": version, "archive": item.get("source", ""),
                             "sha256": checksum, "vitte": item.get("vitte", ""),
                             "dependencies": {}, "registrySource": lock.get("registry", OFFICIAL_REGISTRY)}
        if complete:
            return records
        if lock.get("registry") == "local-archive":
            raise PackageError("a locked manual package is missing from the project install; reinstall its archive")
    selected_registry = registry_source or (lock.get("registry") if lock else None)
    registry = Registry(selected_registry, offline)
    if is_fresh and not force_update:
        locked_records = lock.get("package", [])
        records: dict[str, dict] = {}
        for item in locked_records:
            if not isinstance(item, dict):
                raise PackageError("invalid [[package]] record in vitte.lock")
            name, version = item.get("name"), item.get("version")
            if not isinstance(name, str) or not isinstance(version, str) or name in records:
                raise PackageError("invalid or duplicate package record in vitte.lock")
            if not PACKAGE_NAME.fullmatch(name) or not parse_semver(version):
                raise PackageError(f"invalid locked package {name!r}@{version!r}")
            checksum = str(item.get("checksum", "")).removeprefix("sha256:")
            if not re.fullmatch(r"[0-9a-f]{64}", checksum):
                raise PackageError(f"invalid checksum in lock for {name}@{version}")
            records[name] = {"name": name, "version": version, "archive": item.get("source"),
                             "sha256": checksum, "dependencies": {}, "dependenciesKnown": False,
                             "vitte": "", "registrySource": lock.get("registry", OFFICIAL_REGISTRY)}
        # Locked versions are still checked against the current published record and checksum.
        registry_records = load_records(registry, current_version)
        for name, record in records.items():
            published = next((item for item in registry_records.get(name, []) if item["version"] == record["version"]), None)
            if not published or published["sha256"] != record["sha256"]:
                raise PackageError(f"locked package {name}@{record['version']} is missing or its checksum changed in the registry")
            if not is_compatible(published, current_version):
                raise PackageError(f"locked package {name}@{record['version']} is incompatible with Vitte {current_version}")
            # Use the pinned URL/checksum, not a mutable latest pointer.
            record.update(published)
            registry.package_manifest(record)
        resolved = records
    else:
        requirements = dict(regular)
        requirements.update(development)
        if lock and not force_update:
            old = {item.get("name"): item for item in lock.get("package", []) if isinstance(item, dict)}
            for name, item in old.items():
                version = item.get("version")
                if isinstance(name, str) and isinstance(version, str):
                    requirements.setdefault(name, "=" + version)
        elif lock and update_names:
            old = {item.get("name"): item for item in lock.get("package", []) if isinstance(item, dict)}
            for name, item in old.items():
                version = item.get("version")
                if isinstance(name, str) and isinstance(version, str) and name not in update_names:
                    requirements.setdefault(name, "=" + version)
        resolved = resolve(registry, requirements, {}, current_version)
        if locked:
            raise PackageError("--locked refuses to update vitte.lock")
    installed = read_installed(root)
    for name in sorted(resolved):
        record = resolved[name]
        existing = installed["packages"].get(name)
        if existing and existing.get("version") == record["version"] and existing.get("sha256") == record["sha256"]:
            destination = root / ".vitte/packages" / name
            if destination.is_dir() and not destination.is_symlink():
                verify_installed_record(destination, existing, name)
                continue
        installed["packages"][name] = install_release(root, record, registry, installed)
        atomic_write(project_cache(root) / "installed.json", (json.dumps(installed, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))
    atomic_write(project_cache(root) / "installed.json", (json.dumps(installed, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))
    if not (is_fresh and not force_update):
        write_lock(root, resolved, regular, development, registry.source)
    return resolved


def all_roots(update_names, regular, development):
    return set(regular) | set(development) | (update_names or set())


def parse_spec(spec: str) -> tuple[str, str]:
    name, separator, constraint = spec.partition("@")
    if not PACKAGE_NAME.fullmatch(name):
        raise PackageError(f"invalid package specification: {spec!r}")
    return name, (constraint if separator else "*")


def _parse_options(args: list[str], flags: set[str], valued: set[str]) -> tuple[list[str], dict[str, str | bool]]:
    positional, options, index = [], {}, 0
    while index < len(args):
        value = args[index]
        if value in flags:
            options[value] = True
            index += 1
        elif value in valued:
            if index + 1 >= len(args):
                raise PackageError(f"{value} requires a value")
            options[value] = args[index + 1]
            index += 2
        elif value.startswith("--") and "=" in value:
            key, option_value = value.split("=", 1)
            if key not in valued:
                raise PackageError(f"unsupported option: {key}")
            options[key] = option_value
            index += 1
        elif value.startswith("-"):
            raise PackageError(f"unsupported option: {value}")
        else:
            positional.append(value)
            index += 1
    return positional, options


def _registry_option(options: dict, offline: bool) -> Registry:
    return Registry(options.get("--registry"), offline or bool(options.get("--offline")))


def _one_release(registry: Registry, spec: str, current_version: str) -> dict:
    name, constraint = parse_spec(spec)
    records = load_records(registry, current_version)
    return choose_release(registry, records, name, constraint, current_version, registry.offline)


def command_search(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--json"}, {"--registry", "--category", "--author", "--license", "--platform", "--vitte"})
    if len(positional) > 1:
        raise PackageError("usage: vitte search [QUERY] [--category NAME] [--json]")
    registry = _registry_option(options, False)
    records = registry.records()
    query = positional[0].lower() if positional else ""
    results = []
    for name in sorted(records):
        for record in records[name]:
            metadata = record.get("metadata", {})
            def metadata_words(key: str) -> str:
                value = metadata.get(key, "")
                if isinstance(value, str):
                    return value
                if isinstance(value, (list, tuple)):
                    return " ".join(str(item) for item in value)
                return ""

            author_values = metadata.get("authors", [])
            maintainer_values = metadata.get("maintainers", [])
            if isinstance(author_values, str):
                author_values = [author_values]
            elif not isinstance(author_values, (list, tuple)):
                author_values = []
            if isinstance(maintainer_values, str):
                maintainer_values = [maintainer_values]
            elif not isinstance(maintainer_values, (list, tuple)):
                maintainer_values = []
            author_search = " ".join(str(value) for value in (
                metadata.get("author", ""), metadata.get("publisher", ""),
                *author_values, *maintainer_values,
            ))
            haystack = " ".join((name, record["version"], metadata_words("description"),
                                 metadata_words("keywords"), metadata_words("categories"),
                                 metadata_words("publisher"), metadata_words("authors"), metadata_words("maintainers"))).lower()
            if query and query not in haystack:
                continue
            if options.get("--category") and options["--category"].lower() not in [str(item).lower() for item in metadata.get("categories", [])]:
                continue
            if options.get("--author") and options["--author"].lower() not in author_search.lower():
                continue
            if options.get("--license") and options["--license"].lower() not in str(metadata.get("license", "")).lower():
                continue
            if options.get("--platform") and options["--platform"].lower() not in [str(item).lower() for item in metadata.get("platforms", [])]:
                continue
            if options.get("--vitte") and not is_compatible(record, str(options["--vitte"])):
                continue
            entry = {"name": name, "version": record["version"], "description": metadata.get("description"),
                     "license": metadata.get("license"), "compatibleVitte": record.get("vitte"),
                     "source": record.get("recordSource"), "sha256": record["sha256"]}
            for field in ("author", "authors", "maintainers", "publisher", "categories", "platforms",
                          "architectures", "status", "maintenanceStatus", "maintenance_status"):
                if field in metadata:
                    entry[field] = metadata[field]
            results.append(entry)
    if options.get("--json"):
        print(json.dumps(results, indent=2, ensure_ascii=False))
    else:
        if not results:
            print("No packages found in the configured registry.")
        for result in results:
            description = result["description"] or "(description not published in the registry index)"
            print(f"{result['name']} {result['version']}  {description}")
    return 0


def command_download(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--offline"}, {"--registry", "--output"})
    if len(positional) != 1:
        raise PackageError("usage: vitte download NAME[@VERSION] [--output DIRECTORY]")
    registry = _registry_option(options, bool(options.get("--offline")))
    name, constraint = parse_spec(positional[0])
    releases = registry.records().get(name, [])
    matching = [record for record in releases if version_satisfies(record["version"], constraint)]
    if not matching:
        raise PackageError(f"no release of {name} satisfies {constraint!r}")
    current_version = get_vitte_version(root)
    record = next((release for release in matching if is_compatible(release, current_version)), matching[0])
    data = registry.archive_bytes(record)
    output = Path(str(options.get("--output", "."))).expanduser()
    if not output.is_absolute():
        output = root / output
    if output.exists() and not output.is_dir():
        raise PackageError(f"download output is not a directory: {output}")
    output.mkdir(parents=True, exist_ok=True)
    if output.is_symlink():
        raise PackageError(f"refusing symlinked download directory: {output}")
    archive_path = urllib.parse.urlparse(str(record["archive"])).path or str(record["archive"])
    archive_suffix = ".zip" if archive_path.lower().endswith(".zip") else ".tar.gz"
    destination = output / f"{record['name']}-{record['version']}{archive_suffix}"
    atomic_write(destination, data)
    atomic_write(destination.with_suffix(destination.suffix + ".sha256"), (record["sha256"] + "  " + destination.name + "\n").encode("ascii"))
    print(f"Downloaded {record['name']} {record['version']} to {destination}")
    if not is_compatible(record, current_version):
        print(f"Warning: registry does not mark this release compatible with Vitte {current_version}.", file=sys.stderr)
    return 0


def command_info(root: Path, action: str, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--json", "--offline"}, {"--registry"})
    if len(positional) != 1:
        raise PackageError(f"usage: vitte package {action} NAME")
    name = positional[0]
    if not PACKAGE_NAME.fullmatch(name):
        raise PackageError(f"invalid package name: {name!r}")
    registry = _registry_option(options, bool(options.get("--offline")))
    releases = registry.records().get(name, [])
    if not releases:
        raise PackageError(f"package not found in registry: {name}")
    if action == "versions":
        result = [{"version": row["version"], "compatibleVitte": row["vitte"], "sha256": row["sha256"], "source": row["archive"]} for row in releases]
    elif action == "dependencies":
        selected = releases[0]
        selected = registry.package_manifest(selected)
        result = selected.get("dependencies", {})
    elif action == "docs":
        selected = releases[0]
        result = selected.get("metadata", {}).get("documentation", selected.get("metadata", {}).get("docs"))
    else:
        selected = releases[0]
        metadata = selected.get("metadata", {})
        result = {"name": name, "version": selected["version"], "description": metadata.get("description"),
                  "author": metadata.get("author", metadata.get("authors")),
                  "authors": metadata.get("authors"), "maintainers": metadata.get("maintainers"),
                  "publisher": metadata.get("publisher"), "status": metadata.get("status"),
                  "maintenanceStatus": metadata.get("maintenanceStatus", metadata.get("maintenance_status")),
                  "categories": metadata.get("categories"), "platforms": metadata.get("platforms"),
                  "architectures": metadata.get("architectures"),
                  "publishedAt": metadata.get("publishedAt", metadata.get("published_at")),
                  "updatedAt": metadata.get("updatedAt", metadata.get("updated_at")),
                  "archiveSizeBytes": metadata.get("archiveSizeBytes", metadata.get("archive_size_bytes")),
                  "license": metadata.get("license"),
                  "dependencies": selected.get("dependencies", {}), "compatibleVitte": selected["vitte"],
                  "url": metadata.get("documentation", metadata.get("homepage")),
                  "archive": str(selected["archive"]), "sha256": selected["sha256"],
                  "metadataAvailable": sorted(metadata)}
    if options.get("--json"):
        print(json.dumps(result, indent=2, ensure_ascii=False))
    elif action == "versions":
        for item in result:
            print(f"{item['version']}  Vitte {item['compatibleVitte']}  sha256:{item['sha256']}")
    elif action == "dependencies":
        if result:
            for dependency, constraint in sorted(result.items()):
                print(f"{dependency} {constraint}")
        else:
            print("No package dependencies are declared.")
    elif action == "docs":
        print(result or "No documentation URL is published for this package.")
    else:
        for key, value in result.items():
            if value not in (None, "", {}):
                print(f"{key}: {value}")
    return 0


def parse_cli_spec(spec: str) -> tuple[str, str]:
    name, constraint = parse_spec(spec)
    if constraint == "latest":
        constraint = "*"
    if constraint != "*" and not version_satisfies("0.0.0", constraint):
        # Validate syntax separately; constraints are still allowed to reject 0.0.0.
        if constraint[0] not in "^~<>=0123456789":
            raise PackageError(f"invalid version constraint: {constraint!r}")
    if constraint not in ("*",) and not re.fullmatch(r"(?:\^|~)?[0-9A-Za-z.+-]+(?:\s*,\s*(?:>=|<=|>|<|==|=)?[0-9A-Za-z.+-]+)*", constraint):
        raise PackageError(f"invalid version constraint: {constraint!r}")
    return name, constraint


def command_add(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--dev", "--offline"}, {"--registry", "--version", "--archive", "--sha256"})
    dev = bool(options.get("--dev"))
    if options.get("--archive"):
        if positional:
            raise PackageError("vitte add --archive accepts no package name")
        return install_manual_archive(root, Path(str(options["--archive"])), options.get("--sha256"), bool(options.get("--dev")))
    if len(positional) != 1:
        raise PackageError("usage: vitte add NAME[@VERSION] [--dev] | vitte add --archive FILE --sha256 HASH")
    name, constraint = parse_cli_spec(positional[0])
    if options.get("--version"):
        if "@" in positional[0]:
            raise PackageError("choose either NAME@VERSION or --version")
        constraint = parse_cli_spec(f"{name}@{options['--version']}")[1]
    check_package_name(name, root)
    manifest_path, regular, development = requirements_for(root)
    selected_table = development if dev else regular
    other_table = regular if dev else development
    if name in other_table:
        raise PackageError(f"{name!r} is already declared in the other dependency table")
    previous_constraint = selected_table.get(name)
    original_manifest = manifest_path.read_bytes()
    installed_before = set(read_installed(root)["packages"])
    update_project_dependency(manifest_path, name, constraint, dev)
    try:
        resolved = perform_resolution(root, options.get("--registry"), bool(options.get("--offline")), False)
    except (PackageError, OSError, ValueError, KeyError):
        atomic_write(manifest_path, original_manifest)
        current_installed = read_installed(root)
        for installed_name in list(current_installed["packages"]):
            if installed_name not in installed_before:
                remove_owned_package(root, installed_name, current_installed["packages"].pop(installed_name))
        atomic_write(project_cache(root) / "installed.json", (json.dumps(current_installed, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))
        raise
    print(f"Added {name} {resolved[name]['version']} to this project")
    return 0


def install_manual_archive(root: Path, archive: Path, expected_sha: str | None, dev: bool) -> int:
    archive = archive.expanduser().resolve(strict=True)
    if archive.is_symlink() or not archive.is_file():
        raise PackageError("archive must be a regular file, not a symlink")
    if archive.stat().st_size > MAX_ARCHIVE_SIZE:
        raise PackageError("package archive exceeds the download size limit")
    sidecar = archive.with_suffix(archive.suffix + ".sha256")
    trusted = expected_sha
    if not trusted and sidecar.is_file() and not sidecar.is_symlink():
        match = re.match(r"\s*([0-9a-fA-F]{64})(?:\s+\*?[^\r\n]*)?", sidecar.read_text(encoding="utf-8"))
        trusted = match.group(1) if match else None
    if not trusted or not re.fullmatch(r"[0-9a-fA-F]{64}", str(trusted)):
        raise PackageError("manual archives need a trusted SHA-256 via --sha256 or a .sha256 sidecar")
    data = archive.read_bytes()
    actual = sha256(data)
    if actual != str(trusted).lower():
        raise PackageError(f"SHA-256 mismatch: expected {trusted}, got {actual}")
    with tempfile.TemporaryDirectory(prefix="vitte-manual-package-") as temporary:
        extracted = safe_extract(data, Path(temporary))
        package_root = find_package_root(extracted)
        manifest_path, manifest = read_package_manifest(package_root)
        name, version = package_identity(manifest)
        if not isinstance(name, str) or not isinstance(version, str) or not PACKAGE_NAME.fullmatch(name) or not parse_semver(version):
            raise PackageError("manual package manifest needs a valid name and semantic version")
        check_package_name(name, root)
        deps = package_dependencies(manifest)
        module_root = manifest.get("module_root", manifest.get("module-root", "."))
        module_path = (package_root / str(module_root)).resolve(strict=True)
        module_path.relative_to(package_root.resolve(strict=True))
        if not any(path.is_file() and path.suffix == ".vitl" and not path.is_symlink() for path in module_path.rglob("*.vitl")):
            raise PackageError("archive has no importable .vitl modules for this compiler")
    if deps:
        raise PackageError("manual archive dependencies are not resolved automatically; add them from the registry first")
    manifest_path, regular, development = requirements_for(root)
    existing = development if dev else regular
    other = regular if dev else development
    if name in other:
        raise PackageError(f"{name!r} is already declared in the other dependency table")
    update_project_dependency(manifest_path, name, version, dev)
    # Manual archive installs are local-only and recorded under the exact version.
    existing[name] = version
    installed = read_installed(root)
    fake = {"name": name, "version": version, "archive": str(archive), "sha256": actual,
            "vitte": get_vitte_version(root), "dependencies": deps, "dependenciesKnown": True,
            "moduleRoot": str(module_root), "registrySource": "local-archive"}
    # Package manager local install reuses the already validated archive without using a registry entry.
    release = dict(fake)
    with tempfile.TemporaryDirectory(prefix="vitte-manual-stage-") as temporary:
        extracted = safe_extract(data, Path(temporary))
        package_root = find_package_root(extracted)
        module_path = (package_root / str(module_root)).resolve(strict=True)
        module_path.relative_to(package_root.resolve(strict=True))
        package_stage = Path(temporary) / "installed"
        package_stage.mkdir()
        for source in module_path.rglob("*.vitl"):
            if source.is_symlink() or not source.is_file():
                raise PackageError(f"unsafe module file: {source}")
            target = package_stage / source.relative_to(module_path)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
        for filename in ("README.md", "LICENSE", "COPYING", "CHANGELOG.md", "DOCUMENTATION.md"):
            source = package_root / filename
            if source.is_file() and not source.is_symlink():
                shutil.copyfile(source, package_stage / filename)
        source_tree = package_stage / "sources"
        source_tree.mkdir()
        for source in package_root.rglob("*"):
            if source.is_symlink() or source == source_tree or source_tree in source.parents:
                continue
            target = source_tree / source.relative_to(package_root)
            if source.is_dir():
                target.mkdir(parents=True, exist_ok=True)
            elif source.is_file():
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, target)
        destination = root / ".vitte/packages" / name
        if destination.exists() or destination.is_symlink():
            raise PackageError(f"files already exist at {destination}; refusing to overwrite")
        destination.parent.mkdir(parents=True, exist_ok=True)
        package_stage.replace(destination)
    installed["packages"][name] = dict(release, files=installed_files(destination))
    atomic_write(project_cache(root) / "installed.json", (json.dumps(installed, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))
    lock = read_lock(root) or {"package": []}
    # Manual archives do not claim a registry source; lock exact local source and digest.
    records = {item["name"]: item for item in lock.get("package", []) if isinstance(item, dict) and isinstance(item.get("name"), str)}
    records[name] = release
    write_lock(root, records, regular, development, "local-archive")
    print(f"Installed {name} {version} from {archive}")
    return 0


def command_remove(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--dev"}, set())
    if len(positional) != 1:
        raise PackageError("usage: vitte remove NAME")
    name = positional[0]
    if not PACKAGE_NAME.fullmatch(name):
        raise PackageError(f"invalid package name: {name!r}")
    manifest_path, regular, development = requirements_for(root)
    if name not in regular and name not in development:
        raise PackageError(f"{name!r} is not a project dependency")
    dev = name in development
    update_project_dependency(manifest_path, name, None, dev)
    lock = read_lock(root)
    _, regular, development = requirements_for(root)
    remaining = set(regular) | set(development)
    installed = read_installed(root)
    # Keep packages still reachable from a direct dependency; remove only files
    # recorded by the installer and preserve anything edited or untracked.
    lock_records = {item.get("name"): item for item in (lock or {}).get("package", []) if isinstance(item, dict)}
    graph = {name_: item.get("dependencies", []) for name_, item in lock_records.items()}
    keep = set(remaining)
    todo = list(remaining)
    while todo:
        parent = todo.pop()
        for dependency in graph.get(parent, []):
            dep_name = dependency.split("@", 1)[0] if isinstance(dependency, str) else None
            if dep_name and dep_name in lock_records and dep_name not in keep:
                keep.add(dep_name)
                todo.append(dep_name)
    for installed_name in list(installed["packages"]):
        if installed_name not in keep:
            modified = remove_owned_package(root, installed_name, installed["packages"].pop(installed_name))
            leftover = root / ".vitte/packages" / installed_name
            if leftover.exists():
                orphan_parent = project_cache(root) / "orphaned-packages"
                if orphan_parent.is_symlink():
                    raise PackageError(f"refusing symlinked orphan directory: {orphan_parent}")
                orphan_parent.mkdir(parents=True, exist_ok=True)
                destination = orphan_parent / installed_name
                suffix = 1
                while destination.exists() or destination.is_symlink():
                    destination = orphan_parent / f"{installed_name}-{suffix}"
                    suffix += 1
                leftover.rename(destination)
                print(f"Preserved edited or untracked files under {destination}")
    if remaining:
        selected = {pkg: lock_records[pkg] for pkg in sorted(keep) if pkg in lock_records}
        converted = {pkg: dict(record,
                               sha256=str(record.get("checksum", "")).removeprefix("sha256:"),
                               archive=record.get("source", ""))
                     for pkg, record in selected.items()}
        atomic_write(root / "vitte.lock", render_lock(converted, regular, development,
                                                       str((lock or {}).get("registry", OFFICIAL_REGISTRY))))
    else:
        lock_path = root / "vitte.lock"
        if lock_path.exists() and not lock_path.is_symlink():
            lock_path.unlink()
    atomic_write(project_cache(root) / "installed.json", (json.dumps(installed, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))
    print(f"Removed {name} from this project")
    return 0


def command_fetch(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--locked", "--offline"}, {"--registry"})
    if positional:
        raise PackageError("usage: vitte fetch [--locked] [--offline]")
    resolved = perform_resolution(root, options.get("--registry"), bool(options.get("--offline")), bool(options.get("--locked")))
    for name in sorted(resolved):
        print(f"Fetched {name} {resolved[name]['version']}")
    if not resolved:
        print("No external packages are declared.")
    return 0


def command_update(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--offline"}, {"--registry"})
    if len(positional) > 1:
        raise PackageError("usage: vitte update [NAME] [--offline]")
    names = {positional[0]} if positional else None
    _, regular, development = requirements_for(root)
    roots = set(regular) | set(development)
    if names and not names <= roots:
        raise PackageError(f"{next(iter(names - roots))!r} is not a direct project dependency")
    resolved = perform_resolution(root, options.get("--registry"), bool(options.get("--offline")), False,
                                  names, update_all=names is None)
    for name in sorted(resolved):
        print(f"Updated {name} to {resolved[name]['version']}")
    return 0


def command_tree(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--json"}, {"--registry"})
    if positional:
        raise PackageError("usage: vitte tree [--json]")
    lock = read_lock(root)
    if lock is None:
        print("No vitte.lock found; run `vitte fetch`.")
        return 0
    packages = {item["name"]: item for item in lock.get("package", []) if isinstance(item, dict) and "name" in item}
    roots = sorted(set(lock_dependencies(lock)[0]) | set(lock_dependencies(lock)[1]))
    def children(name, depth, ancestors):
        item = packages.get(name)
        if not item:
            return {"name": name, "missingFromLock": True}
        node = {"name": name, "version": item.get("version"), "dependencies": []}
        if name in ancestors:
            node["cycle"] = True
            return node
        raw = item.get("dependencies", [])
        for dependency in raw if isinstance(raw, list) else []:
            if isinstance(dependency, str):
                dep_name, _, constraint = dependency.partition("@")
                child = children(dep_name, depth + 1, ancestors | {name})
                child["constraint"] = constraint
                node["dependencies"].append(child)
        return node
    tree = [children(name, 0, set()) for name in roots]
    if options.get("--json"):
        print(json.dumps(tree, indent=2))
    else:
        def display(node, prefix=""):
            version = f" {node.get('version')}" if node.get("version") else ""
            suffix = " (cycle)" if node.get("cycle") else " (missing from lock)" if node.get("missingFromLock") else ""
            print(f"{prefix}{node['name']}{version}{suffix}")
            for child in node.get("dependencies", []):
                display(child, prefix + "  ")
        for node in tree:
            display(node)
    return 0


def command_outdated(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--json", "--offline"}, {"--registry"})
    if positional:
        raise PackageError("usage: vitte outdated")
    _, regular, development = requirements_for(root)
    lock = read_lock(root)
    locked = {item.get("name"): item.get("version") for item in (lock or {}).get("package", []) if isinstance(item, dict)}
    registry = _registry_option(options, bool(options.get("--offline")))
    available = registry.records()
    result = []
    for name, constraint in sorted({**regular, **development}.items()):
        versions = [item["version"] for item in available.get(name, []) if version_satisfies(item["version"], constraint) and is_compatible(item, get_vitte_version(root))]
        latest = versions[0] if versions else None
        current = locked.get(name)
        if latest and latest != current:
            result.append({"name": name, "current": current, "latest": latest, "constraint": constraint})
    if options.get("--json"):
        print(json.dumps(result, indent=2))
    elif result:
        for item in result:
            print(f"{item['name']}: {item['current'] or 'not locked'} -> {item['latest']} (constraint {item['constraint']})")
    else:
        print("All locked packages are up to date.")
    return 0


def command_package_init(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, set(), set())
    if len(positional) > 1:
        raise PackageError("usage: vitte package init [NAME]")
    if positional:
        name = positional[0]
        if not PACKAGE_NAME.fullmatch(name):
            raise PackageError(f"invalid package name: {name!r}")
        destination = root / name
        if destination.exists():
            raise PackageError(f"destination already exists: {destination}")
        destination.mkdir()
        package_dir = destination / "package" / name
        package_dir.mkdir(parents=True)
        (destination / "vitte.toml").write_text(
            "schema-version = 1\n\n[package]\n" + f"name = {quote_toml(name)}\nversion = \"0.1.0\"\ntype = \"lib\"\n"
            "description = \"\"\nlicense = \"\"\nmodule-root = \"package/" + name + "\"\n\n[build]\nentry = \"package/" + name + "/lib.vitl\"\n",
            encoding="utf-8")
        (package_dir / "lib.vitl").write_text("proc package_version() -> i32\n    return 1\n", encoding="utf-8")
        (destination / "README.md").write_text(f"# {name}\n\nVitte library package.\n", encoding="utf-8")
        print(f"Created package scaffold in {destination}")
        return 0
    if (root / "vitte.toml").exists():
        raise PackageError("vitte.toml already exists; use `vitte package init NAME` to create a library package")
    raise PackageError("provide a package name: `vitte package init NAME`")


def validate_project_package(root: Path) -> tuple[dict, list[Path]]:
    manifest_path = root / "vitte.toml"
    if not manifest_path.is_file() or manifest_path.is_symlink():
        raise PackageError("package validation needs a regular vitte.toml")
    try:
        manifest = parse_toml(manifest_path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, ValueError) as error:
        raise PackageError(f"invalid vitte.toml: {error}") from error
    package = manifest.get("package", {})
    if not isinstance(package, dict):
        raise PackageError("[package] must be a table")
    name, version = package.get("name"), package.get("version")
    if not isinstance(name, str) or not PACKAGE_NAME.fullmatch(name):
        raise PackageError("[package].name must be a lowercase package name")
    if not isinstance(version, str) or not parse_semver(version):
        raise PackageError("[package].version must follow Semantic Versioning")
    if package.get("type", "lib") != "lib":
        raise PackageError("only library projects can be packed as Vitte packages")
    module_root = package.get("module-root", package.get("module_root", "package/" + name))
    if not isinstance(module_root, str) or Path(module_root).is_absolute() or ".." in Path(module_root).parts:
        raise PackageError("[package].module-root must be a safe project-relative path")
    source_root = (root / module_root).resolve(strict=False)
    try:
        source_root.relative_to(root.resolve(strict=True))
    except (OSError, ValueError) as error:
        raise PackageError("module-root escapes the project") from error
    if source_root.is_symlink() or not source_root.is_dir():
        raise PackageError(f"package module root does not exist: {module_root}")
    source_files = []
    for path in source_root.rglob("*.vitl"):
        if path.is_symlink() or not path.is_file():
            raise PackageError(f"package contains an unsafe module: {path}")
        source_files.append(path)
    if not source_files:
        raise PackageError("package module root contains no .vitl source modules")
    dependencies = package_dependencies(manifest)
    for name_, spec in dependencies.items():
        if not (spec == "*" or parse_semver(spec) or version_satisfies("1.0.0", spec) or re.match(r"^(?:\^|~|>=|<=|>|<|==|=)", spec)):
            raise PackageError(f"invalid dependency constraint for {name_}: {spec}")
    return manifest, source_files


def command_package_pack(root: Path, args: list[str], dry_run: bool = False) -> int:
    positional, options = _parse_options(args, {"--dry-run"}, {"--output"})
    if positional:
        raise PackageError("usage: vitte package pack [--output FILE]")
    manifest, source_files = validate_project_package(root)
    package = manifest["package"]
    name, version = package["name"], package["version"]
    output = Path(str(options.get("--output", root / "dist" / f"{name}-{version}.tar.gz"))).expanduser()
    if not output.is_absolute():
        output = root / output
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.parent.is_symlink() or output.is_symlink():
        raise PackageError(f"refusing symlinked package output: {output}")
    excluded = {".git", ".vitte", "build", "target", "dist", "node_modules", ".cache", "__pycache__"}
    content = io.BytesIO()
    with tarfile.open(fileobj=content, mode="w:gz", format=tarfile.PAX_FORMAT) as archive:
        for path in sorted(root.rglob("*")):
            relative = path.relative_to(root)
            if any(part in excluded or part.startswith(".") for part in relative.parts):
                continue
            if path.is_symlink():
                raise PackageError(f"package contains a symlink: {relative}")
            if path.is_dir():
                continue
            if not path.is_file():
                raise PackageError(f"package contains a special file: {relative}")
            if path.stat().st_size > MAX_EXTRACTED_SIZE:
                raise PackageError(f"package file is too large: {relative}")
            arcname = f"{name}-{version}/{relative.as_posix()}"
            archive.add(path, arcname=arcname, recursive=False)
    data = content.getvalue()
    if len(data) > MAX_ARCHIVE_SIZE:
        raise PackageError("package archive exceeds the download size limit")
    digest = sha256(data)
    if not dry_run:
        atomic_write(output, data)
        atomic_write(output.with_suffix(output.suffix + ".sha256"), (digest + "  " + output.name + "\n").encode("ascii"))
    print(f"Package: {name} {version}")
    print(f"Modules: {len(source_files)} .vitl file(s)")
    print(f"Archive size: {len(data)} bytes")
    print(f"SHA-256: {digest}")
    if not dry_run:
        print(f"Archive: {output}")
    return 0


def command_package(root: Path, args: list[str]) -> int:
    if not args:
        raise PackageError("usage: vitte package init|validate|pack|info|versions|dependencies|docs")
    action, rest = args[0], args[1:]
    if action == "init":
        return command_package_init(root, rest)
    if action == "validate":
        if rest:
            raise PackageError("usage: vitte package validate")
        manifest, modules = validate_project_package(root)
        package = manifest["package"]
        print(f"Valid package {package['name']} {package['version']} ({len(modules)} .vitl module(s))")
        return 0
    if action == "pack":
        return command_package_pack(root, rest)
    if action in ("info", "versions", "dependencies", "docs"):
        return command_info(root, action, rest)
    raise PackageError(f"unknown package action: {action}")


def command_publish(root: Path, args: list[str]) -> int:
    positional, options = _parse_options(args, {"--dry-run"}, {"--registry"})
    if positional:
        raise PackageError("usage: vitte publish [--dry-run]")
    manifest, modules = validate_project_package(root)
    package = manifest["package"]
    if options.get("--dry-run"):
        return command_package_pack(root, ["--dry-run"], dry_run=True)
    artifact = root / "dist" / f"{package['name']}-{package['version']}.tar.gz"
    checksum = artifact.with_suffix(artifact.suffix + ".sha256")
    if not artifact.is_file() or not checksum.is_file():
        command_package_pack(root, [])
    print("The official registry exposes static downloads and has no direct publish API.", file=sys.stderr)
    print(f"Prepared {artifact} and {checksum}; submit the release metadata through the registry repository review workflow.", file=sys.stderr)
    return 2


def command_archive_install(root: Path, record: dict, registry: Registry, installed: dict) -> dict:
    result = install_release(root, record, registry, installed)
    installed["packages"][record["name"]] = result
    return result


def module_path_output(root: Path) -> int:
    installed = read_installed(root)
    package_root = root / ".vitte/packages"
    has_packages = False
    for name, record in sorted(installed["packages"].items()):
        path = package_root / name
        if path.is_dir() and not path.is_symlink():
            verify_installed_record(path, record, name)
            has_packages = True
    print(str(package_root) if has_packages else "")
    return 0


def main(root: Path, args: list[str]) -> int:
    root = root.expanduser().resolve()
    if not args or args[0] in ("-h", "--help", "help"):
        print("Usage: vitte add|remove|update|fetch|download|search|tree|outdated|package|publish ...")
        print("The default source is the static Vitte registry at " + OFFICIAL_REGISTRY)
        return 0
    command, rest = args[0], args[1:]
    try:
        if command in ("add", "install"):
            return command_add(root, rest)
        if command == "download":
            return command_download(root, rest)
        if command == "search":
            return command_search(root, rest)
        if command == "package":
            return command_package(root, rest)
        if command == "remove":
            return command_remove(root, rest)
        if command == "update":
            return command_update(root, rest)
        if command == "fetch":
            return command_fetch(root, rest)
        if command == "tree":
            return command_tree(root, rest)
        if command == "outdated":
            return command_outdated(root, rest)
        if command == "publish":
            return command_publish(root, rest)
        if command == "module-paths":
            if rest:
                raise PackageError("internal command module-paths accepts no arguments")
            return module_path_output(root)
        if command == "has-dependencies":
            if rest:
                raise PackageError("internal command has-dependencies accepts no arguments")
            try:
                _, regular, development = requirements_for(root)
            except PackageError as error:
                if "no regular vitte.toml" in str(error):
                    return 3
                raise
            return 0 if regular or development else 3
        if command == "cache-clean":
            if rest not in ([], ["--dry-run"]):
                raise PackageError("usage: vitte cache-clean [--dry-run]")
            path = cache_directory()
            if rest:
                for name in ("registry", "downloads", "packages", "metadata"):
                    target = path / name
                    if target.exists() or target.is_symlink():
                        if target.is_symlink():
                            raise PackageError(f"refusing symlinked cache entry: {target}")
                        print(target)
                return 0
            for name in ("registry", "downloads", "packages", "metadata"):
                target = path / name
                if target.is_symlink():
                    raise PackageError(f"refusing symlinked cache entry: {target}")
                if target.exists():
                    shutil.rmtree(target)
            print(f"Removed Vitte package cache entries under {path}")
            return 0
        raise PackageError(f"unknown package command: {command}")
    except (PackageError, OSError, ValueError, KeyError) as error:
        print(f"vitte {command}: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main(Path.cwd(), sys.argv[1:]))
