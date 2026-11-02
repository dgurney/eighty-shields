"""The scratch-register analysis (registers.py) at hand-picked functions and
call sites of Civ3Conquests.exe. Without the install (CIV3_DIR, or the
checkout's game_gog/) the tests are skipped.

    cd tools && .venv/bin/python -m recomp.tests.registers
"""

from __future__ import annotations

import functools
import os
import unittest

from .. import registers
from ..cfg import Program
from ..metadata import metadata_for
from ..pe import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


def _install() -> str | None:
    for d in (os.environ.get("CIV3_DIR"), os.path.join(ROOT, "game_gog")):
        exe = os.path.join(d, "Conquests", "Civ3Conquests.exe") if d else None
        if exe and os.path.exists(exe):
            return exe
    return None


@functools.cache
def analysis() -> tuple[Program, registers.Result] | None:
    exe = _install()
    if exe is None:
        return None
    img = Image.load(exe)
    prog = Program(img, metadata_for(img))
    prog.discover()
    return prog, registers.analyze(prog, readers=False)


class Sites(unittest.TestCase):
    def analysis(self):
        a = analysis()
        if a is None:
            self.skipTest("no install")
        return a

    def check(self, fn: int, levels: dict[str, list[str]], reader: tuple[int, int, str] | None = None):
        """What `fn`'s callers read of ecx and edx, and one instruction that
        reads it."""
        prog, res = self.analysis()
        self.assertEqual(registers.levels(res.ret[fn] & registers.planes(registers.ECX_EDX)), levels)
        if reader is not None:
            self.assertIn(reader, res.trace(fn, registers.ECX_EDX))

    def test_chkstk(self):
        # _chkstk keeps ecx, and the large frames of methods that call it
        # keep `this` past it: mov edi, ecx.
        self.check(0x0064a800, {"known": ["ecx", "edx[16:31]"], "maybe": ["dx"]}, (0x00422440, 0x00422461, "use"))

    def test_allmul(self):
        # The 64-bit product is the result in edx:eax: adc ecx, edx.
        self.check(0x0064b9d0, {"known": ["edx"], "maybe": ["ecx"]}, (0x004a7280, 0x004a7478, "use"))

    def test_strncpy(self):
        # Only calls through pointers after it may read what strncpy leaves.
        self.check(0x0064b120, {"maybe": ["ecx", "edx"]})


if __name__ == "__main__":
    unittest.main()
