#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Small dependency-free tests for the infrastructure report/exit semantics."""

import unittest

from run import Suite, apply_expected_failure, classify_returncode, junit_xml


class RunnerClassificationTests(unittest.TestCase):
    def test_exit_statuses_are_not_confused(self):
        self.assertEqual(classify_returncode(0), "PASS")
        self.assertEqual(classify_returncode(1), "FAIL")
        self.assertEqual(classify_returncode(-11), "CRASH")
        self.assertEqual(classify_returncode(139), "CRASH")

    def test_expected_failure_and_unexpected_pass(self):
        self.assertEqual(apply_expected_failure("FAIL", True), "XFAIL")
        self.assertEqual(apply_expected_failure("PASS", True), "XPASS")
        self.assertEqual(apply_expected_failure("SKIP", True), "SKIP")

    def test_junit_distinguishes_skip_and_failure(self):
        xml = junit_xml(
            [
                Suite("not-installed", [], {}, status="SKIP", reason="LLVM compiler unavailable"),
                Suite("known-failure", [], {}, status="XFAIL", reason="expected failure"),
                Suite("broken", [], {}, status="FAIL", exit_code=1, reason="assertion mismatch"),
                Suite("unexpected-pass", [], {}, status="XPASS", exit_code=0, reason="unexpected pass"),
                Suite("ok", [], {}, status="PASS", exit_code=0),
            ],
            "2026-01-01T00:00:00+00:00",
            1.0,
        )
        self.assertIn('skipped="2"', xml)
        self.assertIn('failures="2"', xml)
        self.assertIn("LLVM compiler unavailable", xml)
        self.assertIn("assertion mismatch", xml)


if __name__ == "__main__":
    unittest.main(verbosity=2)
