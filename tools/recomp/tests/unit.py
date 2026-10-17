"""Unit tests of the recompiler's discovery and diagnostics on small synthetic
images (no game files, assembler or compiler needed).

    cd tools && .venv/bin/python -m recomp.tests.unit
"""

from __future__ import annotations

import os
import struct
import tempfile
import unittest

from ..cfg import Program, RecompileError
from ..emit import emit_module
from ..pe import Image, Import, Section

BASE = 0x400000
TEXT, DATA = 0x401000, 0x402000
IAT_SLOT = DATA  # the image's only import
NOT_CODE = DATA + 0x100


def rel32(ip: int, length: int, target: int) -> bytes:
    return struct.pack("<i", target - (ip + length))


def image(code: dict[int, bytes]) -> Image:
    """A PE-like image with one code page and one data page holding the IAT."""
    mem = bytearray(0x3000)
    for va, b in code.items():
        mem[va - BASE:va - BASE + len(b)] = b
    return Image(path="unit", md5="", file_size=len(mem), fnv1a=0, base=BASE, size=len(mem),
                 entry=TEXT, is_dll=False, mem=mem,
                 sections=[Section(".text", TEXT, 0x1000, 0x1000, True, False),
                           Section(".data", DATA, 0x1000, 0x1000, False, True)],
                 imports=[Import("kernel32.dll", "GetTickCount", IAT_SLOT)], exports={})


def metadata(functions=(), computed=()) -> dict:
    return {"functions": list(functions), "computed": list(computed)}


def warnings_of(prog: Program) -> list[str]:
    """Discover and emit the program; the lines of its warnings file."""
    prog.discover()
    with tempfile.TemporaryDirectory() as out:
        emit_module(prog, "ut", out)
        with open(os.path.join(out, "ut_warnings.txt")) as f:
            return [line for line in f.read().splitlines() if line]


class Diagnostics(unittest.TestCase):
    def test_jcc_outside_code(self):
        # test eax, eax; jz NOT_CODE; ret
        jz = TEXT + 2
        prog = Program(image({TEXT: b"\x85\xc0\x0f\x84" + rel32(jz, 6, NOT_CODE) + b"\xc3"}), metadata())
        self.assertIn(f"{TEXT:08x}: jcc outside code at {jz:08x}", warnings_of(prog))

    def test_call_outside_code(self):
        # call NOT_CODE; ret
        call = TEXT
        prog = Program(image({call: b"\xe8" + rel32(call, 5, NOT_CODE) + b"\xc3"}), metadata())
        self.assertIn(f"{TEXT:08x}: {call:08x}: call to unknown target {NOT_CODE:08x}", warnings_of(prog))


class Metadata(unittest.TestCase):
    def test_entry_outside_code(self):
        with self.assertRaisesRegex(RecompileError, f"entry {NOT_CODE:08x} is not in a code section"):
            Program(image({TEXT: b"\xc3"}), metadata(functions=[{"entry": f"{NOT_CODE:x}"}]))

    def test_jump_target_outside_code(self):
        with self.assertRaisesRegex(RecompileError, f"target {NOT_CODE:08x} .* neither code nor an IAT slot"):
            Program(image({TEXT: b"\xc3"}),
                    metadata(computed=[{"at": f"{TEXT:x}", "kind": "jump", "targets": [f"{NOT_CODE:x}"]}]))

    def test_import_thunk_target(self):
        # jmp [IAT_SLOT]: Ghidra lists the slot as the jump's target.
        prog = Program(image({TEXT: b"\xff\x25" + struct.pack("<I", IAT_SLOT)}),
                       metadata(computed=[{"at": f"{TEXT:x}", "kind": "jump", "targets": [f"{IAT_SLOT:x}"]}]))
        self.assertNotIn(TEXT, prog.switch)
        self.assertEqual(warnings_of(prog), [])


if __name__ == "__main__":
    unittest.main()
