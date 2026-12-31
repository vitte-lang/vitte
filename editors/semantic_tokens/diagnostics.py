# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Compiler-backed diagnostics for saved files and unsaved editor buffers."""
import os
from pathlib import Path
import re
import subprocess
import tempfile


def compiler_diagnostics(source, path, compiler='vitte', timeout=20):
    path = Path(path)
    directory = path.parent if path.parent.is_dir() else Path.cwd()
    descriptor, temporary = tempfile.mkstemp(prefix='.vitte-editor-', suffix=path.suffix or '.vit', dir=directory)
    try:
        with os.fdopen(descriptor, 'w', encoding='utf-8', newline='') as stream: stream.write(source)
        # The editor adapter parses the stable one-line format; the compiler's
        # default terminal renderer is multiline and intended for humans.
        result = subprocess.run([compiler, 'check', '--diagnostic-format=simple', temporary], cwd=directory, capture_output=True, text=True, timeout=timeout)
        output = result.stdout + ('\n' if result.stdout and result.stderr else '') + result.stderr
        diagnostics = []
        pattern = re.compile(r'^(.*?):([0-9]+):([0-9]+): (error|warning|note|help)(?:\[[^]]+\])?: (.*)$')
        source_lines = source.splitlines()
        for line in output.splitlines():
            match = pattern.match(line)
            if not match: continue
            filename, row, column, severity, message = match.groups()
            if Path(filename).name != Path(temporary).name and Path(filename).resolve() != Path(temporary).resolve(): continue
            line_index = max(0, int(row) - 1)
            code_line = source_lines[line_index] if line_index < len(source_lines) else ''
            utf16_column = len(code_line[:max(0, int(column) - 1)].encode('utf-16-le')) // 2
            start = {'line': line_index, 'character': utf16_column}
            end = {'line': line_index, 'character': utf16_column + 1}
            diagnostics.append({'range': {'start': start, 'end': end}, 'severity': {'error': 1, 'warning': 2, 'note': 3, 'help': 3}[severity], 'source': 'vittec', 'message': message})
        if not diagnostics and result.returncode not in (0, 4):
            raise RuntimeError(output.strip() or 'Compiler check failed without a diagnostic')
        return diagnostics
    finally:
        Path(temporary).unlink(missing_ok=True)
