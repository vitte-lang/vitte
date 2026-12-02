#!/usr/bin/env python3
"""Keep every audited compiler defect tied to a fixture or release decision."""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
AUDIT = ROOT / "src/docs/compiler_0.1.1_audit.md"
MANIFEST = ROOT / "src/tests/defect_regressions.json"
MAKEFILE = ROOT / "Makefile"
WORKFLOWS = (ROOT / ".github/workflows/ci.yml", ROOT / ".github/workflows/release.yml")
ALLOWED_STATES = {"fixed", "implemented", "partial", "open", "deferred"}


def audited_rows() -> dict[str, tuple[str, str]]:
    result: dict[str, tuple[str, str]] = {}
    pattern = re.compile(r"\|\s*\*\*(C-\d{2})\s*·\s*(P[012])")
    for line in AUDIT.read_text(encoding="utf-8").splitlines():
        match = pattern.search(line)
        if match:
            result[match.group(1)] = (match.group(2), line)
    return result


def make_targets() -> set[str]:
    targets: set[str] = set()
    pattern = re.compile(r"^([A-Za-z0-9_.-]+)\s*:")
    for line in MAKEFILE.read_text(encoding="utf-8").splitlines():
        match = pattern.match(line)
        if match:
            targets.add(match.group(1))
        if line.startswith(".PHONY:"):
            targets.update(line.removeprefix(".PHONY:").split())
    return targets


def validate() -> None:
    audited = audited_rows()
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    if manifest.get("schema") != "org.vitte.defect-regressions.v1":
        raise ValueError(f"{MANIFEST.name} has an unsupported schema")
    defects = manifest.get("defects")
    if not isinstance(defects, dict):
        raise ValueError("defect regression manifest must contain an object")
    missing = sorted(set(audited) - set(defects))
    stale = sorted(set(defects) - set(audited))
    if missing or stale:
        raise ValueError(
            "audit/fixture map differs: "
            f"missing={','.join(missing) or '-'}, stale={','.join(stale) or '-'}"
        )

    targets = make_targets()
    workflow_text = "\n".join(path.read_text(encoding="utf-8") for path in WORKFLOWS)
    workflow_words = set(re.findall(r"[a-z0-9]+", workflow_text.lower()))
    fixed_states = {"fixed", "implemented", "partial", "deferred"}

    for defect_id, (priority, audit_row) in audited.items():
        entry = defects[defect_id]
        if not isinstance(entry, dict):
            raise ValueError(f"{defect_id}: manifest row must be an object")
        state = entry.get("state")
        if state not in ALLOWED_STATES:
            raise ValueError(f"{defect_id}: invalid state {state!r}")
        if priority != entry.get("priority"):
            raise ValueError(f"{defect_id}: priority does not match the audit")

        fixture = entry.get("fixture")
        if state in fixed_states:
            if not isinstance(fixture, str) or not (ROOT / fixture).is_file():
                raise ValueError(f"{defect_id}: fixed behavior needs a fixture file")
        elif fixture not in (None, "-") and not (ROOT / str(fixture)).is_file():
            raise ValueError(f"{defect_id}: reproducer does not exist: {fixture}")

        gate = entry.get("gate")
        if not isinstance(gate, str) or ":" not in gate:
            raise ValueError(f"{defect_id}: gate must be make:<target> or ci:<name>")
        kind, name = gate.split(":", 1)
        if kind == "make":
            if name not in targets:
                raise ValueError(f"{defect_id}: Make gate does not exist: {name}")
        elif kind == "ci":
            if not set(name.lower().split("-")) <= workflow_words:
                raise ValueError(f"{defect_id}: CI gate is not present: {name}")
        else:
            raise ValueError(f"{defect_id}: unknown gate kind {kind!r}")

        follow_up = entry.get("follow_up")
        if not isinstance(follow_up, str) or not re.fullmatch(
            r"https://github\.com/vitte-lang/vitte/issues/\d+", follow_up
        ):
            raise ValueError(f"{defect_id}: follow-up must link a Vitte issue")
        decision = entry.get("decision")
        if not isinstance(decision, str) or not decision.strip():
            raise ValueError(f"{defect_id}: defect needs an explicit decision")
        if follow_up not in audit_row:
            raise ValueError(f"{defect_id}: audit row must link {follow_up}")

    print(
        f"[defect-regressions] mapped {len(audited)} audited defects; "
        "every fixed entry has a fixture and every open P0/P1 has a decision/follow-up"
    )


def main() -> int:
    try:
        validate()
    except (OSError, json.JSONDecodeError, ValueError) as error:
        print(f"[defect-regressions][error] {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
