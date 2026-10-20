"""The scratch-register analysis (registers.py) at hand-picked functions and
call sites of each release's Civ3Conquests.exe. A release whose install is
missing (the checkout's game_steam/ and game_gog/, or CIV3_DIR) is skipped.

    cd tools && .venv/bin/python -m recomp.tests.registers
"""

from __future__ import annotations

import functools
import os
import unittest

from .. import registers
from ..cfg import Program
from ..pe import Image
from ..variants import metadata_for

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


def _installs() -> dict[str, str]:
    out = {}
    for d in (os.environ.get("CIV3_DIR"), os.path.join(ROOT, "game_steam"), os.path.join(ROOT, "game_gog")):
        exe = os.path.join(d, "Conquests", "Civ3Conquests.exe") if d else None
        if exe and os.path.exists(exe):
            out.setdefault(metadata_for(Image.load(exe))[0], exe)
    return out


@functools.cache
def analysis(release: str) -> tuple[Program, registers.Result] | None:
    exe = _installs().get(release)
    if exe is None:
        return None
    img = Image.load(exe)
    prog = Program(img, metadata_for(img)[1])
    prog.discover()
    return prog, registers.analyze(prog, readers=False)


class Sites(unittest.TestCase):
    def release(self, release: str):
        a = analysis(release)
        if a is None:
            self.skipTest(f"no {release} install")
        return a

    def check(self, release: str, fn: int, levels: dict[str, list[str]], reader: tuple[int, int, str] | None = None):
        """What `fn`'s callers read of ecx and edx, and one instruction that
        reads it."""
        prog, res = self.release(release)
        self.assertEqual(registers.levels(res.ret[fn] & registers.planes(registers.ECX_EDX)), levels)
        if reader is not None:
            self.assertIn(reader, res.trace(fn, registers.ECX_EDX))

    def test_chkstk(self):
        # _chkstk keeps ecx, and the large frames of methods that call it
        # keep `this` past it: mov edi, ecx.
        self.check("steam", 0x00669020, {"known": ["ecx", "edx[16:31]"], "maybe": ["dx"]},
                   (0x004239c0, 0x004239e1, "use"))
        self.check("gog", 0x0064a800, {"known": ["ecx", "edx[16:31]"], "maybe": ["dx"]},
                   (0x00422440, 0x00422461, "use"))

    def test_tile_at(self):
        # Steam's tile_at loads x with `mov cx, [esp+4]` and adds ecx, whose
        # upper half is what the previous call of tile_at left: a merge,
        # whose sum's low word is kept.
        self.check("steam", 0x00439620, {"known": ["ecx[16:31]"], "maybe": ["edx"]},
                   (0x00439620, 0x00439634, "merge"))

    def test_allmul(self):
        # The 64-bit product is the result in edx:eax: adc ecx, edx.
        self.check("gog", 0x0064b9d0, {"known": ["edx"], "maybe": ["ecx"]}, (0x004a7280, 0x004a7478, "use"))

    def test_strncpy(self):
        # Only calls through pointers after it may read what strncpy leaves.
        self.check("steam", 0x00669a90, {"maybe": ["ecx", "edx"]})
        self.check("gog", 0x0064b120, {"maybe": ["ecx", "edx"]})


if __name__ == "__main__":
    unittest.main()
