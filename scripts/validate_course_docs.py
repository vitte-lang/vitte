#!/usr/bin/env python3
"""Validate authored HTML course lessons and their Vitte examples.

Course snippets opt in with data-validate="check|reject|run" on <pre>. Accepted
examples are compiled; rejected examples must produce the declared diagnostic;
run examples are built and executed with their declared stdout. Execution is
limited to explicitly marked examples and has a timeout. Coverage counts are
reported separately from instructional quality.
"""

from __future__ import annotations

import argparse
import html
from html.parser import HTMLParser
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import urllib.parse


ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
TARGETS = {
    "absolute-beginner": 50,
    "beginner": 100,
    "intermediate": 120,
    "advanced": 150,
    "expert": 100,
}
EXERCISE_TARGET = 5000
QUIZ_TARGET = 3000
PROJECT_TARGET = 100
ASSESSMENT_TARGET = 50
FINAL_EXAM_TARGET = 5
VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr"}


def front_matter(source: str) -> dict[str, str]:
    if not source.startswith("---\n"):
        return {}
    end = source.find("\n---\n", 4)
    if end < 0:
        return {}
    result: dict[str, str] = {}
    for line in source[4:end].splitlines():
        match = re.match(r"^([A-Za-z0-9_-]+):\s*(.*?)\s*$", line)
        if match:
            result[match.group(1)] = match.group(2).strip().strip("\"'")
    return result


class LessonParser(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.stack: list[str] = []
        self.errors: list[str] = []
        self.ids: set[str] = set()
        self.links: list[str] = []
        self.examples: list[dict[str, str]] = []
        self.exercise_count = 0
        self.quiz_count = 0
        self.project_count = 0
        self.assessment_count = 0
        self.final_exam_count = 0
        self._pre_attrs: dict[str, str] | None = None
        self._pre_is_vitte = False
        self._pre_data: list[str] = []

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        values = {key: value or "" for key, value in attrs}
        if len(values) != len(attrs):
            self.errors.append(f"duplicate attribute on <{tag}>")
        if values.get("id"):
            if values["id"] in self.ids:
                self.errors.append(f"duplicate id #{values['id']}")
            self.ids.add(values["id"])
        if tag in {"a", "link", "script", "img", "source"}:
            for key in ("href", "src"):
                if values.get(key):
                    self.links.append(values[key])
        classes = set(values.get("class", "").split())
        if "data-exercise" in values:
            self.exercise_count += 1
        if tag == "form" and "data-quiz" in values:
            self.quiz_count += 1
        if "data-project" in values:
            self.project_count += 1
        if "data-assessment" in values:
            self.assessment_count += 1
        if "data-final-exam" in values:
            self.final_exam_count += 1
        if tag == "pre":
            if self._pre_attrs is not None:
                self.errors.append("nested <pre> element")
            self._pre_attrs = values
            self._pre_is_vitte = False
            self._pre_data = []
        if tag == "code" and self._pre_attrs is not None:
            code_classes = set(values.get("class", "").split())
            if code_classes & {"language-vit", "language-vitte", "language-vitl"}:
                self._pre_is_vitte = True
        if tag not in VOID:
            self.stack.append(tag)

    def handle_startendtag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        if tag not in VOID:
            self.handle_starttag(tag, attrs)
            self.handle_endtag(tag)

    def handle_endtag(self, tag: str) -> None:
        if tag == "pre" and self._pre_attrs is not None:
            if self._pre_is_vitte and "data-validate" in self._pre_attrs:
                record = dict(self._pre_attrs)
                record["source"] = "".join(self._pre_data).strip("\n")
                self.examples.append(record)
            elif not self._pre_is_vitte and "data-validate" in self._pre_attrs:
                self.errors.append(
                    "<pre data-validate> must contain a code element with a recognized Vitte language class"
                )
            self._pre_attrs = None
            self._pre_data = []
            self._pre_is_vitte = False
        if tag in VOID:
            return
        if tag not in self.stack:
            self.errors.append(f"closing unopened </{tag}>")
            return
        if self.stack[-1] != tag:
            expected = self.stack[-1]
            self.errors.append(f"misnested </{tag}>; expected </{expected}>")
            while self.stack and self.stack[-1] != tag:
                self.stack.pop()
        if self.stack:
            self.stack.pop()

    def handle_data(self, data: str) -> None:
        if self._pre_attrs is not None:
            self._pre_data.append(data)

    def close(self) -> None:
        super().close()
        if self.stack:
            self.errors.append("unclosed elements: " + ", ".join(self.stack[-8:]))


def pages() -> list[tuple[Path, dict[str, str], str]]:
    found = []
    for path in sorted((DOCS / "cours").glob("*.html")):
        source = path.read_text(encoding="utf-8")
        metadata = front_matter(source)
        if metadata.get("course"):
            found.append((path, metadata, source))
    return found


def all_site_routes() -> dict[str, Path]:
    routes: dict[str, Path] = {}
    for path in [*DOCS.rglob("*.html"), *DOCS.rglob("*.md")]:
        if "offline-site" in path.parts:
            continue
        route = front_matter(path.read_text(encoding="utf-8")).get("permalink")
        if route:
            routes[route] = path
    return routes


def route_from_href(href: str) -> str | None:
    if href.startswith("//"):
        return None
    parsed = urllib.parse.urlsplit(href)
    if parsed.scheme.lower() in {"http", "https"} or parsed.netloc:
        return None
    if href.startswith(("mailto:", "tel:", "data:", "javascript:")):
        return None
    if href.startswith("{{"):
        match = re.search(r"['\"](/[^'\"]+)['\"]", href)
        return match.group(1) if match else None
    return href


def resolve_source_route(route: str, source: Path, routes: dict[str, Path]) -> tuple[Path | None, str]:
    parsed = urllib.parse.urlsplit(route)
    route_path = urllib.parse.unquote(parsed.path)
    fragment = urllib.parse.unquote(parsed.fragment)
    if not route_path:
        return source, fragment
    if route_path.startswith("/") and route_path in routes:
        return routes[route_path], fragment
    base = DOCS / route_path.lstrip("/") if route_path.startswith("/") else source.parent / route_path
    candidates = [base]
    if not base.suffix:
        candidates.extend((base / "index.html", base.with_suffix(".html"), base.with_suffix(".md")))
    for candidate in candidates:
        if candidate.is_file():
            return candidate, fragment
    return None, fragment


def validate_example(path: Path, record: dict[str, str], index: int, env: dict[str, str]) -> str | None:
    mode = record.get("data-validate", "").lower()
    if mode not in {"check", "reject", "run"}:
        return f"example {index} has no supported data-validate mode"
    if not record.get("source", "").strip():
        return f"example {index} has empty source"
    diagnostic = record.get("data-diagnostic", "").strip()
    if mode == "reject" and not diagnostic:
        return f"example {index} is missing data-diagnostic for its expected compiler rejection"
    expected_stdout = record.get("data-stdout")
    if mode == "run" and expected_stdout is None:
        return f"example {index} is missing data-stdout for its expected program output"
    with tempfile.TemporaryDirectory(prefix="vitte-course-") as temporary:
        source_path = Path(temporary) / "lesson.vit"
        source_path.write_text(record["source"] + "\n", encoding="utf-8")
        # Every argument is a literal. The temporary source is selected through
        # cwd, so lesson text cannot alter the process command or its options.
        example_env = env
        if mode == "run":
            # Native lesson programs receive only the toolchain paths they need,
            # not credentials or unrelated variables from the validator process.
            example_env = {
                "PATH": env.get("PATH", os.defpath),
                "VITTE_ROOT": str(ROOT),
                "VITTE_PATH": str(ROOT / "package"),
                "VITTEC": str(ROOT / ".bin" / "vittec"),
                "TMPDIR": temporary,
                "TMP": temporary,
                "TEMP": temporary,
                "LANG": "C",
                "LC_ALL": "C",
            }
        command = ["vitte", "--color", "never", "run" if mode == "run" else "check", "lesson.vit"]
        try:
            result = subprocess.run(
                command,
                cwd=temporary,
                env=example_env,
                text=True,
                capture_output=True,
                shell=False,
                timeout=20 if mode == "run" else 10,
            )
        except subprocess.TimeoutExpired:
            return f"example {index} exceeded the {'20-second run' if mode == 'run' else '10-second check'} timeout"
        if mode == "reject":
            if result.returncode == 0:
                return f"example {index} was expected to fail, but vitte check accepted it"
            combined = result.stdout + result.stderr
            if diagnostic not in combined:
                return f"example {index} failed, but expected diagnostic {diagnostic!r} was absent"
            return None
        if mode == "run":
            if result.returncode:
                detail = (result.stdout + result.stderr).strip().replace("\n", " | ")
                return f"example {index} did not run successfully: {detail}"
            actual = result.stdout.replace("\r\n", "\n")
            expected = (expected_stdout or "").replace("\r\n", "\n")
            if actual != expected:
                return f"example {index} stdout mismatch: expected {expected!r}, received {actual!r}"
            return None
        if result.returncode:
            detail = (result.stdout + result.stderr).strip().replace("\n", " | ")
            return f"example {index} did not compile: {detail}"
        return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, help="write a JSON coverage report to this path")
    parser.add_argument("--require-targets", action="store_true", help="fail when requested lesson targets are not reached")
    args = parser.parse_args()
    env = os.environ.copy()
    env.update({"VITTE_ROOT": str(ROOT), "VITTE_PATH": str(ROOT / "package"), "VITTEC": str(ROOT / ".bin" / "vittec")})
    env["PATH"] = str(ROOT / "scripts") + os.pathsep + env.get("PATH", "")
    course_counts = {name: 0 for name in TARGETS}
    exercise_counts = {name: 0 for name in TARGETS}
    quiz_counts = {name: 0 for name in TARGETS}
    examples = 0
    projects = 0
    assessments = 0
    final_exams = 0
    failures: list[str] = []
    report_pages = []
    parsed_pages: dict[Path, LessonParser] = {}

    for path, metadata, source in pages():
        level = metadata["course"]
        if level not in course_counts:
            failures.append(f"{path.relative_to(ROOT)}: unknown course {level!r}")
            continue
        course_counts[level] += 1
        page = LessonParser()
        try:
            page.feed(source[source.find("\n---\n", 4) + 5:])
            page.close()
        except Exception as error:  # HTMLParser is intentionally tolerant, this is a final guard.
            failures.append(f"{path.relative_to(ROOT)}: HTML parse failed: {error}")
        errors_before = len(failures)
        for error in page.errors:
            failures.append(f"{path.relative_to(ROOT)}: {error}")
        route = metadata.get("permalink", "")
        parsed_pages[path] = page
        exercise_counts[level] += page.exercise_count
        quiz_counts[level] += page.quiz_count
        projects += page.project_count
        assessments += page.assessment_count
        final_exams += page.final_exam_count
        for index, record in enumerate(page.examples, 1):
            examples += 1
            error = validate_example(path, record, index, env)
            if error:
                failures.append(f"{path.relative_to(ROOT)}: {error}")
        report_pages.append({
            "title": metadata.get("title", path.stem),
            "course": level,
            "permalink": route,
            "examples": len(page.examples),
            "exercises": page.exercise_count,
            "quizzes": page.quiz_count,
            "htmlErrors": len(failures) - errors_before,
        })

    targets_met = (
        all(course_counts[name] >= target for name, target in TARGETS.items())
        and sum(exercise_counts.values()) >= EXERCISE_TARGET
        and sum(quiz_counts.values()) >= QUIZ_TARGET
        and projects >= PROJECT_TARGET
        and assessments >= ASSESSMENT_TARGET
        and final_exams >= FINAL_EXAM_TARGET
    )

    source_routes = all_site_routes()
    for path in (DOCS / "courses.html", DOCS / "glossary.html"):
        if not path.is_file():
            continue
        source = path.read_text(encoding="utf-8")
        page = LessonParser()
        start = source.find("\n---\n", 4)
        page.feed(source[start + 5:] if start >= 0 else source)
        page.close()
        parsed_pages[path] = page
        for error in page.errors:
            failures.append(f"{path.relative_to(ROOT)}: {error}")

    for path, page in parsed_pages.items():
        for href in page.links:
            route = route_from_href(href)
            if route is None:
                continue
            target, fragment = resolve_source_route(route, path, source_routes)
            if target is None:
                failures.append(f"{path.relative_to(ROOT)}: broken local link {href!r}")
                continue
            if fragment:
                target_parser = parsed_pages.get(target)
                if target_parser is None and target.suffix == ".html":
                    target_parser = LessonParser()
                    target_source = target.read_text(encoding="utf-8")
                    start = target_source.find("\n---\n", 4)
                    target_parser.feed(target_source[start + 5:] if start >= 0 else target_source)
                    target_parser.close()
                if target_parser and fragment not in target_parser.ids:
                    failures.append(f"{path.relative_to(ROOT)}: missing local fragment {fragment!r} in {target.relative_to(ROOT)}")
    report = {
        "lessons": course_counts,
        "lessonTargets": TARGETS,
        "lessonTargetsMet": targets_met,
        "exerciseTarget": EXERCISE_TARGET,
        "quizTarget": QUIZ_TARGET,
        "projectTarget": PROJECT_TARGET,
        "assessmentTarget": ASSESSMENT_TARGET,
        "finalExamTarget": FINAL_EXAM_TARGET,
        "exercises": exercise_counts,
        "quizzes": quiz_counts,
        "projects": projects,
        "assessments": assessments,
        "finalExams": final_exams,
        "validatedVitteExamples": examples,
        "pages": report_pages,
        "failures": failures,
    }
    print("Course lesson coverage:")
    for name in TARGETS:
        print(f"  {name}: {course_counts[name]}/{TARGETS[name]} lessons; {exercise_counts[name]} exercises; {quiz_counts[name]} quizzes")
    print(f"Projects: {projects}/{PROJECT_TARGET}")
    print(f"Intermediate assessments: {assessments}/{ASSESSMENT_TARGET}")
    print(f"Final examinations: {final_exams}/{FINAL_EXAM_TARGET}")
    print(f"Exercises: {sum(exercise_counts.values())}/{EXERCISE_TARGET}")
    print(f"Multiple-choice questions: {sum(quiz_counts.values())}/{QUIZ_TARGET}")
    print(f"Vitte examples validated: {examples}")
    print(f"Failures: {len(failures)}")
    for failure in failures:
        print(f"  {failure}")
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    if args.require_targets and not targets_met:
        print("Requested lesson, exercise, quiz, and project targets have not been met.", file=sys.stderr)
        return 1
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
