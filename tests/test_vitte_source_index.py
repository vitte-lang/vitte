# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

import sys
import unittest
from pathlib import Path


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from vitte_source_index import declarations, source_imports, source_inventory  # noqa: E402


class VitteSourceIndexTests(unittest.TestCase):
    def test_comments_and_string_literals_do_not_create_declarations(self):
        source = '''# proc hidden() -> Unit
const MESSAGE: String = "proc not_a_declaration"
proc visible(value: String) -> Bool
    return value == "struct Hidden"
'''
        symbols = declarations(source, "sample", "sample.vitl")
        self.assertEqual([item["name"] for item in symbols], ["MESSAGE", "visible"])

    def test_extern_procedure_is_one_declaration(self):
        source = "extern proc host(input: *const u8?, count: size) -> i32\n"
        symbols = declarations(source, "sample", "sample.vitl")
        self.assertEqual(len(symbols), 1)
        self.assertEqual(symbols[0]["kind"], "proc")
        self.assertTrue(symbols[0]["extern"])
        self.assertEqual(symbols[0]["name"], "host")

    def test_multiline_procedure_signature_and_structure_fields(self):
        source = '''struct Record<T>
    value: T
    count: size

proc convert(
    value: *const u8?,
    length: size
) -> Bool
    return value != null and length >= 0
'''
        symbols = declarations(source, "sample", "sample.vitl")
        self.assertEqual(symbols[0]["fields"], ["value: T", "count: size"])
        self.assertIn("length: size", symbols[1]["signature"])
        self.assertEqual(symbols[1]["line"], 5)

    def test_indented_keywords_are_not_top_level_declarations(self):
        source = '''proc outer()
    const local: i32 = 1
    if local == 1
        return
'''
        symbols = declarations(source, "sample", "sample.vitl")
        self.assertEqual([item["name"] for item in symbols], ["outer"])

    def test_imports_are_read_from_top_level_directives(self):
        source = '''#import <core/memory>
# ordinary comment mentioning #import <core/fake>
    #import <core/indented>
#import <core/limits>
'''
        self.assertEqual(source_imports(source), ["core/limits", "core/memory"])

    def test_recursive_package_source_inventory_counts(self):
        root = Path(__file__).resolve().parents[1] / "package"
        expected = {
            "core": (24, 1, 3555, 1),
            "io": (20, 2, 5913, 2),
            "math": (53, 1, 14367, 1),
        }
        for package, (module_count, test_count, api_count, test_symbol_count) in expected.items():
            package_root = root / package
            module_paths = sorted(package_root.rglob("*.vitl"))
            test_paths = sorted(package_root.rglob("*.vit"))
            self.assertEqual(len(module_paths), module_count, package)
            self.assertEqual(len(test_paths), test_count, package)
            api_symbols = [symbol for path in module_paths
                           for symbols, _ in [source_inventory(path, package_root)]
                           for symbol in symbols]
            test_symbols = [symbol for path in test_paths
                            for symbols, _ in [source_inventory(path, package_root)]
                            for symbol in symbols]
            self.assertEqual(len(api_symbols), api_count, package)
            self.assertEqual(len(test_symbols), test_symbol_count, package)
            for path, symbols in [(path, source_inventory(path, package_root)[0]) for path in module_paths + test_paths]:
                self.assertTrue(all(symbol["source"] == path.relative_to(package_root).as_posix()
                                    for symbol in symbols), package)


if __name__ == "__main__":
    unittest.main()
