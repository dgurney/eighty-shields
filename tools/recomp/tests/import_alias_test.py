"""Decorated PE imports keep their exact export names and usable C++ aliases."""
from __future__ import annotations
import tempfile
import unittest
from pathlib import Path
from ..cfg import RecompileError
from ..overrides import _imports, names, header
from ..pe import Import
from .unit import image, DATA


class ImportAliases(unittest.TestCase):
    def test_resolves_decorated_export(self):
        img = image({})
        img.imports = [Import("BINKW32.dll", "_BinkOpen@8", DATA)]
        text = '[imports]\nbinkw32 = [{ name = "_BinkOpen@8", as = "BinkOpen" }]\n'
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/"overrides.toml"
            path.write_text(text)
            resolved = names(str(path), img)
        self.assertEqual(resolved.imports, {"BinkOpen": ("BINKW32.dll", DATA)})
        self.assertIn("uint32_t BinkOpen =", header(resolved, "alias test"))
        self.assertNotIn("uint32_t _BinkOpen@8", header(resolved, "alias test"))

    def test_mixed_names(self):
        self.assertEqual(_imports("test", {"imports": {"USER32.dll": ["ShowCursor"],
                         "binkw32": [{"name": "_BinkOpen@8", "as": "BinkOpen"}]}}),
                         {"ShowCursor": ("user32", "ShowCursor"), "BinkOpen": ("binkw32", "_BinkOpen@8")})

    def test_checks_export_not_alias(self):
        img = image({})
        img.imports = [Import("binkw32.dll", "BinkOpen", DATA)]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/"overrides.toml"
            path.write_text('[imports]\nbinkw32 = [{ name = "_BinkOpen@8", as = "BinkOpen" }]\n')
            with self.assertRaisesRegex(RecompileError, "_BinkOpen@8 is not in the image"):
                names(str(path), img)

    def test_rejects_bad_and_duplicate_aliases(self):
        for entry in ({"name": "_BinkOpen@8"}, {"name": "", "as": "BinkOpen"},
                      {"name": "_BinkOpen@8", "as": "bad-alias"}, {"name": 3, "as": "BinkOpen"}):
            with self.subTest(entry=entry), self.assertRaises(RecompileError):
                _imports("test", {"imports": {"binkw32": [entry]}})
        with self.assertRaisesRegex(RecompileError, "BinkOpen is listed twice"):
            _imports("test", {"imports": {"a": ["BinkOpen"], "b": [{"name": "_BinkOpen@8", "as": "BinkOpen"}]}})


if __name__ == "__main__":
    unittest.main()
