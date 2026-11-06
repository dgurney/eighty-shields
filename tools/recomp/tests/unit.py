"""Unit tests of the recompiler's discovery and diagnostics on small synthetic
images (no game files, assembler or compiler needed).

    cd tools && .venv/bin/python -m recomp.tests.unit
"""

from __future__ import annotations

import contextlib
import io
import os
import re
import struct
import subprocess
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path
from unittest import mock

from ..cfg import Program, RecompileError
from ..emit import emit_module
from ..overrides import Names, Override, check_dead_args, check_returns, check_strays, header as names_header, \
    load as load_overrides, load_strays, names as load_names
from ..pe import Image, Import, Section
from .. import registers
from ..libraries import Dropped, dominators, dropped, libraries, shared, subsystems, unhashed
from ..report import folders
from ..stack import StackDepths

BASE = 0x400000
# Code addresses such as 0x404041 ("A@@") look like text in data.
TEXT, DATA = 0x404000, 0x405000
IAT_SLOT = DATA  # the image's only import
NOT_CODE = DATA + 0x100


def rel32(ip: int, length: int, target: int) -> bytes:
    return struct.pack("<i", target - (ip + length))


def image(code: dict[int, bytes]) -> Image:
    """A PE-like image with one code page and one data page holding the IAT.
    Data can go anywhere in the data page except the IAT slot."""
    mem = bytearray(DATA + 0x1000 - BASE)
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


# A function that reads ZF on entry: jne +1; ret; ret
READS_ZF = b"\x75\x01\xc3\xc3"
READER = TEXT + 0x41


class FlagPassing(unittest.TestCase):
    def test_flags_after_indirect_call(self):
        # call [IAT_SLOT]; jz +0; ret
        code = b"\xff\x15" + struct.pack("<I", IAT_SLOT) + b"\x74\x00\xc3"
        prog = Program(image({TEXT: code}), metadata())
        with self.assertRaisesRegex(RecompileError, f"{TEXT:08x}: {TEXT:08x}: flags read after an indirect call"):
            warnings_of(prog)

    def test_flags_after_call_outside_code(self):
        # call NOT_CODE; jz +0; ret: the call traps, so the flags after it never matter.
        prog = Program(image({TEXT: b"\xe8" + rel32(TEXT, 5, NOT_CODE) + b"\x74\x00\xc3"}), metadata())
        self.assertIn(f"{TEXT:08x}: {TEXT:08x}: call to unknown target {NOT_CODE:08x}", warnings_of(prog))

    def test_unknown_flags_passed_in(self):
        # div ecx; call READER; ret
        call = TEXT + 2
        prog = Program(image({TEXT: b"\xf7\xf1\xe8" + rel32(call, 5, READER) + b"\xc3", READER: READS_ZF}),
                       metadata())
        self.assertIn(f"{TEXT:08x}: {call:08x}: passes flag zf to {READER:08x} after call/div (assumed false)",
                      warnings_of(prog))

    def test_known_flags_passed_in(self):
        # cmp eax, ebx; call READER; ret
        call = TEXT + 2
        prog = Program(image({TEXT: b"\x39\xd8\xe8" + rel32(call, 5, READER) + b"\xc3", READER: READS_ZF}),
                       metadata())
        self.assertEqual(warnings_of(prog), [])
        self.assertEqual(prog.flag_entry_funcs, {READER: frozenset({"zf"})})

    def test_reader_pointer_after_text(self):
        # cmp eax, ebx; call READER; ret, and a {char name[4]; fn} entry pointing at READER.
        call = TEXT + 2
        prog = Program(image({TEXT: b"\x39\xd8\xe8" + rel32(call, 5, READER) + b"\xc3", READER: READS_ZF,
                              DATA + 0x10: b"NAME" + struct.pack("<I", READER)}), metadata())
        with self.assertRaisesRegex(RecompileError, f"{READER:08x} reads zf on entry but is also reached indirectly"):
            warnings_of(prog)
        self.assertNotIn(READER, prog.scanned)


CASES = [TEXT + 0x40 + k for k in range(4)]  # four `ret`s
TABLE, TABLE2 = DATA + 0x20, DATA + 0x40


def switch_image(code: bytes, extra: dict[int, bytes] | None = None) -> Image:
    """`code` at TEXT and a table of the four CASES at TABLE, then a zero."""
    return image({TEXT: code, CASES[0]: b"\xc3" * 4, TABLE: struct.pack("<5I", *CASES, 0), **(extra or {})})


def switch_targets(prog: Program, jmp: int) -> list[int]:
    fn = prog.build_function(TEXT)
    return next(b.switch for b in fn.blocks.values() if b.insns and b.last.ip == jmp)


class SwitchBound(unittest.TestCase):
    def test_register_bound(self):
        # cmp eax, 1; ja +7; jmp [eax*4+TABLE]; ret
        code = b"\x83\xf8\x01\x77\x07\xff\x24\x85" + struct.pack("<I", TABLE) + b"\xc3"
        self.assertEqual(switch_targets(Program(switch_image(code), metadata()), TEXT + 5), CASES[:2])

    def test_spilled_index_bound(self):
        # mov [ebp-0Ch], ecx; cmp dword ptr [ebp-0Ch], 1; ja +10; mov edx, [ebp-0Ch]; jmp [edx*4+TABLE]; ret
        code = (b"\x89\x4d\xf4\x83\x7d\xf4\x01\x77\x0a\x8b\x55\xf4\xff\x24\x95" + struct.pack("<I", TABLE)
                + b"\xc3")
        self.assertEqual(switch_targets(Program(switch_image(code), metadata()), TEXT + 12), CASES[:2])

    def test_memory_write_between(self):
        # As above with mov [ebp-10h], eax after the ja, which could alias the slot.
        code = (b"\x89\x4d\xf4\x83\x7d\xf4\x01\x77\x0d\x89\x45\xf0\x8b\x55\xf4\xff\x24\x95" + struct.pack("<I", TABLE)
                + b"\xc3")
        self.assertEqual(switch_targets(Program(switch_image(code), metadata()), TEXT + 15), CASES)

    def test_join_from_another_switch(self):
        # 0: test ebx, ebx; 2: jnz 16; 4: cmp ecx, 1; 7: ja 23; 9: jmp [ecx*4+TABLE];
        # 16: jmp [eax*4+TABLE2]; 23: ret. TABLE2 holds 7 (the ja), so the
        # first switch's compare is not on every path, though no direct
        # branch targets the ja.
        code = (b"\x85\xdb\x75\x0c\x83\xf9\x01\x77\x0e\xff\x24\x8d" + struct.pack("<I", TABLE)
                + b"\xff\x24\x85" + struct.pack("<I", TABLE2) + b"\xc3")
        prog = Program(switch_image(code, {TABLE2: struct.pack("<2I", TEXT + 7, 0)}), metadata())
        self.assertEqual(switch_targets(prog, TEXT + 9), CASES)
        self.assertEqual(switch_targets(prog, TEXT + 16), [TEXT + 7])

    def test_table_shorter_than_bound(self):
        # cmp eax, 5; ja +7; jmp [eax*4+TABLE]; ret: warned once, although discovery builds functions twice.
        code = b"\x83\xf8\x05\x77\x07\xff\x24\x85" + struct.pack("<I", TABLE) + b"\xc3"
        prog = Program(switch_image(code), metadata())
        self.assertEqual(warnings_of(prog), [f"switch at {TEXT + 5:08x}: table shorter than its bound"])
        self.assertEqual(switch_targets(prog, TEXT + 5), CASES)


class SwitchCopy(unittest.TestCase):
    """The tester's copies of functions with switch tables (gen_funcs)."""

    def test_table_copied(self):
        from .assumptions import Checker
        from .gen_funcs import copy_snippet, function_info
        # cmp eax, 3; ja +7; jmp [eax*4+TABLE]; ret, and the cases.
        code = b"\x83\xf8\x03\x77\x07\xff\x24\x85" + struct.pack("<I", TABLE) + b"\xc3"
        prog = Program(switch_image(code), metadata())
        fn = prog.build_function(TEXT)
        info = function_info(prog.img, fn, Checker(prog, "unit", {}))
        # The table's address is at offset 8 of the copy, in the jump.
        self.assertEqual(info[6], {8: CASES})
        lines = copy_snippet("unit.exe", TEXT, info, prefix="C").lines
        name = f"C_unit_{TEXT:08x}"
        self.assertIn(f".long {name}_t8", lines)
        table = lines.index(f"{name}_t8:")
        self.assertEqual(lines[table + 1:], [f".long {name}_c{t - TEXT:x}" for t in CASES])
        self.assertEqual([line for line in lines if line.endswith(":")],
                         [f"{name}:", f"{name}_j8:"] + [f"{name}_c{t - TEXT:x}:" for t in CASES] + [f"{name}_t8:"])
        # The lifter gets the jump's targets from the copy, as the game's
        # build gets them from the metadata.
        self.assertEqual(copy_snippet("unit.exe", TEXT, info, prefix="C").switches,
                         {f"{name}_j8": [f"{name}_c{t - TEXT:x}" for t in CASES]})

    def test_table_indexed_around_its_address(self):
        from .assumptions import Checker
        from .gen_funcs import copy_snippet, function_info
        # memcpy's: `jmp [ecx*4+TABLE+8]` with ecx from -2 to 1 (the table's
        # first two entries before the address), and `and eax, 3; jmp
        # [eax*4+TABLE2]`, whose first entry is no target (eax is never 0),
        # with their targets from the metadata, as the game's have them:
        # test eax, eax; jz second; jmp [ecx*4+TABLE+8]; second: and eax, 3;
        # jmp [eax*4+TABLE2].
        code = b"\x85\xc0\x74\x07\xff\x24\x8d" + struct.pack("<I", TABLE + 8) + b"\x83\xe0\x03\xff\x24\x85" + \
            struct.pack("<I", TABLE2)
        jumps = [{"at": f"{TEXT + 4:#x}", "kind": "jump", "targets": [f"{t:#x}" for t in CASES]},
                 {"at": f"{TEXT + 14:#x}", "kind": "jump", "targets": [f"{t:#x}" for t in CASES[1:]]}]
        prog = Program(switch_image(code, {TABLE2: struct.pack("<4I", 0x12345678, *CASES[1:])}),
                       metadata(computed=jumps))
        info = function_info(prog.img, prog.build_function(TEXT), Checker(prog, "unit", {}))
        self.assertEqual(info[6], {7: CASES, 17: [None] + CASES[1:]})
        self.assertEqual(info[7], {7: 2})
        snip = copy_snippet("unit.exe", TEXT, info, prefix="C")
        name = f"C_unit_{TEXT:08x}"
        case = [f".long {name}_c{t - TEXT:x}" for t in CASES]
        at = snip.lines.index(f"{name}_t7:")
        self.assertEqual(snip.lines[at - 2:at + 3], case[:2] + [f"{name}_t7:"] + case[2:])
        at = snip.lines.index(f"{name}_t11:")
        self.assertEqual(snip.lines[at + 1:at + 5], [".long 0"] + case[1:])
        self.assertEqual(snip.switches, {f"{name}_j7": [f"{name}_c{t - TEXT:x}" for t in CASES],
                                         f"{name}_j11": [f"{name}_c{t - TEXT:x}" for t in CASES[1:]]})

    def test_index_table_copied(self):
        from .assumptions import Checker
        from .gen_funcs import copy_snippet, function_info
        # A sparse switch: cmp eax, 3; ja +14; movzx ecx, byte [eax+INDEXES];
        # jmp [ecx*4+TABLE]; ret, with the indexes in the code after it, up
        # to a byte that is no index of the table (padding).
        indexes = TEXT + 0x60
        code = b"\x83\xf8\x03\x77\x0e\x0f\xb6\x88" + struct.pack("<I", indexes) + b"\xff\x24\x8d" + \
            struct.pack("<I", TABLE) + b"\xc3"
        prog = Program(switch_image(code, {indexes: bytes([0, 2, 1, 3, 0x90])}), metadata())
        info = function_info(prog.img, prog.build_function(TEXT), Checker(prog, "unit", {}))
        self.assertEqual(info[6], {15: CASES})
        self.assertEqual(info[8], {8: bytes([0, 2, 1, 3])})
        lines = copy_snippet("unit.exe", TEXT, info, prefix="C").lines
        name = f"C_unit_{TEXT:08x}"
        self.assertIn(f".long {name}_b8", lines)
        at = lines.index(f"{name}_b8:")
        self.assertEqual(lines[at + 1], ".byte 0x00, 0x02, 0x01, 0x03")

    def test_table_entries_stop_at_other_values(self):
        from .assumptions import Checker
        from .gen_funcs import function_info
        # Without a bound the CFG reads the table for as long as it holds
        # code addresses; the copy's has the same entries.
        code = b"\xff\x24\x85" + struct.pack("<I", TABLE) + b"\xc3"
        prog = Program(switch_image(code), metadata())
        info = function_info(prog.img, prog.build_function(TEXT), Checker(prog, "unit", {}))
        self.assertEqual(info[6], {3: CASES})


def emitted(prog: Program, overrides: dict[int, Override] | None = None, originals: bool = False) -> str:
    """Discover and emit the program; its generated C++ (with the module's
    table, when there are overrides)."""
    prog.discover()
    with tempfile.TemporaryDirectory() as out:
        emit_module(prog, "ut", out, overrides, originals=originals)
        parts = []
        for name in sorted(os.listdir(out)):
            if "_part_" in name or overrides and name.endswith(("_module.cpp", "_funcs.h")):
                with open(os.path.join(out, name)) as f:
                    parts.append(f.read())
        return "".join(parts)


SETJMP = TEXT + 0x40
FRAME = b"\x55\x8b\xec"  # push ebp; mov ebp, esp


def seh_prologue(table: int) -> bytes:
    # push ebp; mov ebp, esp; push -1; push table; push handler; mov eax, fs:[0]
    return FRAME + b"\x6a\xff\x68" + struct.pack("<I", table) + b"\x68" + struct.pack("<I", TEXT + 0x7f) \
        + b"\x64\xa1\x00\x00\x00\x00"


class ResumePoints(unittest.TestCase):
    def setjmp_prog(self, code: bytes) -> Program:
        return Program(image({TEXT: code, SETJMP: b"\x33\xc0\xc3", TEXT + 0x7f: b"\xc3"}),
                       metadata(functions=[{"entry": f"{SETJMP:x}", "name": "__setjmp3"}]))

    def test_setjmp_return(self):
        # push ebp; mov ebp, esp; call SETJMP; test eax, eax; pop ebp; ret
        call = TEXT + 3
        prog = self.setjmp_prog(FRAME + b"\xe8" + rel32(call, 5, SETJMP) + b"\x85\xc0\x5d\xc3")
        code = emitted(prog)
        self.assertEqual(prog.functions[TEXT].resumes, [call + 5])
        self.assertIn(f"switch (at) {{ case 0x{call + 5:x}u: goto L_{call + 5:08x}; }}", code)
        self.assertIn(f"ut_{TEXT:08x}_resumes[] = {{{{0x{call + 5:x}u, 4u}}}};", code)
        self.assertIn(f"rc::run_resumable(c, ut_{TEXT:08x}_body, ut_{TEXT:08x}_resumes, 1u, true);", code)

    def test_setjmp_return_without_frame_pointer(self):
        # push eax; push eax; call SETJMP; pop ecx; pop ecx; ret: resumed by
        # esp, 8 bytes below the entry esp.
        call = TEXT + 2
        prog = self.setjmp_prog(b"\x50\x50\xe8" + rel32(call, 5, SETJMP) + b"\x59\x59\xc3")
        code = emitted(prog)
        self.assertIn(f"ut_{TEXT:08x}_resumes[] = {{{{0x{call + 5:x}u, 8u}}}};", code)
        self.assertIn(f"rc::run_resumable(c, ut_{TEXT:08x}_body, ut_{TEXT:08x}_resumes, 1u, false);", code)

    def test_setjmp_return_at_unknown_depth(self):
        # mov esp, eax; call SETJMP; ret: without a frame pointer, esp cannot
        # tell the calls apart.
        call = TEXT + 2
        prog = self.setjmp_prog(b"\x8b\xe0\xe8" + rel32(call, 5, SETJMP) + b"\xc3")
        with self.assertRaisesRegex(RecompileError, f"resume point {call + 5:08x} .* unknown stack depth"):
            emitted(prog)

    def test_flags_read_at_resume_point(self):
        # push ebp; mov ebp, esp; call SETJMP; jz +0; pop ebp; ret
        call = TEXT + 3
        prog = self.setjmp_prog(FRAME + b"\xe8" + rel32(call, 5, SETJMP) + b"\x74\x00\x5d\xc3")
        self.assertIn(f"{TEXT:08x}: {call + 5:08x}: resume point reads flags zf (assumed false)", warnings_of(prog))

    def test_other_callee(self):
        prog = Program(image({TEXT: b"\xe8" + rel32(TEXT, 5, SETJMP) + b"\xc3", SETJMP: b"\xc3"}), metadata())
        self.assertEqual(prog.build_function(TEXT).resumes, [])

    def test_except_blocks(self):
        # Two functions with adjacent scope tables. The first has an
        # __except block and a nested __finally block (called, not resumed);
        # read on, its table would continue with the second one's entry.
        filt, exc, fin, filt2, exc2 = (TEXT + 0x60 + k for k in range(5))
        t1, t2 = DATA + 0x20, DATA + 0x38
        prog = Program(image({TEXT: seh_prologue(t1) + b"\xc3", TEXT + 0x30: seh_prologue(t2) + b"\xc3",
                              filt: b"\xc3" * 5, TEXT + 0x7f: b"\xc3",
                              t1: struct.pack("<iIIiII", -1, filt, exc, 0, 0, fin),
                              t2: struct.pack("<iII", -1, filt2, exc2)}), metadata())
        fn = prog.build_function(TEXT)
        self.assertEqual(fn.resumes, [exc])
        self.assertIn(exc, fn.blocks)
        self.assertEqual(prog.build_function(TEXT + 0x30).resumes, [exc2])

    def test_scanned_resume_point_is_no_function(self):
        # The code-pointer scan finds the __except block in the scope table,
        # and the filter, which is called and returns.
        filt, exc, table = TEXT + 0x60, TEXT + 0x61, DATA + 0x20
        prog = Program(image({TEXT: seh_prologue(table) + b"\xc3", filt: b"\xc3\xc3", TEXT + 0x7f: b"\xc3",
                              table: struct.pack("<iII", -1, filt, exc)}), metadata())
        code = emitted(prog)
        self.assertEqual(prog.functions[TEXT].resumes, [exc])
        self.assertIn(filt, prog.functions)
        self.assertNotIn(exc, prog.functions)
        self.assertNotIn(f"void ut_{exc:08x}(", code)

    def test_switch_bound_stops_at_resume_point(self):
        # The SEH prologue, cmp ecx, 1; ja +7; jmp [ecx*4+TABLE]; ret, with the
        # jmp as an __except block: entered there, ecx has not been compared.
        jmp_at, table = TEXT + 26, DATA + 0x60
        code = seh_prologue(table) + b"\x83\xf9\x01\x77\x07\xff\x24\x8d" + struct.pack("<I", TABLE) + b"\xc3"
        prog = Program(switch_image(code, {TEXT + 0x7f: b"\xc3",
                                           table: struct.pack("<iII", -1, TEXT + 0x7f, jmp_at)}), metadata())
        self.assertEqual(prog.build_function(TEXT).resumes, [jmp_at])
        self.assertEqual(switch_targets(prog, jmp_at), CASES)

    @staticmethod
    def cxx_prog(catch: bytes) -> Program:
        # push ebp; mov ebp, esp; push -1; push STUB; mov eax, fs:[0]; ret. STUB is
        # mov eax, FUNCINFO; jmp ___CxxFrameHandler; FUNCINFO has one try block
        # with one catch block.
        stub, catch_at, cont, frame_handler = TEXT + 0x40, TEXT + 0x50, TEXT + 0x60, TEXT + 0x70
        fi, unwind, trymap, handlers = DATA + 0x20, DATA + 0x40, DATA + 0x50, DATA + 0x70
        return Program(image({
            TEXT: FRAME + b"\x6a\xff\x68" + struct.pack("<I", stub) + b"\x64\xa1\x00\x00\x00\x00\xc3",
            stub: b"\xb8" + struct.pack("<I", fi) + b"\xe9" + rel32(stub + 5, 5, frame_handler),
            catch_at: catch, cont: b"\x33\xc0\xc3", frame_handler: b"\xc3",
            fi: struct.pack("<7I", 0x19930520, 1, unwind, 1, trymap, 0, 0), unwind: struct.pack("<iI", -1, 0),
            trymap: struct.pack("<5I", 0, 0, 1, 1, handlers), handlers: struct.pack("<4I", 0, 0, 0, catch_at)}),
            metadata(functions=[{"entry": f"{frame_handler:x}", "name": "___CxxFrameHandler"}]))

    def test_catch_continuation(self):
        # The catch block is mov eax, CONT; ret. CONT is not reachable from the entry.
        cont = TEXT + 0x60
        fn = self.cxx_prog(b"\xb8" + struct.pack("<I", cont) + b"\xc3").build_function(TEXT)
        self.assertEqual(fn.resumes, [cont])
        self.assertIn(cont, fn.blocks)

    def test_catch_continuation_not_visible(self):
        # xor eax, eax; ret
        prog = self.cxx_prog(b"\x33\xc0\xc3")
        self.assertEqual(prog.build_function(TEXT).resumes, [])
        self.assertEqual(prog.warnings, [f"catch block {TEXT + 0x50:08x} of {TEXT:08x}: return at {TEXT + 0x52:08x} "
                                         f"has no `mov eax, offset continuation`, so the function cannot continue "
                                         f"there"])


def call(ip: int, target: int) -> bytes:
    return b"\xe8" + rel32(ip, 5, target)


def jmp(ip: int, target: int) -> bytes:
    return b"\xe9" + rel32(ip, 5, target)


HELPER, OTHER, MID = TEXT + 0x40, TEXT + 0x50, TEXT + 0x60
POP_RET = b"\x58\xc3"  # pop eax; ret: returns to the caller's caller


class FarReturns(unittest.TestCase):
    def test_pops_own_return_address(self):
        # call HELPER; ret
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: POP_RET}), metadata())
        code = emitted(prog)
        self.assertEqual(prog.far_rets, {(HELPER, HELPER + 1)})
        self.assertEqual(prog.return_frames, {TEXT})
        self.assertIn(f"rc::return_far(c, esp - 4u, 0x{HELPER + 1:x}u);", code)
        self.assertIn(f"rc::run_resumable(c, ut_{TEXT:08x}_body, nullptr, 0u, false);", code)
        self.assertEqual(prog.warnings, [])

    def test_merged_return(self):
        # call HELPER; ret. HELPER pops its own return address when cl is odd,
        # and both paths reach one ret, whichever the depth walk finds first.
        for name, helper in [
            # test cl, 1; jz +1; pop eax; ret
            ("own path first", b"\xf6\xc1\x01\x74\x01\x58\xc3"),
            # test cl, 1; jz +3; pop eax; jmp +1; nop; ret
            ("popping path first", b"\xf6\xc1\x01\x74\x03\x58\xeb\x01\x90\xc3"),
        ]:
            with self.subTest(name):
                ret = HELPER + len(helper) - 1
                prog = Program(image({TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: helper}), metadata())
                code = emitted(prog)
                self.assertEqual(prog.far_rets, {(HELPER, ret)})
                self.assertEqual(prog.return_frames, {TEXT, HELPER})
                self.assertIn(f"if (esp - 4u != c.frames->entry_esp) rc::return_far(c, esp - 4u, 0x{ret:x}u);",
                              code)
                self.assertIn(f"rc::run_resumable(c, ut_{HELPER:08x}_body, nullptr, 0u, false);", code)

    def test_loop_moving_esp(self):
        # call HELPER; ret. HELPER: push eax; dec ecx; jnz -4; ret: the ret's
        # depth is a different one after every pass, and ends up unknown.
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: b"\x50\x49\x75\xfc\xc3"}), metadata())
        prog.discover()
        rets, _ = StackDepths(prog).walk(prog.functions[HELPER])
        self.assertEqual(rets, {HELPER + 4: {-4 * k for k in range(1, 9)} | {None}})

    def test_shared_return(self):
        # call OTHER; call HELPER; ret. OTHER jumps to the ret at OTHER+5,
        # HELPER pops eax and jumps there too: only HELPER's copy returns far.
        shared = OTHER + 5
        prog = Program(image({TEXT: call(TEXT, OTHER) + call(TEXT + 5, HELPER) + b"\xc3",
                              OTHER: jmp(OTHER, shared) + b"\xc3", HELPER: b"\x58" + jmp(HELPER + 1, shared)}),
                       metadata())
        code = emitted(prog)
        self.assertEqual(prog.far_rets, {(HELPER, shared)})
        self.assertEqual(code.count("rc::return_far("), 1)

    def test_frames_through_tail_jump(self):
        # TEXT: call OTHER; call MID; ret. OTHER: call HELPER; ret. MID: jmp HELPER.
        # Through MID's tail jump HELPER returns from TEXT, through OTHER it
        # returns from OTHER.
        prog = Program(image({TEXT: call(TEXT, OTHER) + call(TEXT + 5, MID) + b"\xc3",
                              OTHER: call(OTHER, HELPER) + b"\xc3", MID: jmp(MID, HELPER), HELPER: POP_RET}),
                       metadata())
        emitted(prog)
        self.assertEqual(prog.return_frames, {TEXT, OTHER, MID})

    def test_return_below_own_slot(self):
        # call HELPER; ret. HELPER: push eax; ret, which jumps to eax.
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: b"\x50\xc3"}), metadata())
        self.assertEqual(warnings_of(prog), [f"{HELPER:08x}: {HELPER + 1:08x}: ret with esp -4 pops an address the "
                                             f"function pushed (traps)"])
        self.assertEqual(prog.return_frames, set())

    def test_flag_returning_frame(self):
        # call OTHER; jz +0; ret. OTHER: call HELPER; cmp eax, eax; ret, which
        # publishes the flags its caller reads; HELPER's return from OTHER
        # would not.
        prog = Program(image({TEXT: call(TEXT, OTHER) + b"\x74\x00\xc3",
                              OTHER: call(OTHER, HELPER) + b"\x39\xc0\xc3",
                              HELPER: POP_RET}), metadata())
        with self.assertRaisesRegex(RecompileError, f"{HELPER:08x}: {HELPER + 1:08x}: ret with esp \\+4 can return "
                                                    f"from {OTHER:08x}, whose callers read flags it returns"):
            warnings_of(prog)


def override(va: int, name: str = "helper") -> dict[int, Override]:
    return {va: Override(name, va, (), "eax")}


def recompiled(va: int, name: str = "helper") -> dict[int, Override]:
    return {va: Override(name, va, (), "eax", True)}


class Overrides(unittest.TestCase):
    def test_no_body(self):
        # call HELPER; ret, and HELPER: ret, hand-written.
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: b"\xc3"}), metadata())
        code = emitted(prog, override(HELPER))
        # Calls name the address, whose thunk calls the hand-written function.
        self.assertIn(f"RC_SYNC_OUT; ut_{HELPER:08x}(c); RC_SYNC_IN;", code)
        self.assertIn(f"void ut_helper(rc::Cpu& c);\nvoid ut_{HELPER:08x}(rc::Cpu& c) {{ ut_helper(c); }}", code)
        self.assertIn(f"{{0x{HELPER:08x}u, ut_helper}},", code)
        self.assertNotIn("void ut_helper(rc::Cpu& c) {", code)

    def test_originals(self):
        # The shadow build's: the hand-written function's original too, under
        # a name of its own, and the table of them with where the result is,
        # what later code reads of ecx and edx and of its frame.
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: b"\xc3"}), metadata())
        ov = {HELPER: Override("helper", HELPER, (), "al", keeps_frame=((-8, 4),), keeps_registers=("edx",))}
        code = emitted(prog, ov, originals=True)
        self.assertIn("void ut_orig_helper(rc::Cpu& c) {", code)
        self.assertIn(f"void ut_helper(rc::Cpu& c);\nvoid ut_{HELPER:08x}(rc::Cpu& c) {{ ut_helper(c); }}", code)
        self.assertIn("static const rc::MemRange ut_kept_0[] = {{0xfffffff8u, 4u}};", code)
        self.assertIn(f"{{\"helper\", 0x{HELPER:08x}u, ut_orig_helper, rc::ShadowReturns::al, 0x1c0u, ut_kept_0, 1u}},",
                      code)
        self.assertIn("extern const uint32_t ut_original_count = 1u;", code)
        self.assertNotIn("ut_orig_helper", emitted(prog, ov))

    def test_other_files_unchanged(self):
        # call HELPER; call OTHER; ret, a file per function: hand-writing
        # HELPER changes its file alone, which every other includes.
        def files(overrides):
            prog = Program(image({TEXT: call(TEXT, HELPER) + call(TEXT + 5, OTHER) + b"\xc3", HELPER: b"\xc3",
                                  OTHER: b"\xc3"}), metadata())
            prog.discover()
            with tempfile.TemporaryDirectory() as out:
                emit_module(prog, "ut", out, overrides, insns_per_file=1)
                return {n: open(os.path.join(out, n)).read() for n in os.listdir(out)
                        if "_part_" in n or n.endswith("_funcs.h")}
        before, after = files({}), files(override(HELPER))
        self.assertEqual(before.keys(), after.keys())
        self.assertEqual([n for n in sorted(before) if before[n] != after[n]], ["ut_part_001.cpp"])

    def test_tail_jump(self):
        # jmp HELPER
        prog = Program(image({TEXT: jmp(TEXT, HELPER), HELPER: b"\xc3"}),
                       metadata(functions=[{"entry": f"{HELPER:x}"}]))
        self.assertIn(f"ut_{HELPER:08x}(c);\n    return;", emitted(prog, override(HELPER)))

    def refused(self, prog: Program, va: int, why: str):
        with self.assertRaisesRegex(RecompileError, f"override helper: {va:08x} {why}, which a hand-written"):
            emitted(prog, override(va))

    def test_returns_checked(self):
        # call HELPER; test al, al; ret, or with mov ecx, eax for the test,
        # and HELPER: mov al, 1; ret.
        def check(after: bytes, returns: str):
            prog = Program(image({TEXT: call(TEXT, HELPER) + after + b"\xc3", HELPER: b"\xb0\x01\xc3"}), metadata())
            prog.discover()
            check_returns(prog, {HELPER: Override("helper", HELPER, (), returns)}, registers.analyze(prog))

        check(b"\x84\xc0", "al")
        with self.assertRaisesRegex(RecompileError, f"override helper: {HELPER:08x} returns none, but its callers "
                                                    "read al after it"):
            check(b"\x84\xc0", "none")
        with self.assertRaisesRegex(RecompileError, "returns al, but its callers read ah, eax\\[16:31\\] after it"):
            check(b"\x8b\xc8", "al")
        # cmp ax, 0FFFFh; and movsx ecx, ax, then mov ecx, eax.
        check(b"\x66\x83\xf8\xff", "ax")
        check(b"\x0f\xbf\xc8", "ax")
        with self.assertRaisesRegex(RecompileError, "returns ax, but its callers read eax\\[16:31\\] after it"):
            check(b"\x8b\xc8", "ax")
        # mov al, [esi]; mov ecx, eax; and ecx, 0FFh: a merge, which reads
        # nothing of what HELPER left.
        check(b"\x8a\x06\x8b\xc8\x81\xe1\xff\x00\x00\x00", "al")

    def test_dead_args_checked(self):
        # push 1; push 2; call HELPER, then `after`, and HELPER: `body`, a
        # cdecl function of two stack arguments with dead_args.
        def check(after: bytes, body: bytes = b"\xc3", other: bytes = b"\xc3", taken: bool = False, tail: bool = False,
                  mid: bytes = b"\xc3"):
            code = {TEXT: b"\x6a\x01\x6a\x02" + call(TEXT + 4, HELPER) + after, HELPER: body, OTHER: other,
                    MID: jmp(MID, HELPER) if tail else mid, DATA + 0x20: struct.pack("<I", HELPER)}
            img = image(code)
            img.relocs = [DATA + 0x20] if taken else []
            prog = Program(img, metadata(functions=[{"entry": f"{va:x}"} for va in (HELPER, OTHER, MID)]))
            prog.discover()
            ovr = {HELPER: Override("helper", HELPER, ("int32", "int32"), "eax", dead_args=True),
                   OTHER: Override("other", OTHER, ("int32",), "eax")}
            check_dead_args(prog, ovr)

        def refused(why: str, after: bytes, **kw):
            with self.assertRaisesRegex(RecompileError, f"override helper: {HELPER:08x} has dead_args, but {why}"):
                check(after, **kw)

        add_esp_8, ret = b"\x83\xc4\x08", b"\xc3"
        at = f"after its call at {TEXT + 4:08x} "
        check(add_esp_8 + ret)
        # A push of OTHER's argument below them.
        check(b"\x6a\x03" + call(TEXT + 11, OTHER) + b"\x83\xc4\x0c" + ret)
        # mov eax, [esp+4], above them as soon as they are popped.
        check(add_esp_8 + b"\x8b\x44\x24\x04" + ret)
        refused(f"{at}{TEXT + 9:08x} reads them", b"\x8b\x44\x24\x04" + add_esp_8 + ret)
        # pop ecx; pop ecx.
        refused(f"{at}{TEXT + 9:08x} reads them", b"\x59\x59" + ret)
        # OTHER reads its argument only, but without one pushed that is theirs.
        refused(f"{at}{TEXT + 9:08x} calls code that may reach them", call(TEXT + 9, OTHER) + add_esp_8 + ret)
        # A recompiled function that addresses no stack arguments, then one
        # that reads its first: mov eax, [esp+4]; ret.
        check(call(TEXT + 9, MID) + add_esp_8 + ret)
        refused(f"{at}{TEXT + 9:08x} calls code that may reach them", call(TEXT + 9, MID) + add_esp_8 + ret,
                mid=b"\x8b\x44\x24\x04\xc3")
        # jz +0 first.
        refused(f"{at}{TEXT + 9:08x} branches before it pops them", b"\x74\x00" + add_esp_8 + ret)
        refused("pops its arguments", ret, body=b"\xc2\x08\x00")
        refused("its address is taken", add_esp_8 + ret, taken=True)
        refused(f"{MID:08x} jumps to it", add_esp_8 + ret, tail=True)

    def test_flags_on_entry(self):
        # cmp eax, ebx; call READER; ret
        prog = Program(image({TEXT: b"\x39\xd8" + call(TEXT + 2, READER) + b"\xc3", READER: READS_ZF}), metadata())
        self.refused(prog, READER, "reads zf on entry")

    def test_flags_returned(self):
        # call HELPER; jz +0; ret, and HELPER: cmp eax, ebx; ret
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\x74\x00\xc3", HELPER: b"\x39\xd8\xc3"}), metadata())
        self.refused(prog, HELPER, "returns a result in the flags")

    def test_far_return(self):
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: POP_RET}), metadata())
        self.refused(prog, HELPER, "returns through another stack slot than its caller's")
        self.refused(prog, TEXT, "can be left by a callee's return through another stack slot")

    def test_resume_points(self):
        # push ebp; mov ebp, esp; call SETJMP; pop ebp; ret
        prog = Program(image({TEXT: FRAME + call(TEXT + 3, SETJMP) + b"\x5d\xc3", SETJMP: b"\x33\xc0\xc3"}),
                       metadata(functions=[{"entry": f"{SETJMP:x}", "name": "__setjmp3"}]))
        self.refused(prog, TEXT, "has resume points that non-local jumps enter")

    def test_except_blocks(self):
        # The SEH prologue, nop, ret, with an __except block (ret) whose
        # filter is the function's own ret, as the CRT entry's filter follows
        # its call to exit: only exception dispatch, which never happens,
        # enters the block or calls the filter.
        filt, exc, table = TEXT + 22, TEXT + 0x60, DATA + 0x20
        prog = Program(image({TEXT: seh_prologue(table) + b"\x90\xc3", exc: b"\xc3", TEXT + 0x7f: b"\xc3",
                              table: struct.pack("<iII", -1, filt, exc)}), metadata())
        code = emitted(prog, override(TEXT))
        self.assertEqual((prog.functions[TEXT].resumes, prog.functions[TEXT].eh_filters), ([exc], [filt]))
        self.assertIn("void ut_helper(rc::Cpu& c);\n", code)
        self.assertNotIn("void ut_helper(rc::Cpu& c) {", code)
        self.assertNotIn(f"L_{exc:08x}", code)
        # The filter keeps its recompiled copy, which nothing calls.
        self.assertIn(f"void ut_{filt:08x}(rc::Cpu& c) {{", code)

    def test_except_block_and_setjmp(self):
        # The same with a call to setjmp, whose return longjmp can resume.
        exc, table = TEXT + 0x60, DATA + 0x20
        prog = Program(image({TEXT: seh_prologue(table) + call(TEXT + 21, SETJMP) + b"\xc3", exc: b"\xc3",
                              SETJMP: b"\x33\xc0\xc3", TEXT + 0x7f: b"\xc3",
                              table: struct.pack("<iII", -1, TEXT + 0x7f, exc)}),
                       metadata(functions=[{"entry": f"{SETJMP:x}", "name": "__setjmp3"}]))
        self.refused(prog, TEXT, "has resume points that non-local jumps enter")

    def test_catch_continuation(self):
        prog = ResumePoints.cxx_prog(b"\xb8" + struct.pack("<I", TEXT + 0x60) + b"\xc3")
        code = emitted(prog, override(TEXT))
        self.assertEqual(prog.functions[TEXT].eh_resumes, [TEXT + 0x60])
        self.assertNotIn("void ut_helper(rc::Cpu& c) {", code)

    def test_filter_of_another_function(self):
        # Code shared with the filter of another function's scope table is
        # shared as any other: call OTHER; call HELPER; ret, and OTHER's
        # filter is HELPER's ret.
        exc, table = TEXT + 0x60, DATA + 0x20
        prog = Program(image({TEXT: call(TEXT, OTHER) + call(TEXT + 5, HELPER) + b"\xc3", HELPER: b"\x90\xc3",
                              OTHER: seh_prologue(table) + b"\xc3", exc: b"\xc3", TEXT + 0x7f: b"\xc3",
                              table: struct.pack("<iII", -1, HELPER + 1, exc)}), metadata())
        self.refused(prog, HELPER, f"shares code with {HELPER + 1:08x}")

    def test_shared_code(self):
        # call HELPER; call MID; ret: OTHER jumps into the middle of HELPER (nop; ret).
        prog = Program(image({TEXT: call(TEXT, HELPER) + call(TEXT + 5, OTHER) + b"\xc3", HELPER: b"\x90\xc3",
                              OTHER: jmp(OTHER, HELPER + 1)}), metadata())
        self.refused(prog, HELPER, f"shares code with {OTHER:08x}")

    def test_shared_with_unreachable(self):
        # call HELPER; ret: OTHER, which only the metadata knows, jumps into
        # the middle of HELPER (nop; ret), as a C runtime function falls into
        # the body of an entry that nothing calls. Once something calls
        # OTHER, its copy of the code runs.
        code = {TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: b"\x90\xc3", OTHER: jmp(OTHER, HELPER + 1)}
        prog = Program(image(code), metadata(functions=[{"entry": f"{OTHER:x}"}]))
        self.assertNotIn("void ut_helper(rc::Cpu& c) {", emitted(prog, override(HELPER)))
        prog = Program(image(code), metadata(functions=[{"entry": f"{OTHER:x}"}]))
        prog.code_pointers.add(OTHER)
        self.refused(prog, HELPER, f"shares code with {OTHER:08x}")

    def test_shared_with_stray_pointer(self):
        # call HELPER; ret, and a dword of data that points into the middle
        # of HELPER (nop; ret), which the scan for code pointers takes for an
        # entry, as 0x004c002c in City_can_build_improvement: shared,
        # unless the override says it is a stray; a stray that the scan does
        # not take from its code is refused.
        code = {TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: b"\x90\xc3", DATA + 0x20: struct.pack("<I", HELPER + 1)}
        self.refused(Program(image(code), metadata()), HELPER, f"shares code with {HELPER + 1:08x}")
        stray = lambda a: {HELPER: Override("helper", HELPER, (), "eax", strays=(a,))}
        self.assertNotIn("void ut_helper(rc::Cpu& c) {", emitted(Program(image(code), metadata()), stray(HELPER + 1)))
        with self.assertRaisesRegex(RecompileError, f"its stray {HELPER:08x} is no entry"):
            emitted(Program(image(code), metadata()), stray(HELPER))

    def test_shared_with_hand_written(self):
        # call HELPER; call OTHER; ret, and OTHER jumps into the middle of
        # HELPER: hand-written both, nothing of the code stays recompiled.
        prog = Program(image({TEXT: call(TEXT, HELPER) + call(TEXT + 5, OTHER) + b"\xc3", HELPER: b"\x90\xc3",
                              OTHER: jmp(OTHER, HELPER + 1)}), metadata())
        code = emitted(prog, override(HELPER) | override(OTHER, "other"))
        self.assertNotIn("void ut_helper(rc::Cpu& c) {", code)
        self.assertNotIn("void ut_other(rc::Cpu& c) {", code)

    def test_shared_past_noreturn(self):
        # call HELPER; call OTHER; ret, and HELPER: call MID; nop, which falls
        # into OTHER (nop; ret): shared, unless MID never returns, as
        # arena_alloc calls exit before the next function.
        prog = Program(image({TEXT: call(TEXT, HELPER) + call(TEXT + 5, OTHER) + b"\xc3",
                              HELPER: call(HELPER, MID) + b"\x90" * (OTHER - HELPER - 5), OTHER: b"\x90\xc3",
                              MID: b"\xc3"}), metadata())
        self.refused(prog, HELPER, f"shares code with {OTHER:08x}")
        exits = {MID: Override("exit", MID, (), "eax", True, noreturn=True)}
        code = emitted(prog, override(HELPER) | exits)
        self.assertIn("void ut_helper(rc::Cpu& c);\n", code)
        self.assertNotIn("void ut_helper(rc::Cpu& c) {", code)

    def test_not_a_function(self):
        prog = Program(image({TEXT: b"\x90\xc3"}), metadata())
        with self.assertRaisesRegex(RecompileError, f"override helper: {TEXT + 1:08x} is not the entry"):
            emitted(prog, override(TEXT + 1))

    def test_recompiled_keeps_body(self):
        # call HELPER; ret, and HELPER: ret, which hand-written code calls.
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: b"\xc3"}), metadata())
        code = emitted(prog, recompiled(HELPER))
        self.assertIn(f"RC_SYNC_OUT; ut_{HELPER:08x}(c); RC_SYNC_IN;", code)
        self.assertIn("void ut_helper(rc::Cpu& c);\n", code)
        self.assertIn("void ut_helper(rc::Cpu& c) {", code)
        self.assertIn(f"void ut_{HELPER:08x}(rc::Cpu& c) {{ ut_helper(c); }}", code)
        self.assertIn(f"{{0x{HELPER:08x}u, ut_helper}},", code)

    def test_recompiled_refused(self):
        # A recompiled function may share code, but it must return to its
        # hand-written caller, without flags.
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\x74\x00\xc3", HELPER: b"\x39\xd8\xc3"}), metadata())
        with self.assertRaisesRegex(RecompileError, f"recompiled helper: {HELPER:08x} returns a result in the "
                                                    "flags, which a hand-written caller cannot handle"):
            emitted(prog, recompiled(HELPER))
        prog = Program(image({TEXT: call(TEXT, HELPER) + b"\xc3", HELPER: POP_RET}), metadata())
        with self.assertRaisesRegex(RecompileError, f"recompiled helper: {HELPER:08x} does not always return"):
            emitted(prog, recompiled(HELPER))
        prog = Program(image({TEXT: call(TEXT, HELPER) + call(TEXT + 5, OTHER) + b"\xc3", HELPER: b"\x90\xc3",
                              OTHER: jmp(OTHER, HELPER + 1)}), metadata())
        self.assertIn("void ut_helper(rc::Cpu& c) {", emitted(prog, recompiled(HELPER)))


def with_levels(text: str) -> str:
    """`text` with level = "faithful" in each table of a hand-written
    function that has no level, for the tests of the other keys."""
    out = []
    for k, part in enumerate(re.split(r"^(?=\[)", text, flags=re.M)):
        head, _, body = part.partition("\n")
        if k and not head.startswith(("[globals]", "[imports")) and "level =" not in body and \
                "recompiled = true" not in body:
            part = f'{head}\nlevel = "faithful"\n{body}'
        out.append(part)
    return "".join(out)


class OverridesList(unittest.TestCase):
    def load(self, text: str, levels: bool = True) -> dict[int, Override]:
        with tempfile.NamedTemporaryFile("w", suffix=".toml", delete=False) as f:
            f.write(with_levels(text) if levels else text)
        try:
            return load_overrides(f.name)
        finally:
            os.unlink(f.name)

    def test_load(self):
        text = '[strlen]\naddress = 0x401000\nargs = ["string"]\n[other]\naddress = 0x403000\n'
        self.assertEqual(self.load(text), {0x401000: Override("strlen", 0x401000, ("string",), "eax", level="faithful"),
                                           0x403000: Override("other", 0x403000, (), "eax", level="faithful")})

    def test_address(self):
        for text, error in [("[f]\n", r"\[f\] has address = None, not an address"),
                            ("[f]\naddress = 0\n", r"\[f\] has address = 0, not an address"),
                            ("[f]\naddress = 0x100000000\n", "address = 4294967296, not an address"),
                            ("[f]\naddress = true\n", r"\[f\] has address = True, not an address"),
                            ('[f]\naddress = "a"\n', r"\[f\] has address = 'a', not an address")]:
            with self.subTest(text), self.assertRaisesRegex(RecompileError, error):
                self.load(text)

    def test_frame(self):
        self.assertTrue(self.load("[f]\naddress = 0x401000\nframe = true\n")[0x401000].frame)
        with self.assertRaisesRegex(RecompileError, "frame = 1, not true or false"):
            self.load("[f]\naddress = 0x401000\nframe = 1\n")

    def test_keeps(self):
        text = '[f]\naddress = 0x401000\nkeeps.frame = [[-4, 4]]\nkeeps.registers = ["ch"]\n'
        ov = self.load(text)[0x401000]
        self.assertEqual((ov.keeps_frame, ov.keeps_registers), (((-4, 4),), ("ch",)))
        for keeps, error in [("{ frame = [[-4, 0]] }", "keeps frame = .*, not a list of"),
                             ("{ frame = [[-4]] }", "not a list of"),
                             ('{ registers = ["eax"] }', "keeps registers = .*, not parts of ecx and edx"),
                             ('{ registers = ["cx[0:3]"] }', "not parts of ecx and edx"),
                             ("{ stack = [] }", "not a table of frame and registers"),
                             ("[]", "not a table of frame and registers")]:
            with self.subTest(keeps), self.assertRaisesRegex(RecompileError, error):
                self.load(f"[f]\naddress = 0x401000\nkeeps = {keeps}\n")
        with self.assertRaisesRegex(RecompileError, "frame = true keeps all of it"):
            self.load("[f]\naddress = 0x401000\nframe = true\nkeeps = { frame = [[-4, 4]] }\n")

    def test_stray(self):
        self.assertEqual(self.load("[f]\naddress = 0x401000\nstray = [0x401004]\n")[0x401000].strays, (0x401004,))
        for stray in ("{ a = [0x401004] }", "[true]", '["a"]'):
            with self.subTest(stray), self.assertRaisesRegex(RecompileError, "not a list of addresses"):
                self.load(f"[f]\naddress = 0x401000\nstray = {stray}\n")

    def test_check_keeps(self):
        from .gen_overrides import check_keeps
        ov = Override("f", 0x401000, (), "eax", keeps_frame=((-8, 4),), keeps_registers=("ch",), level="faithful")
        read = {"frame": [[-7, 2]], "registers": ["ch"]}
        check_keeps("t", ov, read)
        for read, error in [({"frame": [[-5, 2]], "registers": []}, r"frame \[\[-5, 2\]\]"),
                            ({"frame": [], "registers": ["ecx[16:31]"]}, r"registers \['ecx\[16:31\]'\]"),
                            (None, "predates it")]:
            with self.subTest(read=read), self.assertRaisesRegex(ValueError, error):
                check_keeps("t", ov, read)
        self.assertEqual(registers.part_bits(0o5), 0xFFFF00FF)

    def test_precision(self):
        self.assertEqual(self.load("[f]\naddress = 0x401000\n")[0x401000].precision, (53,))
        self.assertEqual(self.load("[f]\naddress = 0x401000\nreturns = \"st0\"\nprecision = [24, 64]\n")[0x401000],
                         Override("f", 0x401000, (), "st0", precision=(24, 64), level="faithful"))

    def test_recompiled(self):
        self.assertEqual(self.load("[_getptd]\naddress = 0x401000\nrecompiled = true\n"),
                         {0x401000: Override("_getptd", 0x401000, (), "eax", True)})
        self.assertTrue(self.load("[exit]\naddress = 0x401000\nrecompiled = true\nnoreturn = true\n")[0x401000]
                        .noreturn)
        # A hand-written one too.
        self.assertTrue(self.load("[exit]\naddress = 0x401000\nnoreturn = true\n")[0x401000].noreturn)

    def test_dedicated(self):
        # An override that a dedicated test of the tester's covers.
        self.assertEqual(self.load('[f]\naddress = 0x401000\ntest = "dcl"\nframe = true\n')[0x401000],
                         Override("f", 0x401000, (), "eax", frame=True, test="dcl", level="faithful"))

    def test_level(self):
        # Every hand-written function has one; a recompiled one has none.
        self.assertEqual(self.load('[f]\naddress = 0x401000\nlevel = "native"\n', levels=False)[0x401000].level,
                         "native")
        self.assertEqual(self.load("[f]\naddress = 0x401000\nrecompiled = true\n", levels=False)[0x401000].level, "")
        for text, error in [("[f]\naddress = 1\n", r"\[f\] has no level, not one of faithful, readable, native"),
                            ('[f]\naddress = 1\nlevel = "done"\n', "level = 'done', not one of faithful"),
                            ('[f]\naddress = 1\ntest = "dcl"\n', "has no level"),
                            ('[f]\naddress = 1\nrecompiled = true\nlevel = "faithful"\n', "unknown keys level")]:
            with self.subTest(error), self.assertRaisesRegex(RecompileError, error):
                self.load(text, levels=False)

    def test_errors(self):
        for text, error in [("[00401000]\naddress = 1\n", "not a C identifier"),
                            ("[f]\naddress = 1\nsize = 4\n", "unknown keys size"),
                            ("[f]\naddress = 1\nreturns = \"st1\"\n", "returns 'st1'"),
                            ("[f]\naddress = 1\nprecision = [32]\n", r"precision = \[32\], not a list"),
                            ("[f]\naddress = 1\nprecision = []\n", r"precision = \[\], not a list"),
                            ("[f]\naddress = 1\nprecision = [24, 24]\n", "not a list of distinct"),
                            ("[f]\naddress = 1\nrecompiled = 1\n", "recompiled = 1, not true or false"),
                            ("[f]\naddress = 1\nrecompiled = true\nargs = []\n", "unknown keys args"),
                            ("[f]\naddress = 1\ntest = \"dcl\"\nnoreturn = true\n", "unknown keys noreturn"),
                            ("[f]\naddress = 1\nrecompiled = true\nnoreturn = 1\n", "noreturn = 1, not true"),
                            ('[f]\naddress = 1\ntest = "x"\n', "test = 'x', not one of dcl"),
                            ('[f]\naddress = 1\ntest = "dcl"\nargs = []\n', "unknown keys args"),
                            ('[f]\naddress = 1\ndropped = true\nargs = []\n', "unknown keys args"),
                            ('[f]\naddress = 1\ndropped = 1\n', "has dropped = 1, not true or false"),
                            ("[f]\naddress = 1\n[g]\naddress = 1\n", r"\[g\] and \[f\] are both 00000001")]:
            with self.subTest(error), self.assertRaisesRegex(RecompileError, error):
                self.load(text)

    # Addresses in the data page of image(), for names().
    GLOBALS = (f'[globals]\nmode = {{ address = {DATA + 0x10:#x} }}\n'
               f'table = {{ address = {DATA + 0x30:#x}, size = 0x40 }}\n')
    IMPORTS = '[imports]\nkernel32 = ["TlsGetValue"]\n"USER32.dll" = ["MessageBoxA"]\n'
    NAMED_IMPORTS = [Import("KERNEL32.dll", "TlsGetValue", DATA + 0x800), Import("KERNEL32.dll", "TlsSetValue",
                                                                                 DATA + 0x804),
                     Import("USER32.dll", "MessageBoxA", DATA + 0x900)]

    def names(self, text: str, imports: list[Import] = NAMED_IMPORTS) -> Names:
        img = image({})
        img.imports = imports
        with tempfile.NamedTemporaryFile("w", suffix=".toml", delete=False) as f:
            f.write(text)
        try:
            return load_names(f.name, img)
        finally:
            os.unlink(f.name)

    def test_globals_set(self):
        # The tester sets a function's globals; the tables are not functions.
        text = self.GLOBALS + self.IMPORTS + '[f]\naddress = 0x401000\nglobals = { mode = "int32" }\n'
        self.assertEqual(self.load(text), {0x401000: Override("f", 0x401000, (), "eax", False,
                                                              (("mode", "int32"),), level="faithful")})
        self.assertEqual(self.load('[f]\naddress = 0x401000\nthread = { 0x18 = "pointer-or-null" }\n'),
                         {0x401000: Override("f", 0x401000, (), "eax", thread=((0x18, "pointer-or-null"),),
                                             level="faithful")})
        # A dword in a global, after the global.
        text2 = self.GLOBALS + '[f]\naddress = 0x401000\nglobals = { table = "int32", "table+0x3c" = "pointer" }\n'
        self.assertEqual(self.load(text2)[0x401000].globals, (("table", "int32"), ("table+0x3c", "pointer")))
        for field_, error in [("table+0x3d", "past the end of table"), ("mode+4", "past the end of mode"),
                              ("table+x", "not a global or <global>\\+<offset>"),
                              ("other+4", "which \\[globals\\] does not list")]:
            with self.subTest(field_), self.assertRaisesRegex(RecompileError, error):
                self.load(self.GLOBALS + f'[f]\naddress = 0x401000\nglobals = {{ "{field_}" = "int32" }}\n')

    def test_names(self):
        imports = {"TlsGetValue": ("KERNEL32.dll", DATA + 0x800), "MessageBoxA": ("USER32.dll", DATA + 0x900)}
        self.assertEqual(self.names(self.GLOBALS + self.IMPORTS),
                         Names({"mode": DATA + 0x10, "table": DATA + 0x30}, imports, {"table": 0x40}))

    def test_names_refused(self):
        # An import that the image lacks is a mistake; so is a global outside
        # the image's data.
        for text, imports, error in [
                (self.IMPORTS, self.NAMED_IMPORTS[:1], "import user32!MessageBoxA is not in the image's import table"),
                ('[imports]\nuser32 = ["TlsGetValue"]\n', self.NAMED_IMPORTS, "import user32!TlsGetValue is not"),
                (f'[globals]\ncode = {{ address = {TEXT:#x} }}\n', [], f"global code at {TEXT:08x} is not data"),
                (f'[globals]\nfar = {{ address = {DATA + 0x1000:#x} }}\n', [], "global far .* is not data"),
                (f'[globals]\nlong = {{ address = {DATA + 0xff0:#x}, size = 0x20 }}\n', [],
                 "global long .* is not data")]:
            with self.subTest(error), self.assertRaisesRegex(RecompileError, error):
                self.names(text, imports)

    def test_header(self):
        text = names_header(Names({"mode": 0x9d24e4}, {"TlsGetValue": ("KERNEL32.dll", 0x682108)},
                                  entries={"_lock": 0x66cf25}), "test")
        self.assertIn("namespace civ3::entries {\ninline constexpr uint32_t _lock = 0x0066cf25u;\n}", text)
        self.assertIn("namespace civ3::globals {\ninline constexpr uint32_t mode = 0x009d24e4u;\n}", text)
        self.assertIn("namespace civ3::imports {\n"
                      "inline constexpr uint32_t TlsGetValue = 0x00682108u; // KERNEL32.dll\n}", text)

    def test_names_errors(self):
        for text, error in [("globals = 1\n", r"\[globals\] is not a table"),
                            ("imports = []\n", r"\[imports\] is not a table"),
                            ("[globals]\nmode = 0x9d24e4\n", "global mode is not a C identifier with a table"),
                            ("[globals]\nmode = { address = 1, xbox = 2 }\n", "global mode has unknown keys xbox"),
                            ("[globals]\nmode = { size = 4 }\n", "global mode has no address"),
                            ("[globals]\nmode = { address = -1 }\n", "global mode has address = -1, not an address"),
                            ("[globals]\nmode = { address = 0 }\n", "global mode has address = 0, not an address"),
                            ("[globals]\nmode = { address = 0x100000000 }\n",
                             "has address = 4294967296, not an address"),
                            ("[globals]\nmode = { address = true }\n",
                             "global mode has address = True, not an address"),
                            ("[globals]\nmode = { address = 1, size = 0 }\n", "global mode has size = 0, not a size"),
                            ('[globals]\nmode = { address = "a" }\n',
                             "global mode has address = 'a', not an address"),
                            ("[globals]\n\"a-b\" = { address = 1 }\n", "global a-b is not a C identifier"),
                            ('[imports]\nkernel32 = "TlsGetValue"\n', "imports from kernel32 are not a list"),
                            ('[imports]\nkernel32 = ["Tls-GetValue"]\n', "import kernel32!Tls-GetValue is not a C"),
                            ('[imports]\nkernel32 = ["Sleep"]\nuser32 = ["Sleep"]\n', "import Sleep is listed twice"),
                            ('[f]\naddress = 1\nglobals = { mode = "int32" }\n',
                             r"\[f\] sets global mode, which \[globals\] does not list"),
                            (self.GLOBALS + '[f]\naddress = 1\nglobals = ["mode"]\n', "not a table of kinds"),
                            (self.GLOBALS + '[f]\naddress = 1\nglobals = { mode = 1 }\n', "not a table of kinds"),
                            ('[f]\naddress = 1\nrecompiled = true\nglobals = {}\n', "unknown keys globals"),
                            ('[f]\naddress = 1\nthread = { 0x18 = 1 }\n', "has thread = .*, not a table of kinds"),
                            ('[f]\naddress = 1\nthread = { x = "int32" }\n', "sets thread field 'x', not a byte"),
                            ('[f]\naddress = 1\nrecompiled = true\nthread = {}\n', "unknown keys thread")]:
            with self.subTest(error), self.assertRaisesRegex(RecompileError, error):
                self.load(text)


class Report(unittest.TestCase):
    """The progress report's areas (report.py)."""

    def test_library(self):
        # The library is what its entry reaches, by calls and the code
        # addresses it takes, short of the C runtime; game code that calls
        # into it past the entry shows.
        lib, inner, callback, leaked, crt = TEXT + 0x100, TEXT + 0x120, TEXT + 0x140, TEXT + 0x160, TEXT + 0x200
        prog = Program(image({TEXT: call(TEXT, lib) + call(TEXT + 5, leaked) + b"\xc3",
                              lib: call(lib, inner) + b"\x68" + struct.pack("<I", callback) + b"\x58\xc3",
                              inner: call(inner, crt) + call(inner + 5, leaked) + b"\xc3",
                              callback: b"\xc3", leaked: b"\xc3", crt: b"\xc3"}), metadata())
        prog.discover()
        areas = {"crt": [crt, crt + 0x100]}
        (got,) = libraries(prog, areas | {"libraries": {"x": {"title": "X", "addresses": [lib]}}}, {})
        self.assertEqual((got.functions, got.leaks), ({lib, inner, callback, leaked}, {leaked: {TEXT}}))
        with self.assertRaisesRegex(RecompileError, "library x has entries 00404123, which are not functions"):
            libraries(prog, areas | {"libraries": {"x": {"title": "X", "addresses": [lib + 0x23]}}}, {})

    def test_dominators(self):
        # 0 -> 1 -> 3, 0 -> 2 -> 3, 3 -> 4: 3 joins two paths.
        self.assertEqual(dominators({0: {1, 2}, 1: {3}, 2: {3}, 3: {4}}, 0), {0: 0, 1: 0, 2: 0, 3: 0, 4: 3})

    def test_subsystems(self):
        # main calls a and c; a calls b and d; b calls e; c calls d; the
        # vtable at slot holds v, which calls f. A function is the nearest
        # seed's that is on every path to it: e is b's subsystem's, not a's,
        # and d, which c reaches too, is none's.
        a, b, c, d, e, v, f = (TEXT + 0x100 + 0x20 * k for k in range(7))
        slot = DATA + 0x200
        prog = Program(image({TEXT: call(TEXT, a) + call(TEXT + 5, c) + b"\xc3",
                              a: call(a, b) + call(a + 5, d) + b"\xc3", b: call(b, e) + b"\xc3",
                              c: call(c, d) + b"\xc3", d: b"\xc3", e: b"\xc3", v: call(v, f) + b"\xc3",
                              f: b"\xc3", slot: struct.pack("<I", v)}), metadata())
        prog.discover()
        table = {"subsystems": {"one": {"title": "One", "entries": ["f_a*"]},
                                "two": {"title": "Two", "addresses": [b]},
                                "three": {"title": "Three", "vtables": [[slot, 1]]}}}
        subs, found = subsystems(prog, table, {"f_a": a}, set())
        self.assertEqual([(s.name, s.seeds) for s in subs], [("one", {a}), ("two", {b}), ("three", {v})])
        self.assertEqual(found, {a: "one", b: "two", e: "two", v: "three", f: "three"})
        # What is outside, as the C runtime, is no subsystem's.
        self.assertEqual(subsystems(prog, table, {"f_a": a}, {e, f})[1],
                         {a: "one", b: "two", v: "three"})
        # A seed that two subsystems list is neither's: b is a's then.
        table["subsystems"]["one"]["addresses"] = [b]
        self.assertEqual(subsystems(prog, table, {"f_a": a}, set())[1],
                         {a: "one", b: "one", e: "one", v: "three", f: "three"})
        # But one that a subsystem names, rather than matches by a pattern,
        # is that one's: b is two's again.
        table["subsystems"]["one"] = {"title": "One", "entries": ["f_*"]}
        table["subsystems"]["two"] = {"title": "Two", "entries": ["f_b"]}
        self.assertEqual(subsystems(prog, table, {"f_a": a, "f_b": b}, set())[1],
                         {a: "one", b: "two", e: "two", v: "three", f: "three"})
        # Or another's address, and outside it is still no subsystem's.
        table["subsystems"]["three"]["addresses"] = [b]
        self.assertEqual(subsystems(prog, table, {"f_a": a, "f_b": b}, set())[1],
                         {a: "one", b: "two", e: "two", v: "three", f: "three"})
        self.assertEqual(subsystems(prog, table, {"f_a": a, "f_b": b}, {b, e})[1],
                         {a: "one", v: "three", f: "three"})
        # One that two subsystems name is neither's.
        table["subsystems"]["three"] = {"title": "Three", "entries": ["f_b"]}
        self.assertEqual(subsystems(prog, table, {"f_a": a, "f_b": b}, set())[1],
                         {a: "one", b: "one", e: "one"})
        with self.assertRaisesRegex(RecompileError, "subsystem one's entry g_\\* is no function"):
            subsystems(prog, {"subsystems": {"one": {"title": "One", "entries": ["g_*"]}}}, {"f_a": a},
                       set())
        with self.assertRaisesRegex(RecompileError, "subsystem one has 00404123, which is not a function"):
            subsystems(prog, {"subsystems": {"one": {"title": "One", "addresses": [TEXT + 0x123]}}}, {},
                       set())
        with self.assertRaisesRegex(RecompileError, "vtable 00405200 has 00000000 in slot 0x4"):
            subsystems(prog, {"subsystems": {"one": {"title": "One", "vtables": [[slot, 2]]}}}, {}, set())

    def test_folders(self):
        with tempfile.TemporaryDirectory() as src:
            os.makedirs(os.path.join(src, "crt"))
            with open(os.path.join(src, "crt", "a.cpp"), "w") as f:
                f.write("CIV3_HAND_WRITTEN(_getptd);\nCIV3_CDECL(strlen) {\n}\nCIV3_THISCALL(f, 1) {\n}\n")
            self.assertEqual(folders(src), {"strlen": "C runtime", "f": "C runtime"})
            os.makedirs(os.path.join(src, "misc"))
            with open(os.path.join(src, "misc", "b.cpp"), "w") as f:
                f.write("CIV3_REGISTERS(g) {\n}\n")
            with self.assertRaisesRegex(RecompileError, "g is in civ3/misc, which has no area"):
                folders(src)


class DroppedLibraries(unittest.TestCase):
    """The libraries that are dropped rather than rewritten (libraries.py)."""

    LIB, INNER, CRT = TEXT + 0x100, TEXT + 0x120, TEXT + 0x200

    def areas(self, output=()) -> dict:
        return {"crt": [self.CRT, self.CRT + 0x100],
                "libraries": {"x": {"title": "X", "issue": 1, "entries": ["lib"], "output": list(output)}}}

    def program(self, game: bytes = b"") -> Program:
        # The game calls the library's entry, which calls a function of its
        # own and the C runtime.
        prog = Program(image({TEXT: call(TEXT, self.LIB) + game + b"\xc3",
                              self.LIB: call(self.LIB, self.INNER) + b"\xc3",
                              self.INNER: call(self.INNER, self.CRT) + b"\xc3", self.CRT: b"\xc3"}), metadata())
        prog.discover()
        return prog

    def entry(self, is_dropped: bool = True) -> dict[int, Override]:
        return {self.LIB: Override("lib", self.LIB, (), "eax", level="readable", dropped=is_dropped)}

    def test_dropped(self):
        prog = self.program()
        self.assertEqual(dropped(prog, self.areas(), self.entry()), Dropped({self.INNER}, set()))
        # Not until every entry has dropped = true, and not without overrides.
        self.assertEqual(dropped(prog, self.areas(), self.entry(False)), Dropped(set(), set()))
        self.assertEqual(dropped(prog, self.areas(), {}), Dropped(set(), set()))
        with tempfile.TemporaryDirectory() as out:
            emit_module(prog, "ut", out, self.entry(), dropped={self.INNER})
            code = ""
            for n in sorted(os.listdir(out)):
                if "_part_" in n or n.endswith(("_module.cpp", "_funcs.h")):
                    with open(os.path.join(out, n)) as f:
                        code += f.read()
        self.assertIn(f"{{0x{self.LIB:08x}u, ut_lib}},", code)
        self.assertNotIn(f"ut_{self.INNER:08x}", code)
        self.assertIn(f"ut_{self.CRT:08x}", code)

    def test_refused(self):
        # Game code that calls the library past its entry, or takes the
        # address of one of its functions, keeps it.
        prog = self.program(call(TEXT + 5, self.INNER))
        with self.assertRaisesRegex(RecompileError, f"{TEXT:08x}, outside it, calls its {self.INNER:08x}"):
            dropped(prog, self.areas(), self.entry())
        prog = self.program(b"\x68" + struct.pack("<I", self.INNER) + b"\x58")
        with self.assertRaisesRegex(RecompileError, f"{TEXT:08x}, outside it, takes the address of its "
                                                    f"{self.INNER:08x}"):
            dropped(prog, self.areas(), self.entry())
        with self.assertRaisesRegex(RecompileError, r"\[crt\] has dropped = true, but it is the entry of no "):
            dropped(prog, self.areas(),
                    self.entry() | {self.CRT: Override("crt", self.CRT, (), "eax", level="readable", dropped=True)})

    def test_code(self):
        # A library given by its code is all of it, what nothing reaches
        # too, and an entry that nothing reaches keeps a body that traps.
        dead = TEXT + 0x180
        prog = Program(image({TEXT: call(TEXT, self.LIB) + call(TEXT + 5, self.INNER) + b"\xc3",
                              self.LIB: call(self.LIB, self.CRT) + b"\xc3", self.INNER: b"\xc3",
                              dead: call(dead, self.LIB) + b"\xc3", self.CRT: b"\xc3"}),
                       metadata(functions=[{"entry": f"{dead:x}"}]))
        prog.discover()
        areas = self.areas()
        areas["libraries"]["x"] |= {"code": [[self.LIB, self.CRT]], "unreachable": [self.INNER]}
        self.assertEqual(dropped(prog, areas, self.entry()), Dropped({dead}, {self.INNER}))
        with tempfile.TemporaryDirectory() as out:
            emit_module(prog, "ut", out, self.entry(), dropped={dead}, traps={self.INNER})
            code = ""
            for n in sorted(os.listdir(out)):
                if "_part_" in n:
                    with open(os.path.join(out, n)) as f:
                        code += f.read()
        self.assertIn(f"rc::trap(c, 0x{self.INNER:08x}u, \"an entry of a dropped library", code)
        self.assertNotIn(f"ut_{dead:08x}", code)
        with self.assertRaisesRegex(RecompileError, r"\[lib\] is hand-written, but .* as an entry nothing reaches"):
            areas["libraries"]["x"]["unreachable"].append(self.LIB)
            dropped(prog, areas, self.entry())
        areas["libraries"]["x"]["unreachable"] = [self.INNER]
        areas["libraries"]["x"]["code"] = [[self.INNER, self.CRT]]
        with self.assertRaisesRegex(RecompileError, f"library x has entries {self.LIB:08x} outside its code"):
            dropped(prog, areas, self.entry())

    def test_unhashed(self):
        self.assertEqual(unhashed(self.areas([[0x500010, 4], [0x500000, 8]])),
                         [(0x500000, 8), (0x500010, 4)])
        self.assertEqual(unhashed(self.areas()), [])
        with self.assertRaisesRegex(RecompileError, r"library x has output \[5242880\], not"):
            unhashed(self.areas([[0x500000]]))


class Strays(unittest.TestCase):
    """overrides.toml's [strays] (load_strays, check_strays) and the report's
    shared code (libraries.shared)."""
    FN = TEXT + 0x100

    def load(self, text):
        with tempfile.NamedTemporaryFile("w", suffix=".toml", delete=False) as f:
            f.write(text)
        try:
            return load_strays(f.name)
        finally:
            os.unlink(f.name)

    def test_load(self):
        self.assertEqual(self.load("[strays]\n0x00401000 = [0x401004]\n"), {0x401000: (0x401004,)})
        self.assertEqual(self.load("[f]\naddress = 1\n"), {})
        for bad, err in (("[strays]\nf = [1]\n", "not the address"), ("[strays]\n0x0g = [1]\n", "not the address"),
                         ("[strays]\n0x401000 = []\n", "not a list"), ("[strays]\n0x401000 = [true]\n", "not a list"),
                         ("strays = 1\n", "not a table")):
            with self.subTest(bad), self.assertRaisesRegex(RecompileError, err):
                self.load(bad)

    def test_check(self):
        # FN: mov eax, imm32; ret. Data points at its second byte (inside the
        # mov) and at its ret.
        fn = self.FN
        code = {TEXT: call(TEXT, fn) + b"\xc3", fn: b"\xb8\x01\x02\x03\x04\xc3",
                DATA + 0x20: struct.pack("<II", fn + 1, fn + 5)}
        prog = Program(image(code), metadata())
        prog.discover()
        self.assertIn(fn + 5, prog.scanned)
        # The scan takes none inside an instruction of a function it knows,
        # but one it builds later can cover it (0x00544450); as if it did:
        prog.scanned.add(fn + 1)
        check_strays(prog, {fn: (fn + 1, fn + 5)}, {})
        for strays, err in (({fn: (fn,)}, "no entry"), ({TEXT: (fn + 5,)}, "no entry"),
                            ({fn + 2: (fn + 5,)}, "not the entry of a function")):
            with self.subTest(strays), self.assertRaisesRegex(RecompileError, err):
                check_strays(prog, strays, {})
        with self.assertRaisesRegex(RecompileError, "hand-written"):
            check_strays(prog, {fn: (fn + 5,)}, {fn: Override("helper", fn, (), "eax")})

    def test_shared(self):
        # main calls a and c; a and c call d; d calls e; b, which nothing
        # calls, calls e too. d is reached only through the subsystems' a and
        # c; e also through b, which no subsystem has.
        a, b, c, d, e = (TEXT + 0x100 + 0x20 * k for k in range(5))
        prog = Program(image({TEXT: call(TEXT, a) + call(TEXT + 5, c) + b"\xc3", a: call(a, d) + b"\xc3",
                              c: call(c, d) + b"\xc3", d: call(d, e) + b"\xc3", b: call(b, e) + b"\xc3",
                              e: b"\xc3", DATA + 0x40: struct.pack("<I", b)}), metadata())
        prog.discover()
        table = {"subsystems": {"one": {"title": "One", "addresses": [a]}, "two": {"title": "Two", "addresses": [c]}}}
        _, found = subsystems(prog, table, {}, set())
        self.assertEqual(found, {a: "one", c: "two"})
        self.assertEqual(shared(prog, found, set()), {d})
        # Without b, e is shared too; as a stray, b is no function.
        self.assertEqual(shared(prog, found, {b}), {d, e})
        _, found = subsystems(prog, table, {}, set(), {b})
        self.assertEqual(found, {a: "one", c: "two"})


class CompiledImports(unittest.TestCase):
    def imports(self, first: str, source: bool = False):
        from . import accelerate, state
        from .options import default_build_dir

        if not source and accelerate.SOURCE:
            self.skipTest("native tester mode")
        root = str(Path(__file__).resolve().parents[3])
        with tempfile.TemporaryDirectory() as cache:
            env = dict(os.environ, XDG_CACHE_HOME=cache, DIFFTEST_PYTHON="1" if source else "0")
            with mock.patch.dict(os.environ, env):
                build = Path(default_build_dir(root, "difftest"))
            build.mkdir(parents=True)
            selected = Path(cache) / "selected-build"
            selected.mkdir()
            if not accelerate.SOURCE:
                for directory in (build, selected):
                    (directory / "python").symlink_to(Path(state.__spec__.origin).parent, target_is_directory=True)
            code = textwrap.dedent('''
                import importlib, io, os, random, sys
                from collections import defaultdict
                from types import SimpleNamespace
                early = importlib.import_module(sys.argv[1])
                saved = getattr(early, "Sparse", None)
                from recomp.tests import accelerate
                source = accelerate.SOURCE
                # Mode is a process choice, even if the environment changes later.
                os.environ["DIFFTEST_PYTHON"] = "0" if source else "1"
                accelerate.prepare(sys.argv[2], 2)
                assert importlib.import_module(sys.argv[1]) is early
                from recomp.tests import harness, gen_overrides as g, state, world
                assert harness.Sparse is g.Sparse is world.Sparse is state.Sparse
                assert saved is None or saved is state.Sparse
                assert harness.State is state.State
                assert harness.write_state is state.write_state
                for name in accelerate.MODULES:
                    if source and name in ("rng", "store"):
                        assert "recomp.tests." + name not in sys.modules
                        continue
                    module = importlib.import_module("recomp.tests." + name)
                    loader = module.__spec__.loader
                    assert isinstance(loader, importlib.machinery.SourceFileLoader if source else
                                      importlib.machinery.ExtensionFileLoader), (name, loader)
                if source:
                    assert random.Random.__module__ == "random"
                else:
                    native = sys.modules["recomp.tests.rng"]
                    compatible = native.NativeRandom(0).getstate() == native.SOURCE_RANDOM(0).getstate()
                    assert random.Random is (native.NativeRandom if compatible else native.SOURCE_RANDOM)
                rng = random.Random(1)
                lay = g.Layout(rng)
                st = state.State(1, [0] * 8, 0)
                guests = defaultdict(lambda: SimpleNamespace(entry=0x30000100))
                places = {"dummy_tile": lay.place(world.TILE.size, 0)}
                data, width, height, count = g.map_world_object(rng, lay, st, 0, guests, places, {})
                assert isinstance(data, state.Sparse)
                assert count == (width >> 1) * height
                encoded = io.BytesIO()
                state.write_state(encoded, st)
                assert encoded.getvalue().startswith(b"S ")
            ''')
            result = subprocess.run([sys.executable, "-c", code, first, str(selected)], env=env,
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_early_state(self):
        self.imports("recomp.tests.state")

    def test_early_generator(self):
        self.imports("recomp.tests.gen_overrides")

    def test_early_world(self):
        self.imports("recomp.tests.world")

    def test_early_rng(self):
        self.imports("recomp.tests.rng")

    def test_source_with_extensions_available(self):
        self.imports("recomp.tests.gen_overrides", source=True)

    def test_cli_before_compilation(self):
        env = dict(os.environ, CC="no-such-tester-compiler", CXX="no-such-tester-compiler")
        result = subprocess.run([sys.executable, "-m", "recomp.tests", "--help"], env=env,
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        env["DIFFTEST_TRACE"] = "1"
        result = subprocess.run([sys.executable, "-m", "recomp.tests"], env=env,
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("instruction tracing (DIFFTEST_TRACE) requires --long", result.stderr)
        self.assertNotIn("tester Python:", result.stderr)


class TesterOverrides(unittest.TestCase):
    """The overrides suite's checks of overrides.toml (tests/gen_overrides.py)."""

    def test_vector_fill_matches_scalar(self):
        import shlex
        import subprocess
        import tempfile
        from pathlib import Path

        with tempfile.TemporaryDirectory() as out:
            exe = os.path.join(out, "fill-unit")
            source = Path(__file__).with_name("fill_unit.cpp")
            compiler = shlex.split(os.environ.get("CXX", "g++"))
            subprocess.run(compiler + ["-std=c++20", "-O2", "-Wall", "-Wextra", str(source), "-o", exe], check=True)
            subprocess.run([exe], check=True)

    def test_state_wire_bytes(self):
        from .state import State, write_state
        st = State(9 + (1 << 90), [-1, 0, 1, 15, 16, 0xFFFFFFFF, 1 << 70, 8], 0x202)
        st.x87 = (0x27F, 0, 0xFFFF, tuple(range(8)))
        st.write_file(0x21000000, "/tmp/ä.bin")
        st.write_zeros(0x22000000, 0x123)
        for n in (0, 1, 65535, 65536, 65537, 200000, 7):
            st.write(0x23000000 + n, b"x" * n)
        expected = bytearray(b"S 9 ffffffffffffffff 0 1 f 10 ffffffff 0 8 202\n")
        expected += b"X 27f 0 ffff 0 1 2 3 4 5 6 7\n"
        expected += "F 21000000 /tmp/ä.bin\n0 22000000 123\n".encode()
        for a, data in st.writes:
            expected += b"W %x %x\n" % (a, len(data)) + data
        out = io.BytesIO()
        write_state(out, st)
        self.assertEqual(out.getvalue(), expected)

    def test_flat_state_writes(self):
        import random
        from .state import State, Sparse, _source_write_state, write_state
        from .invariants import Memory
        from .ranges import Memory as RangeMemory

        st = State(1, [0] * 8, 0, writes=[(0xFFF, b"initial")])
        expected, memory = list(st.writes), Memory(st.writes)
        rng = random.Random(9)
        for k in range(200):
            at = rng.randrange(0xFF0, 0x1020)
            if k % 2:
                value = rng.randrange(-(1 << 65), 1 << 65)
                st.write32(at + (1 << 32), value)
                data = (value & 0xFFFFFFFF).to_bytes(4, "little")
            else:
                data = rng.randbytes(rng.randrange(40))
                st.write(at, data)
            expected.append((at, data))
            self.assertEqual(list(st.writes), expected)
            self.assertEqual(list(reversed(st.writes)), expected[::-1])
            self.assertEqual(st.writes[-5:], expected[-5:])
            memory.update(st.writes)
            start = len(expected) // 2
            ranged = RangeMemory(st.writes, start)
            reference = Memory(expected)
            range_reference = RangeMemory(expected[start:])
            for addr in range(0xFEF, 0x1025):
                self.assertEqual(memory.read(addr, 4), reference.read(addr, 4))
                self.assertEqual(ranged.read(addr, 4), range_reference.read(addr, 4))
                self.assertEqual(st.contains_write(addr), any(a <= addr < a + len(d) for a, d in expected))
                self.assertEqual(st.starts_write(addr), any(a == addr for a, _ in expected))
                word = next((d[addr-a:addr-a+4] for a, d in reversed(expected)
                             if a <= addr and addr + 4 <= a + len(d)), None)
                self.assertEqual(st.maybe_written32(addr), int.from_bytes(word, "little") if word is not None else None)
        sparse = Sparse(200000)
        for at, data in ((0, b"a"), (20, b"x" * 15), (40, b"y" * 199960)):
            sparse[at:at + len(data)] = data
        before = sparse.runs()
        st.write(0xFFFFFFFF, sparse)
        expected.extend(((0xFFFFFFFF + off) & 0xFFFFFFFF, data) for off, data in before)
        sparse[0] = 99
        sparse[40:50] = b"z" * 10
        self.assertEqual(list(st.writes), expected)
        native, source = io.BytesIO(), io.BytesIO()
        write_state(native, st)
        _source_write_state(source, st)
        self.assertEqual(native.getvalue(), source.getvalue())

    def test_interval_probes_keep_first_fit_and_rng(self):
        import random
        from .gen_overrides import Layout
        reference_type = random.Random
        if random.Random.__module__ == "recomp.tests.rng":
            from .rng import SOURCE_RANDOM
            reference_type = SOURCE_RANDOM
        for seed in range(20):
            rng, original = random.Random(seed), reference_type(seed)
            lay = Layout(rng)
            lay.used += [(0x1000 + k * 0x200, 0x1000 + k * 0x200 + 0x180) for k in range(32)]
            for stride, count, length in ((0, 1, 0), (0, 1, 4), (0x200, 5, 4), (0x210, 17, 4), (4, 0, 4)):
                for low, width in ((0x1000, 0x180), (0x1100, 0x3000), (0x1000, 16)):
                    want = None
                    for _ in range(1000):
                        at = low + original.randrange(width) & ~3
                        if all(not any(at + stride * i < b + 4 and a < at + stride * i + length + 4
                                       for a, b in lay.used) for i in range(count)):
                            want = at
                            break
                    self.assertEqual(lay.probe(low, width, 0, stride, count, length), want)
                    self.assertEqual(rng.getstate(), original.getstate())
                    want = next((at for at in range(low, low + width, 16)
                                 if all(not any(at + stride * i < b + 4 and a < at + stride * i + length + 4
                                                for a, b in lay.used) for i in range(count))), None)
                    self.assertEqual(lay.scan(low, low + width, 16, stride, count, length), want)


    def test_sparse_packed_bytes_and_mask(self):
        from .harness import Sparse

        sparse = Sparse(12)
        sparse.pack_into("<Ih", 3, 0xFEDCBA98, -123)
        self.assertEqual(sparse.runs(), [(3, struct.pack("<Ih", 0xFEDCBA98, -123))])
        self.assertEqual(sparse.unpack_from("<Ih", 3), (0xFEDCBA98, -123))
        with self.assertRaises(KeyError):
            sparse[2:9]
        for offset in (-2, 11, 13):
            before = sparse.runs()
            with self.assertRaises(ValueError):
                sparse.pack_into("<I", offset, 7)
            self.assertEqual(sparse.runs(), before)
        with self.assertRaises(struct.error):
            sparse.pack_into("<B", 0, 256)
        sparse.pack_into("", 12)
        self.assertEqual(sparse.runs(), [(3, struct.pack("<Ih", 0xFEDCBA98, -123))])

    def test_written_lookup(self):
        import random
        from .harness import State

        st = State(0, [], 0)
        rng = random.Random(1)
        for k in range(100):
            at = rng.randrange(0xFF0, 0x1010)
            st.write(at, rng.randbytes(rng.randrange(20)))
            for addr in range(0xFF0, 0x1020):
                for size in (0, 1, 4, 8):
                    expected = next((data[addr - a:addr - a + size] for a, data in reversed(st.writes)
                                     if a <= addr and addr + size <= a + len(data)), None)
                    if expected is None:
                        with self.assertRaises(KeyError):
                            st.read_written(addr, size)
                        if size == 4:
                            with self.assertRaises(KeyError):
                                st.read_word32(addr)
                    else:
                        self.assertEqual(st.read_written(addr, size), expected, (k, addr, size))
                        if size == 4:
                            self.assertEqual(st.read_word32(addr), int.from_bytes(expected, "little"))

    def test_war_row_intersections(self):
        import random
        from . import gen_overrides, invariants
        from .harness import State

        first = 0x21000000
        rows = [first + p * invariants.PLAYER_SIZE for p in range(invariants.PLAYERS)]
        rng = random.Random(1)
        for a in [x + d for r in rows for x in (r, r + invariants.PLAYERS) for d in (-1, 0, 1)] + \
                [first + rng.randrange(-0x10000, 0x50000) for _ in range(100)]:
            for n in (0, 1, 4, 32, 0x2100):
                st = State(0, [], 0, writes=[(a, bytes(n))])
                self.assertEqual(gen_overrides.wars_written(st, first),
                                 any(a < r + invariants.PLAYERS and r < a + n for r in rows), (a, n))

    def test_native_random_draws(self):
        import random
        if random.Random.__module__ != "recomp.tests.rng":
            self.skipTest("native tester mode")
        from .rng import NativeRandom, SOURCE_RANDOM

        for seed in (1, -123, "a test's seed", b"bytes", 0.125):
            a, b = SOURCE_RANDOM(seed), NativeRandom(seed)
            for k in range(100):
                for method, args, kwargs in (
                    ("getrandbits", (k % 130,), {}), ("randbytes", (k % 35,), {}),
                    ("random", (), {}), ("uniform", (-1e4, 1e-5), {}),
                    ("randrange", (-100, 100), {}), ("randrange", (1 << 100,), {}),
                    ("randrange", (-40, 40, 3), {}), ("randrange", (40, -40, -3), {}),
                    ("randint", (-(1 << 40), 1 << 50), {}), ("choice", ((0, 1, 7, 20),), {}),
                    ("choices", ((0, 1, 7), (1, 3, 5)), {"k": 7}),
                    ("sample", (range(50), 20), {}),
                    ("sample", (("a", "b"), 5), {"counts": [4, 8]}),
                ):
                    self.assertEqual(getattr(a, method)(*args, **kwargs), getattr(b, method)(*args, **kwargs),
                                     (seed, k, method))
                    self.assertEqual(a.getstate(), b.getstate(), (seed, k, method))
                x, y = list(range(20)), list(range(20))
                a.shuffle(x)
                b.shuffle(y)
                self.assertEqual(x, y)
                self.assertEqual(a.getstate(), b.getstate())

    def test_native_text_bytes_preserve_draws(self):
        import random
        from . import files
        reference_type = random.Random
        if random.Random.__module__ == "recomp.tests.rng":
            from .rng import SOURCE_RANDOM
            reference_type = SOURCE_RANDOM
        for seed in range(20):
            a, b = reference_type(seed), random.Random(seed)
            for n in (0, 1, 5, 23, 24, 100, 1024, 8192):
                self.assertEqual(files.text_bytes(a, n), files.text_bytes(b, n))
                self.assertEqual(a.getstate(), b.getstate())

    def test_batched_choices_preserve_bytes_and_draws(self):
        import random
        from .state import choice_bytes
        reference_type = random.Random
        if random.Random.__module__ == "recomp.tests.rng":
            from .rng import SOURCE_RANDOM
            reference_type = SOURCE_RANDOM

        for seed in (1, "choice batches"):
            a, b = reference_type(seed), random.Random(seed)
            for fmt, population in (("<b", (-128, -1, 0, 1, 127)), ("<B", b"abcXYZ"),
                                    ("<h", (-32768, 0, 0, 1, 32767)), ("<I", (0, 0xFFFFFFFF)),
                                    ("<i", (0, 0, 0, 1, 3, 10, 40)), ("<f", (0.0, 1.25, -100.5))):
                for count in (-1, 0, 1, 2, 32, 608):
                    expected = b"".join(struct.pack(fmt, a.choice(population)) for _ in range(count))
                    self.assertEqual(choice_bytes(b, fmt, population, count), expected)
                    self.assertEqual(a.getstate(), b.getstate())

    def test_layout_first_fit(self):
        import random
        from .gen_overrides import DATA, DATA_END, FIXED_SLOTS_END, Layout

        def original(lay, base, end, size, align):
            lo = base + (FIXED_SLOTS_END if base == DATA else 0x100) | align
            for a, b in sorted(u for u in lay.used if base <= u[0] < end):
                if lay.free(lo, lo + size):
                    break
                lo = b + 4 + 3 & ~3 | align
            return lo if lay.free(lo, lo + size) and lo + size <= end - 0x100 else None

        rng = random.Random(1)
        for overlaps in (False, True):
            for _ in range(80):
                lay = Layout(rng)
                at = DATA + FIXED_SLOTS_END
                for _ in range(200):
                    at += rng.randrange(0, 100)
                    size = rng.randrange(0, 150 if overlaps else 8)
                    lay.used.append((at, at + size))
                    if not overlaps:
                        at += size
                rng.shuffle(lay.used)
                lay._refresh_index()
                self.assertEqual(lay._disjoint, not overlaps)
                for align in range(4):
                    for size in (0, 1, 4, 16, 100, 1000, 0x10000):
                        for base in (DATA, DATA + 0x100):
                            self.assertEqual(lay.first_fit(base, DATA_END, size, align),
                                             original(lay, base, DATA_END, size, align))
                # Index invalidation includes trimming speculative placements.
                del lay.used[1:100]
                self.assertEqual(lay.first_fit(DATA, DATA_END, 500, 3),
                                 original(lay, DATA, DATA_END, 500, 3))

    def test_cold_plan_does_not_rebuild_state_prefixes(self):
        from .harness import Build, Snippet, StateGen, Test, timing_key
        b = Build.__new__(Build)
        b.jobs, b.fresh = 8, True
        t = Test(Snippet(["ret"]), "self", "plan", "many states", StateGen(), nstates=4096, big=True, tid=0)
        b.reference_keys = {0: "key"}
        for times, split in (({}, False), ({"make": 1e-6, "unicorn": 0.01}, True),
                             ({"make": 1.0, "unicorn": 0.01}, False)):
            b.load_timings = lambda: {timing_key(t): times}
            specs, _, _ = b.plan([t], 48)
            units = [unit for spec in specs for unit in spec]
            self.assertEqual(len(units) > 1, split)
            self.assertEqual([(a, z) for _, a, z in units],
                             [(4096 * k // len(units), 4096 * (k + 1) // len(units))
                              for k in range(len(units))])

    def test_layout_keeps_index_after_placement(self):
        import random
        from .gen_overrides import BIG, Layout

        class Rebuilt(Layout):
            def place(self, *args, **kw):
                result = super().place(*args, **kw)
                self._indexed_used = []
                return result

        for seed in range(8):
            a = Layout(random.Random(seed), wide=True)
            b = Rebuilt(random.Random(seed), wide=True)
            picks = random.Random(seed)
            for i in range(120):
                if i % 20 == 0:
                    span = (BIG + 0x100 + 16 * i, BIG + 0x108 + 16 * i)
                    a.used.append(span)
                    b.used.append(span)
                size, align = picks.randrange(0, 800), picks.randrange(4)
                self.assertEqual(a.place(size, align), b.place(size, align))
                self.assertEqual(a.rng.getstate(), b.rng.getstate())
                a._refresh_index()
                b._refresh_index()
                self.assertEqual((a._starts, a._ends), (b._starts, b._ends))

    def kinds(self, *args: str, sets: tuple[tuple[str, str], ...] = (), thread: tuple[tuple[int, str], ...] = ()):
        from .gen_overrides import parse_args
        return parse_args(Override("f", 1, args, "eax", False, sets, thread), "x.toml", {"g": 0x21000010})

    def test_kinds(self):
        from .gen_overrides import M32
        got = self.kinds("string", "ecx=object:thiscall0@0", "edx:eax=int32", sets=(("g", "int32"),),
                         thread=((0x18, "pointer-or-null"),))
        self.assertEqual([(where, k.text) for where, k in got],
                         [(None, "string"), ("ecx", "object:thiscall0@0"), ("edx:eax", "int32"),
                          (0x21000010, "int32"), (("thread", 0x18), "pointer-or-null")])
        (where, k), = self.kinds(sets=(("g+0x44", "pointer"),))
        self.assertEqual((where, k.base), (0x21000054, "pointer"))
        (_, obj), = self.kinds("object:thiscall0@0xc8,stdcall3@0")
        self.assertEqual(obj.guests, (("thiscall0", 0xc8), ("stdcall3", 0)))
        (_, enum), = self.kinds("enum:7")
        self.assertEqual(enum.edges(), list(range(7)))
        (_, table), (_, image) = self.kinds(sets=(("g", "table:0x30:callback-or-null:cdecl1"), ("g", "image:-2:0x200")))
        self.assertEqual((table.n, table.entry.base, table.callbacks()), (0x30, "callback-or-null", {"cdecl1"}))
        self.assertEqual(image.span, (-2, 0x200))
        (_, image), = self.kinds(sets=(("g", "image"),))
        self.assertIsNone(image.span)
        for kind in ("object:thiscall0@0x0", "callback:cdecl1", "callback-or-null:cdecl1", "callback:compare",
                     "enum:0x100", "pointer-or-null", "pointer", "callback:cdecl0", "pointer-or-null:0x800",
                     "buffer:33", "char"):
            with self.subTest(kind):
                self.kinds(kind)
        self.kinds("array", "elements", "element-size", "callback:compare")
        self.kinds("array", "last-element", "element-size", "callback:compare")
        self.kinds("array", "element", "element-size")
        self.kinds("element", "element", "element-size")

    def test_unknown_kinds(self):
        for kind in ("strings", "object:thiscall0", "object:thiscall0@2", "object:thiscall0@x", "callback:cdecl1@4",
                     "callback:cdecl9", "callback", "esi=int32", "int32:1", "enum:0", "enum:0x101",
                     "object:thiscall0@0,cdecl1@0", "object:thiscall0@0x1000", "pointer:0", "pointer:0x4000",
                     "buffer:0", "buffer:0x1001", "st1=double", "st0=int32",
                     "cw=enum:4", "rounding", "eax=double", "cw=double", "st0=rounding", "double:1"):
            with self.subTest(kind), self.assertRaisesRegex(ValueError, r"\[f\] has (a kind|an argument)"):
                self.kinds(kind)
        for kind in ("table:0x30:string", "table:0:int32", "table:4", "image:4:4", "image:0:0x1001"):
            with self.subTest(kind), self.assertRaisesRegex(ValueError, r"\[f\] has a kind"):
                self.kinds(sets=(("g", kind),))

    def test_kinds_out_of_place(self):
        for args, sets, thread, error in [
                (("table:4:int32",), (), (), "which only a global can have"),
                (("image:0:4",), (), (), "which only a global can have"),
                ((), (), ((0x18, "double"),), "which a thread field cannot have"),
                ((), (), ((0x74, "int32"),), "sets thread field 0x74, not a dword of the block"),
                ((), (), ((0x1a, "int32"),), "sets thread field 0x1a"),
                (("image",), (), (), "which only a global can have"),
                (("array", "elements"), (), (), "an array, which needs one element-size argument"),
                (("array", "elements", "last-element", "element-size"), (), (), "at most one elements"),
                (("element",), (), (), "elements, which need one element-size argument"),
                (("last-element", "element-size"), (), (), "elements of an array, but not one array"),
                (("array", "array", "element-size"), (), (), "elements of an array, but not one array"),
                (("map-x", "map-y"), (), (), "coordinates or maps, which need one map"),
                (("ecx=map", "tile-index"), (("g", "map"),), (), "coordinates or maps, which need one map"),
                (("arena-size",), (), (), "arena sizes or arenas, which need one arena"),
                (("ecx=arena", "arena-or-null"), (), (), "arena sizes or arenas, which need one arena"),
                (("arena-size",), (("g", "arena"),), (), "an arena or its size elsewhere than in an argument"),
                (("st0=double", "st0=double"), (), (), "an x87 argument twice"),
                (("cw=rounding", "double", "cw=rounding"), (), (), "an x87 argument twice")]:
            with self.subTest(error), self.assertRaisesRegex(ValueError, error):
                self.kinds(*args, sets=sets, thread=thread)

    def test_states(self):
        # The values make_args writes, over the edge states and some random
        # ones.
        import random
        from types import SimpleNamespace
        from .gen_overrides import (ARRAY_MAX, DATA, DATA_SIZE, M32, PTD_SIZE, TLS, arg_addr, make_args)
        from .harness import State
        args = self.kinds("array", "elements", "element-size", "callback:compare",
                          sets=(("g", "table:4:object:thiscall0@0,cdecl1@8"),), thread=((0x18, "pointer-or-null"),))
        guests = {g: SimpleNamespace(entry=0x30000000 + 0x100 * k) for k, g in enumerate(("compare", "thiscall0",
                                                                                           "cdecl1"))}
        # (qsort's arguments, whose element sizes its callers' are.)
        f, enumerated = make_args(args, thread=True, recorded=True, guests=guests, name="qsort")
        rng = random.Random(1)
        tokens, nulls = set(), 0
        for index in range(enumerated + 64):
            st = State(seed=0, regs=[0] * 8, eflags=0)
            f(rng, st, index)
            mem = {}
            for a, data in st.writes:
                for k, v in enumerate(data):
                    mem[a + k] = v

            def rd(a: int) -> int:
                return int.from_bytes(bytes(mem[a + k] for k in range(4)), "little")

            array, elements, size, compare = (rd(arg_addr(k)) for k in range(1, 5))
            self.assertEqual(compare, guests["compare"].entry)
            self.assertLessEqual(elements * size, ARRAY_MAX)
            self.assertTrue(DATA <= array <= array + elements * size <= DATA + DATA_SIZE)
            for k in range(4):
                obj = rd(0x21000010 + 4 * k)
                nulls += obj == 0
                if obj:
                    self.assertEqual((rd(rd(obj)), rd(rd(obj) + 8)),
                                     (guests["thiscall0"].entry, guests["cdecl1"].entry))
            if rd(TLS):
                self.assertTrue(DATA <= rd(TLS) <= rd(TLS) + PTD_SIZE <= DATA + DATA_SIZE)
                tokens.add(rd(rd(TLS) + 0x18) != 0)
        self.assertEqual(tokens, {False, True})
        self.assertEqual(nulls, 0)  # an object is never null
        f, _ = make_args(self.kinds(sets=(("g", "table:0x20:pointer-or-null"),)))
        st = State(seed=0, regs=[0] * 8, eflags=0)
        f(rng, st, 0)
        entries = dict(st.writes)[0x21000010]
        self.assertEqual(len(entries), 0x80)
        self.assertEqual({int.from_bytes(entries[k:k + 4], "little") == 0 for k in range(0, 0x80, 4)}, {False, True})
        # The edge states go through an enum's values, and no other.
        f, enumerated = make_args(self.kinds("enum:3"))
        values = []
        for index in range(enumerated):
            st = State(seed=0, regs=[0] * 8, eflags=0)
            f(rng, st, index)
            values.append(int.from_bytes(dict(st.writes)[arg_addr(1)], "little"))
        self.assertEqual(values, [0, 1, 2])

    def test_random_states(self):
        # ecx points to the generator's state; the edge states go through
        # every pair of edge state and limit, among them those whose next
        # step gives each edge result.
        import random
        from .gen_overrides import (LIMIT_EDGES, M32, RANDOM_INCREMENT, RANDOM_MULTIPLIER, RANDOM_STATE_EDGES,
                                    arg_addr, make_args)
        from .harness import ECX, State
        f, enumerated = make_args(self.kinds("ecx=random-state", "limit"))
        self.assertEqual(enumerated, len(RANDOM_STATE_EDGES) * len(LIMIT_EDGES))
        rng = random.Random(4)
        pairs = set()
        for index in range(enumerated):
            st = State(seed=0, regs=[0] * 8, eflags=0)
            f(rng, st, index)
            writes = dict(st.writes)
            state = int.from_bytes(writes[st.regs[ECX]], "little")
            pairs.add((state, int.from_bytes(writes[arg_addr(1)], "little")))
        self.assertEqual(pairs, {(s, n) for s in RANDOM_STATE_EDGES for n in LIMIT_EDGES})
        steps = {((s * RANDOM_MULTIPLIER + RANDOM_INCREMENT & M32) >> 16) & 0x7FFF for s in RANDOM_STATE_EDGES}
        self.assertLessEqual({0, 1, 0x4001, 0x7FFF}, steps)

    def test_x87_states(self):
        # ST(0) holds the double, in use, and the control word has the
        # rounding control; the edge states go through every edge double
        # under each rounding control, the stack's other registers and the
        # control word's other bits as they were. A double on the stack is
        # two dwords.
        import random
        from .gen_overrides import DOUBLE_EDGES, ROUNDING_EDGES, arg_addr, make_args
        from .harness import State
        f, enumerated = make_args(self.kinds("st0=double", "cw=rounding"))
        self.assertEqual(enumerated, len(DOUBLE_EDGES) * len(ROUNDING_EDGES))
        rng = random.Random(6)
        seen = set()
        for index in range(enumerated + 64):
            regs = [0x1111 * k for k in range(8)]
            top = index % 8
            st = State(seed=0, regs=[0] * 8, eflags=0, x87=(0x027F, top << 11, 0xFFFF, regs))
            f(rng, st, index)
            cw, sw, tag, got = st.x87
            self.assertEqual((cw & ~0xC00, sw, tag), (0x027F, top << 11, 0xFFFF & ~(3 << 2 * top)))
            self.assertEqual(got[:top] + got[top + 1:], regs[:top] + regs[top + 1:])
            if index < enumerated:
                seen.add((got[top], cw >> 10 & 3))
        self.assertEqual(seen, {(d, r) for d in DOUBLE_EDGES for r in ROUNDING_EDGES})
        # On the stack a signalling NaN is quieted.
        quiet = {d | 1 << 51 if d >> 52 & 0x7FF == 0x7FF and d & (1 << 52) - 1 else d for d in DOUBLE_EDGES}
        f, enumerated = make_args(self.kinds("double"))
        self.assertEqual(enumerated, len(DOUBLE_EDGES))
        values = set()
        for index in range(enumerated):
            st = State(seed=0, regs=[0] * 8, eflags=0)
            f(rng, st, index)
            writes = dict(st.writes)
            values.add(int.from_bytes(writes[arg_addr(1)] + writes[arg_addr(2)], "little"))
        self.assertEqual(values, quiet)

    def test_map_states(self):
        # A map argument points to a map whose fields are those the
        # coordinates are around; a map global is the map itself. The edge
        # states go through every edge map with every coordinate.
        import random
        from .gen_overrides import (DATA, DATA_SIZE, MAP_EDGES, MAP_HEIGHT, MAP_KINDS, MAP_TILE_COUNT, MAP_TILES,
                                    MAP_WIDTH, M32, arg_addr, make_args)
        from .harness import BIG, BIG_SIZE, ECX, State
        # A map's states are wide (WIDE_KINDS): the largest map's tiles take
        # more than the data region.
        f, enumerated = make_args(self.kinds("ecx=map", "map-x", "map-y"), wide=True)
        self.assertEqual(enumerated, MAP_KINDS["map"] * MAP_KINDS["map-x"] * MAP_KINDS["map-y"])
        rng = random.Random(5)
        shapes, xs = set(), set()
        for index in range(enumerated + 64):
            st = State(seed=0, regs=[0] * 8, eflags=0)
            f(rng, st, index)
            mem = {}
            for a, data in st.writes:
                for k, v in enumerate(data):
                    mem[a + k] = v

            def rd(a: int, n: int = 4) -> int:
                return int.from_bytes(bytes(mem[a + k] for k in range(n)), "little")

            m = st.regs[ECX]
            width, height, count, tiles = rd(m + MAP_WIDTH), rd(m + MAP_HEIGHT), rd(m + MAP_TILE_COUNT, 2), \
                rd(m + MAP_TILES)
            if tiles:
                # The tiles are placed, as many as the map's size gives, their
                # words the driver's fill.
                self.assertTrue(any(lo <= tiles <= tiles + 4 * max(1, count) <= lo + size
                                    for lo, size in ((DATA, DATA_SIZE), (BIG, BIG_SIZE))))
            x = rd(arg_addr(1))
            if index < enumerated:
                shapes.add((width, height, count, tiles != 0))
                xs.add((x - width) & M32)
        self.assertEqual(shapes, {(w, h, (w >> 1) * h, True) for w, h, _ in MAP_EDGES})
        # On the map (width - 1 the last), and with map-x:off just off it too
        # (width, width + 1).
        self.assertIn(M32, xs)
        self.assertTrue(all(v >= 1 << 31 for v in xs), xs)
        f, _ = make_args(self.kinds("ecx=map", "map-x:off", "map-y"), wide=True)
        off = set()
        for index in range(enumerated + 64):
            st = State(seed=0, regs=[0] * 8, eflags=0)
            f(rng, st, index)
            mem = {a + k: v for a, data in st.writes for k, v in enumerate(data)}
            rd = lambda a: int.from_bytes(bytes(mem[a + k] for k in range(4)), "little")
            if index < enumerated:
                off.add((rd(arg_addr(1)) - rd(st.regs[ECX] + MAP_WIDTH)) & M32)
        self.assertLessEqual({M32, 0, 1}, off)
        f, _ = make_args(self.kinds("map-x", sets=(("g", "map"),)))
        st = State(seed=0, regs=[0] * 8, eflags=0)
        f(rng, st, 0)
        mem = {a + k: v for a, data in st.writes for k, v in enumerate(data)}
        self.assertEqual([int.from_bytes(bytes(mem[0x21000010 + o + k] for k in range(4)), "little")
                          for o in (MAP_WIDTH, MAP_HEIGHT)], list(MAP_EDGES[0][:2]))

    def test_command_coordinates_share_the_selected_destination(self):
        import random
        from . import unit_commands

        ctx = {"command": {}, "query": {"x": 4, "y": 6, "near_units": [(1, 8, 10, 1)]},
               "city-query": {"x": 12, "y": 14}, "world-map": {"width": 24, "height": 24}}
        rng = random.Random(2)
        for edge, expected in enumerate(((4, 6), (8, 10), (12, 14))):
            x = unit_commands.value(rng, None, None, "command-x", edge, ctx, {}, {})
            y = unit_commands.value(rng, None, None, "command-y", None, ctx, {}, {})
            self.assertEqual((x, y), expected)

    def test_arena_states(self):
        # An arena argument points to an arena, whose free bytes the sizes are
        # around; the edge states go through every edge arena with every size,
        # and arena-or-null is null once after them.
        import random
        from .gen_overrides import (ARENA_BYTES, ARENA_EDGES, ARENA_FLAGS, ARENA_FREE, ARENA_KINDS, M32, arg_addr,
                                    make_args)
        from .harness import ECX, State
        f, enumerated = make_args(self.kinds("ecx=arena", "arena-size"))
        self.assertEqual(enumerated, ARENA_KINDS["arena"] * ARENA_KINDS["arena-size"])
        rng = random.Random(5)
        arenas, beyond = set(), set()
        for index in range(enumerated + 64):
            st = State(seed=0, regs=[0] * 8, eflags=0)
            f(rng, st, index)
            mem = {a + k: v for a, data in st.writes for k, v in enumerate(data)}

            def rd(a: int, n: int = 4) -> int:
                return int.from_bytes(bytes(mem[a + k] for k in range(n)), "little")

            a = st.regs[ECX]
            free = rd(a + ARENA_FREE)
            if index < enumerated:
                arenas.add((rd(a + ARENA_BYTES), free, rd(a + ARENA_FLAGS, 1)))
                beyond.add((rd(arg_addr(1)) - free) & M32)
        self.assertEqual(arenas, set(ARENA_EDGES))
        self.assertLessEqual({M32, 0, 1, 0x400}, beyond)  # free - 1, free, free + 1, a growth more
        f, enumerated = make_args(self.kinds("arena-size", "arena-or-null"))
        nulls = []
        for index in range(enumerated):
            st = State(seed=0, regs=[0] * 8, eflags=0)
            f(rng, st, index)
            nulls.append(int.from_bytes(dict(st.writes)[arg_addr(2)], "little") == 0)
        self.assertEqual(sum(nulls), ARENA_KINDS["arena-size"])

    def test_array_states(self):
        # last-element points to the array's last element (or the one before
        # an empty array), element to one of its elements.
        import random
        from .gen_overrides import ARRAY_MAX, M32, NO_OCCUPIERS, TEXT_LINES, UNITS_COUNTED, arg_addr, make_args
        from .harness import State
        from .map_scenario import RACE_SEARCH_AT
        from .ui import TEXT_BUFFER_MARK
        from .unit_queries import BATTLE_PREFS_MARK
        rng = random.Random(2)
        for kinds in (("array", "last-element", "element-size"), ("array", "element", "element-size"),
                      ("element", "element", "element-size")):
            f, enumerated = make_args(self.kinds(*kinds))
            seen = set()
            for index in range(enumerated + 64):
                st = State(seed=0, regs=[0] * 8, eflags=0)
                f(rng, st, index)
                writes = dict(st.writes)
                array, at, size = (int.from_bytes(writes[arg_addr(k)], "little") for k in range(1, 4))
                if kinds[0] == "element":
                    # The tester's own array, the one placement that is not an
                    # argument (nor the stubs' globals every state clears).
                    array = next(a for a in writes if a not in (arg_addr(1), arg_addr(2), arg_addr(3), TEXT_LINES,
                                                                  UNITS_COUNTED, TEXT_BUFFER_MARK, RACE_SEARCH_AT,
                                                                  NO_OCCUPIERS, BATTLE_PREFS_MARK))
                n = len(writes[array]) // size if size else 0
                self.assertLessEqual(n * size, ARRAY_MAX)
                if kinds[1] == "last-element":
                    self.assertEqual(at, array + (n - 1) * size & M32)
                    seen.add(n)
                else:
                    self.assertTrue(at == array if n == 0 else array <= at < array + n * size)
                    # An element, or a byte inside the first, overlapping it.
                    if size and (at - array) % size:
                        self.assertLess(at - array, size)
                        seen.add("inside")
                    else:
                        seen.add((at - array) // size if size else 0)
            self.assertTrue({0, 1} | ({"inside"} if kinds[1] == "element" else set()) <= seen)
        # Two elements combine their edge cases: the second, or one inside
        # the first, comes before the other too.
        f, enumerated = make_args(self.kinds("element", "element", "element-size"))
        before = set()
        for index in range(enumerated):
            st = State(seed=0, regs=[0] * 8, eflags=0)
            f(rng, st, index)
            writes = dict(st.writes)
            a, b, size = (int.from_bytes(writes[arg_addr(k)], "little") for k in range(1, 4))
            if b < a:
                before.add("overlapping" if a - b < size else "apart")
        self.assertEqual(before, {"overlapping", "apart"})

    def test_both_lists(self):
        from .gen_overrides import check_test_only
        hand, called = Override("strlen", 1, (), "eax"), Override("_getptd", 2, (), "eax", True)
        check_test_only({1: hand}, {3: Override("other", 3, (), "eax")})
        check_test_only({2: called}, {2: Override("_getptd", 2, (), "eax", True)})
        with self.assertRaisesRegex(ValueError, r"\[strlen\] is the hand-written game function \[strlen\] too"):
            check_test_only({1: hand}, {1: hand})
        with self.assertRaisesRegex(ValueError, r"\[_getptd\] is \[_getptd\], a recompiled function"):
            check_test_only({2: called}, {2: Override("_getptd", 2, (), "eax")})

    def test_dcl_streams(self):
        # The dcl test's streams: what encode() writes, decode() reads back,
        # here with codes of fixed lengths in the place of the image's.
        from .dcl import ASCII, BINARY, END_LENGTH, Tables, decode, encode
        t = Tables(bytes([8]) * 256, tuple(range(256)), bytes([4]) * 16, bytes(range(16)),
                   bytes([0] * 8 + list(range(1, 9))), (0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 14, 22, 38, 70, 134, 262),
                   bytes([6]) * 64, bytes(range(64)))

        def expand(ops):
            out = bytearray()
            for op in ops:
                if op[0] == "lit":
                    out.append(op[1])
                else:
                    for _ in range(op[1]):
                        out.append(out[-op[2]])
            return bytes(out)

        ops = [("lit", 0x41), ("lit", 0xFF), ("rep", 2, 1), ("rep", 3, 4), ("rep", 518, 2)]
        ops += [("lit", b) for b in range(256)] + [("rep", 9, 0x100), ("rep", 2, 0x100)]
        for mode in (BINARY, ASCII):
            for bits in (4, 5, 6):
                data = encode(t, mode, bits, ops + [("rep", END_LENGTH)])
                self.assertEqual(data[:2], bytes([mode, bits]))
                self.assertEqual(decode(t, data), expand(ops))
                # It ends early.
                self.assertIsNone(decode(t, data[:-1]))
                self.assertIsNone(decode(t, encode(t, mode, bits, ops)))
        # A repetition from before the start, and a header of no mode.
        self.assertIsNone(decode(t, encode(t, BINARY, 6, [("lit", 1), ("rep", 3, 2), ("rep", END_LENGTH)])))
        self.assertIsNone(decode(t, b"\x02\x06\x00\x00"))

    def test_places(self):
        from types import SimpleNamespace
        from .gen_overrides import Relocation
        from .harness import ABS, ABS_SIZE, IMAGE_BASE
        # Every address of the image keeps its distance from every other: a
        # field reached from its object's address is where the field's own
        # global is, and the import table's slots stay together.
        relocated = Relocation(SimpleNamespace(base=IMAGE_BASE, size=0x8f7000))
        self.assertEqual([relocated(a) for a in (0x400000, 0x682000, 0x6820a4, 0x9e5d08, 0x9e5d08 + 0x878)],
                         [ABS, ABS + 0x282000, ABS + 0x2820a4, ABS + 0x5e5d08, ABS + 0x5e6580])
        # An address outside the image is folded into ABS's first 64 KiB.
        self.assertEqual(relocated(0x7ffe0304), ABS + 0x0304)
        with self.assertRaisesRegex(RuntimeError, "does not fit"):
            Relocation(SimpleNamespace(base=IMAGE_BASE, size=ABS_SIZE + 0x1000))

CALLEE, CALLEE2 = TEXT + 0x80, TEXT + 0xa0


class ScratchRegisters(unittest.TestCase):
    """What callers read of eax, ecx and edx after a call (registers.py)."""

    def reads(self, code: dict[int, bytes], fn: int = CALLEE) -> dict[str, list[str]]:
        # The callees are entries even where only a jump leads to them.
        prog = Program(image(code), metadata(functions=[{"entry": f"{va:x}"} for va in (CALLEE, CALLEE2)
                                                        if va in code]))
        prog.discover()
        self.res = registers.analyze(prog)
        self.prog = prog
        return registers.levels(self.res.ret[fn])

    def readers(self, fn: int = CALLEE) -> set[tuple[int, str]]:
        """The instructions that read what `fn` leaves, and how."""
        return {(ip, how) for (_, ip, how) in self.res.trace(fn, registers.ALL)}

    def test_read_after_call(self):
        # call CALLEE; mov eax, ecx; ret: ecx is what CALLEE (mov ecx, 1; ret) leaves.
        self.assertEqual(self.reads({TEXT: call(TEXT, CALLEE) + b"\x8b\xc1\xc3", CALLEE: b"\xb9\x01\0\0\0\xc3"}),
                         {"known": ["ecx"]})
        self.assertEqual(self.readers(), {(TEXT + 5, "use")})

    def test_noreturn(self):
        # As test_read_after_call, with CALLEE one that never returns.
        self.reads({TEXT: call(TEXT, CALLEE) + b"\x8b\xc1\xc3", CALLEE: b"\xb9\x01\0\0\0\xc3"})
        ecx = registers.MASK[registers.R.ECX]
        self.assertEqual(self.res.trace(CALLEE, ecx, {CALLEE}), {})
        self.assertEqual(self.res.trace(CALLEE, ecx), {(TEXT, TEXT + 5, "use"): ecx})

    def test_written_first(self):
        # call CALLEE; xor ecx, ecx; mov eax, ecx; ret
        self.assertEqual(self.reads({TEXT: call(TEXT, CALLEE) + b"\x33\xc9\x8b\xc1\xc3", CALLEE: b"\xc3"}), {})

    def test_parts(self):
        # call CALLEE; mov cl, 1; movzx eax, cx; and edx, 0FFFFh; ret: ch, and
        # dx, which the and keeps.
        self.assertEqual(self.reads({TEXT: call(TEXT, CALLEE) + b"\xb1\x01\x0f\xb7\xc1\x81\xe2\xff\xff\0\0\xc3",
                                     CALLEE: b"\xc3"}), {"known": ["ch", "dx"]})

    def test_through_return(self):
        # TEXT: call CALLEE2; mov eax, edx; ret. CALLEE2: call CALLEE; ret, so
        # CALLEE's edx is what TEXT reads.
        code = {TEXT: call(TEXT, CALLEE2) + b"\x8b\xc2\xc3", CALLEE2: call(CALLEE2, CALLEE) + b"\xc3",
                CALLEE: b"\xc3"}
        self.assertEqual(self.reads(code), {"known": ["edx"]})
        self.assertEqual(self.readers(), {(TEXT + 5, "use")})

    def test_tail_jump(self):
        # CALLEE2: jmp CALLEE, so its callers read what CALLEE leaves.
        code = {TEXT: call(TEXT, CALLEE2) + b"\x8b\xc2\xc3", CALLEE2: jmp(CALLEE2, CALLEE), CALLEE: b"\xc3"}
        self.assertEqual(self.reads(code), {"known": ["edx"]})
        self.assertEqual(self.res.tails, {CALLEE: {CALLEE2}})

    def test_through_callee(self):
        # call CALLEE; call CALLEE2; mov eax, ecx; ret: CALLEE2 (ret) leaves
        # ecx as CALLEE left it.
        code = {TEXT: call(TEXT, CALLEE) + call(TEXT + 5, CALLEE2) + b"\x8b\xc1\xc3", CALLEE: b"\xc3",
                CALLEE2: b"\xc3"}
        self.assertEqual(self.reads(code), {"known": ["ecx"]})
        self.assertEqual(self.reads(code, CALLEE2), {"known": ["ecx"]})

    def test_argument(self):
        # call CALLEE; call CALLEE2; ret, with CALLEE2: mov eax, [ecx]; ret, a
        # method whose this is whatever CALLEE left in ecx.
        code = {TEXT: call(TEXT, CALLEE) + call(TEXT + 5, CALLEE2) + b"\xc3", CALLEE: b"\xc3",
                CALLEE2: b"\x8b\x01\xc3"}
        self.assertEqual(self.reads(code), {"known": ["ecx"]})
        self.assertEqual(self.readers(), {(CALLEE2, "use")})

    def test_push(self):
        # call CALLEE; push ecx; pop eax; ret: ecx only goes on the stack.
        self.assertEqual(self.reads({TEXT: call(TEXT, CALLEE) + b"\x51\x58\xc3", CALLEE: b"\xc3"}),
                         {"pushed": ["ecx"]})
        self.assertEqual(self.readers(), {(TEXT + 5, "push")})

    def test_indirect(self):
        # call [DATA+0x10]; mov eax, edx; ret, with CALLEE's address at
        # DATA+0x10: whatever an indirect call may reach is maybe read.
        code = {TEXT: b"\xff\x15" + struct.pack("<I", DATA + 0x10) + b"\x8b\xc2\xc3", CALLEE: b"\xc3",
                DATA + 0x10: struct.pack("<I", CALLEE)}
        self.assertEqual(self.reads(code), {"maybe": ["edx"]})
        self.assertIn(CALLEE, self.res.indirect)
        self.assertEqual(registers.levels(self.res.indirect_reads), {"maybe": ["edx"]})

    def test_import(self):
        # call CALLEE; call [IAT_SLOT]; mov eax, ecx; ret: the import leaves
        # its own ecx.
        code = {TEXT: call(TEXT, CALLEE) + b"\xff\x15" + struct.pack("<I", IAT_SLOT) + b"\x8b\xc1\xc3",
                CALLEE: b"\xc3"}
        self.assertEqual(self.reads(code), {})

    def test_overwritten_by_callee(self):
        # call CALLEE; call CALLEE2; mov eax, ecx; ret, with CALLEE2: mov eax,
        # [ecx]; mov ecx, 5; ret: CALLEE's ecx is CALLEE2's this, and the read
        # after CALLEE2 is of CALLEE2's own ecx.
        code = {TEXT: call(TEXT, CALLEE) + call(TEXT + 5, CALLEE2) + b"\x8b\xc1\xc3", CALLEE: b"\xc3",
                CALLEE2: b"\x8b\x01\xb9\x05\0\0\0\xc3"}
        self.assertEqual(self.reads(code), {"known": ["ecx"]})
        self.assertEqual(self.readers(), {(CALLEE2, "use")})
        self.assertEqual(self.readers(CALLEE2), {(TEXT + 10, "use")})

    def test_idioms(self):
        # The instructions whose result does not depend on (some of) a
        # register: what TEXT reads after CALLEE.
        for code, read in ((b"\x1b\xc0", {}),  # sbb eax, eax
                           (b"\x83\xc8\xff", {}),  # or eax, -1
                           (b"\x80\xe4\x0f", {"known": ["ah"]}),  # and ah, 0Fh
                           (b"\x80\xe4\x00", {}),  # and ah, 0
                           (b"\xa9\x00\x00\x01\x00", {"known": ["eax[16:31]"]}),  # test eax, 10000h
                           (b"\xff\x70\x04", {"known": ["eax"]})):  # push [eax+4]: eax is an address
            with self.subTest(code=code.hex()):
                self.assertEqual(self.reads({TEXT: call(TEXT, CALLEE) + code + b"\xc3", CALLEE: b"\xc3"}), read)

    def test_rep(self):
        # call CALLEE; call CALLEE2; mov eax, ecx; ret, with CALLEE2: rep
        # movsb; ret, which counts with CALLEE's ecx and leaves its own, 0.
        code = {TEXT: call(TEXT, CALLEE) + call(TEXT + 5, CALLEE2) + b"\x8b\xc1\xc3", CALLEE: b"\xc3",
                CALLEE2: b"\xf3\xa4\xc3"}
        self.assertEqual(self.reads(code), {"known": ["ecx"]})
        self.assertEqual(self.readers(), {(CALLEE2, "use")})

    def test_merge(self):
        # call CALLEE; mov cx, 1; add eax, ecx: the upper half that CALLEE
        # left is merged with a lower half the code replaced. call CALLEE2;
        # and dl, 0FEh; mov eax, edx: the and changes CALLEE2's dl bit by bit,
        # so edx is still its value.
        code = {TEXT: call(TEXT, CALLEE) + b"\x66\xb9\x01\x00\x03\xc1" + call(TEXT + 11, CALLEE2) +
                b"\x80\xe2\xfe\x8b\xc2\xc3", CALLEE: b"\xc3", CALLEE2: b"\xc3"}
        self.reads(code)
        ecx, edx = registers.MASK[registers.R.ECX], registers.MASK[registers.R.EDX]
        self.assertEqual(self.res.trace(CALLEE, ecx), {(TEXT, TEXT + 9, "merge"): registers.parse(["ecx[16:31]"])})
        self.assertEqual(self.res.trace(CALLEE2, edx), {(TEXT, TEXT + 16, "use"): registers.parse(["dl"]),
                                                        (TEXT, TEXT + 19, "use"): edx})

    def test_no_merge(self):
        # Reads of an upper part above a part the code replaced that are no
        # merges: CALLEE's ch alone (mov cl, 1; mov [DATA], ch), and its upper
        # half moved down (mov cx, ax; shr ecx, 16).
        ch, upper = registers.parse(["ch"]), registers.parse(["ecx[16:31]"])
        ecx = registers.MASK[registers.R.ECX]
        for code, how, parts in ((b"\xb1\x01\x88\x2d" + struct.pack("<I", DATA), "store", ch),
                                 (b"\x66\x8b\xc8\xc1\xe9\x10", "use", upper)):
            with self.subTest(code=code.hex()):
                self.reads({TEXT: call(TEXT, CALLEE) + code + b"\xc3", CALLEE: b"\xc3"})
                self.assertEqual({k[2]: v for k, v in self.res.trace(CALLEE, ecx).items()}, {how: parts})

    def test_minus_one(self):
        # call CALLEE; cmp eax, -1; jne +3; or ecx, eax; ret; mov ecx, 1;
        # ret: the or gives -1 whatever CALLEE's ecx is, so its read is
        # independent (audit.py). Not with je, or with eax written after the
        # cmp (mov eax, 5 before the jne).
        for code, independent in ((b"\x83\xf8\xff\x75\x03", True), (b"\x83\xf8\xff\x74\x03", False),
                                  (b"\x83\xf8\xff\xb8\x05\0\0\0\x75\x03", False)):
            with self.subTest(code=code.hex()):
                self.reads({TEXT: call(TEXT, CALLEE) + code + b"\x0b\xc8\xc3\xb9\x01\0\0\0\xc3", CALLEE: b"\xc3"})
                ins = self.prog.decode(TEXT + 5 + len(code))
                self.assertEqual(self.res.analysis.minus_one(ins), independent)

    def test_switch_tail(self):
        # CALLEE2: jmp [DATA+0x20+eax*4], a table whose entry is CALLEE: a
        # tail jump, so CALLEE's callers are CALLEE2's.
        code = {TEXT: call(TEXT, CALLEE2) + b"\x8b\xc2\xc3",
                CALLEE2: b"\xff\x24\x85" + struct.pack("<I", DATA + 0x20), CALLEE: b"\xc3",
                DATA + 0x20: struct.pack("<I", CALLEE)}
        self.assertEqual(self.reads(code)["known"], ["edx"])
        self.assertEqual(self.res.tails, {CALLEE: {CALLEE2}})
        self.assertIn((TEXT + 5, "use"), self.readers())

    def test_names(self):
        for parts, text in ((registers.ALL, ["eax", "ecx", "edx"]), (0o12, ["ah", "cl"]), (0o400, ["edx[16:31]"]),
                            (0o3, ["ax"]), (0o5, ["al", "eax[16:31]"])):
            self.assertEqual(registers.names(parts), text)
            self.assertEqual(registers.parse(text), parts)


class Metadata(unittest.TestCase):
    def test_entry_outside_code(self):
        with self.assertRaisesRegex(RecompileError, f"entry {NOT_CODE:08x} is not in a code section"):
            Program(image({TEXT: b"\xc3"}), metadata(functions=[{"entry": f"{NOT_CODE:x}"}]))

    def test_jump_target_outside_code(self):
        with self.assertRaisesRegex(RecompileError, f"target {NOT_CODE:08x} .* neither code nor the jump's pointer"):
            Program(image({TEXT: b"\xc3"}),
                    metadata(computed=[{"at": f"{TEXT:x}", "kind": "jump", "targets": [f"{NOT_CODE:x}"]}]))

    def test_import_thunk_target(self):
        # jmp [IAT_SLOT]: Ghidra lists the slot as the jump's target.
        prog = Program(image({TEXT: b"\xff\x25" + struct.pack("<I", IAT_SLOT)}),
                       metadata(computed=[{"at": f"{TEXT:x}", "kind": "jump", "targets": [f"{IAT_SLOT:x}"]}]))
        self.assertNotIn(TEXT, prog.switch)
        self.assertEqual(warnings_of(prog), [])


class Audit(unittest.TestCase):
    """The stack audit's report (audit.py)."""

    def test_overwritten(self):
        from ..audit import overwritten
        # push ecx; fstp dword ptr [esp]: the push only reserves the slot.
        # push ecx; mov al, [esp]: it reads what was pushed.
        for code, whole in ((b"\x51\xd9\x1c\x24\xc3", True), (b"\x51\x8a\x04\x24\xc3", False)):
            with self.subTest(code=code.hex()):
                prog = Program(image({TEXT: code}), metadata())
                prog.discover()
                self.assertEqual(overwritten(prog, TEXT), whole)

    def test_exposure(self):
        from ..frame import Exposure
        # TEXT: push ebx; mov esi, 1; push esi; call HELPER; pop esi; pop ebx;
        # ret. HELPER: push edi; pop edi; ret. TEXT saves its caller's ebx at
        # -4, but its esi only after writing it; HELPER saves the edi TEXT
        # leaves alone.
        code = {TEXT: b"\x53\xbe\x01\0\0\0\x56" + call(TEXT + 7, HELPER) + b"\x5e\x5b\xc3", HELPER: b"\x57\x5f\xc3"}
        prog = Program(image(code), metadata())
        prog.discover()
        ebx, esi, edi = 1, 2, 4
        self.assertEqual(Exposure(prog, {}, set()).of(TEXT), ebx | edi)
        # Hand-written: only what is saved in kept bytes counts.
        self.assertEqual(Exposure(prog, {TEXT: {-4, -3, -2, -1}, HELPER: set()}, set()).of(TEXT), ebx)
        self.assertEqual(Exposure(prog, {TEXT: set(), HELPER: set()}, set()).of(TEXT), 0)
        # A call that ends the process: nothing reads HELPER's frame after it.
        self.assertEqual(Exposure(prog, {}, {HELPER}).of(TEXT), ebx)
        self.assertEqual(Exposure.names(ebx | edi), ("ebx", "edi"))

    def test_arguments_end(self):
        from ..frame import arguments_end
        # mov [esp+8], eax; ret: the second argument, reused. push ebp; mov
        # ebp, esp; mov al, [ebp+0Ch]; pop ebp; ret: the second's low byte.
        for code, end in ((b"\x89\x44\x24\x08\xc3", 12), (b"\x55\x8b\xec\x8a\x45\x0c\x5d\xc3", 9),
                          (b"\xc3", 4)):
            with self.subTest(code=code.hex()):
                prog = Program(image({TEXT: code}), metadata())
                prog.discover()
                self.assertEqual(arguments_end(prog, prog.functions[TEXT]), end)

    def test_logs_and_frame_keeps(self):
        from ..audit import NEVER, frame_keeps, load_logs
        # HELPER (ret 4) wrote [-8, -4), its argument and its caller's bytes
        # at +40; OTHER (cdecl, two arguments) its second argument; TEXT pushed
        # ecx that MID left, which a later read finds stale and then dead.
        push, left = TEXT + 3, MID + 1
        source = 2 << 30 | left  # ecx, rc/audit.h's source_register
        lines = [
            f"stack\tdead\t{OTHER:08x}\t{OTHER + 9:08x}\t-40\t4\t4\t{HELPER + 2:08x}\t{HELPER + 9:08x}\t-8\t0\t3",
            f"stack\tdead\t{OTHER:08x}\t{OTHER + 12:08x}\t-30\t4\t4\t{HELPER + 5:08x}\t{HELPER + 9:08x}\t4\t0\t1",
            f"stack\tdead\t{OTHER:08x}\t{OTHER + 15:08x}\t-20\t4\t4\t{HELPER + 6:08x}\t{HELPER + 9:08x}\t40\t0\t1",
            f"stack\tstale\t{TEXT:08x}\t{TEXT + 8:08x}\t-4\t4\t4\t{push:08x}\t0\t-4\t{source:08x}\t2",
            f"stack\tdead\t{OTHER:08x}\t{OTHER + 18:08x}\t-50\t4\t4\t{push:08x}\t{TEXT + 20:08x}\t-4\t{source:08x}\t1",
            f"stack\tdead\t{TEXT:08x}\t{TEXT + 24:08x}\t-70\t4\t4\t{OTHER + 2:08x}\t{OTHER + 9:08x}\t8\t0\t1",
            f"stack\tdead\t{OTHER:08x}\t{OTHER + 21:08x}\t-60\t4\t4\t{NEVER:08x}\t0\t0\t0\t1",
        ]
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "session.tsv")
            with open(path, "w") as f:
                f.write("# stack: ...\n" + "\n".join(lines) + "\n")
            reads, _, _, stale = load_logs([path])
        # The pushed ecx, with the function that read its slot: TEXT's own
        # local while stale, then OTHER's once dead.
        self.assertEqual(stale, {(left, 1, TEXT, False), (left, 1, OTHER, False)})
        self.assertEqual(reads[(TEXT, TEXT + 8)].writers, {left})
        places = [p for r in reads.values() for p in r.places]
        function_of = {HELPER + k: HELPER for k in range(16)} | {push: TEXT, OTHER + 2: OTHER}
        # Bytes above HELPER's argument are its caller's; the stale read is
        # TEXT's own slot, but its read after TEXT returned is TEXT's.
        self.assertEqual(frame_keeps(places, function_of.get, {HELPER: 8, TEXT: 4, OTHER: 12}),
                         {HELPER: [[-8, 4], [4, 4]], TEXT: [[-4, 4]], OTHER: [[8, 4]]})



class OverrideCallPreparation(unittest.TestCase):
    def test_sound_export_tails_require_the_audio_world(self):
        import dataclasses
        from types import SimpleNamespace as Node
        import iced_x86 as ix
        from .gen_overrides import import_calls

        def program(site, slot):
            ins = ix.Decoder(32, bytes((0xff, 0x25)) + struct.pack("<I", slot), ip=site).decode()
            block = Node(kind="jmpi", switch=None, insns=[Node(i=ins, ip=site)])
            return Node(iat={}, functions={site: Node(blocks={site: block})})

        world = (("sound_initialized", "audio-state"), ("sound_exports", "image"))
        for site, slot in ((0x5f9e5f, 0xcaad34), (0x5f9e7c, 0xcaad54),
                           (0x5f9e9f, 0xcaad2c), (0x5f9ebf, 0xcaad30)):
            ov = Override("sound_export", site, (), "eax", globals=world)
            with self.subTest(site=hex(site)):
                self.assertEqual(import_calls(program(site, slot), ov, [site]), {})
                for globals_ in ((), world[:1], (world[0], ("sound_exports", "buffer:44"))):
                    with self.assertRaisesRegex(RuntimeError, "indirect jump"):
                        import_calls(program(site, slot), dataclasses.replace(ov, globals=globals_), [site])
                with self.assertRaisesRegex(RuntimeError, "indirect jump"):
                    import_calls(program(site, slot + 4), ov, [site])
                with self.assertRaisesRegex(RuntimeError, "indirect jump"):
                    import_calls(program(site + 1, slot), ov, [site + 1])

    def test_explicit_allocation_budget_has_a_ready_thread(self):
        import random
        from . import gen_overrides as g
        from .state import State

        for limit in (0, 1, 3, g.M32):
            def fixture(rng, layout, state, base, edge, places, guests, ctx):
                ctx["allocation-limit"] = limit
                return 0
            with mock.patch.object(g.ui, "value", side_effect=fixture):
                fill, _ = g.make_args([("eax", g.parse_kind("engine-rect"))], thread=True, guests={})
                for index in (0, g.THREAD_EDGES, g.THREAD_STATES - 1, g.THREAD_STATES + 7):
                    state = State(seed=0, regs=[0] * 8, eflags=0)
                    fill(random.Random(27), state, index)
                    words = dict(state.writes)
                    read = lambda at: int.from_bytes(words[at], "little")
                    self.assertEqual(read(g.ALLOC_LEFT), limit)
                    self.assertNotEqual(read(g.TLS), 0)
                    self.assertEqual(read(g.TLS_FAILS), 0)

    def test_world_stubbed_root_uses_its_original_copy(self):
        from .gen_overrides import root_copy, closure_copies
        from .harness import Snippet

        original = Snippet(["ret"], name="P_root")
        stub = Snippet(["ret"], name="O_root")
        child = Snippet(["ret"], name="O_child")
        # A world-specific stub is absent from the generic STUBS table.
        # Its original still has a negative key, even without a stub copy.
        for copies in ({-TEXT: original, DATA: child},
                       {-TEXT: original, TEXT: stub, DATA: child}):
            self.assertIs(root_copy(copies, TEXT), original)
            self.assertEqual(closure_copies(copies, [TEXT, DATA], {TEXT}), [original, child])


class Filter(unittest.TestCase):
    def test_literal_prefix(self):
        from .gen_overrides import literal_prefix

        self.assertEqual(literal_prefix(re.compile("^override fighter_fight$")), "override fighter_fight")
        self.assertEqual(literal_prefix(re.compile("^dcl$")), "dcl")
        self.assertEqual(literal_prefix(re.compile("^(dcl|flc)$")), "")
        # Not anchored, or not to the start of the whole string.
        for p in ("fighter", "^a|b", "(?i)^dcl", "(?m)^dcl"):
            self.assertIsNone(literal_prefix(re.compile(p)), p)


class CoverageExceptions(unittest.TestCase):
    def test_floor_applies_to_the_blocks_not_excused(self):
        from .coverage import Unreachable, share

        blocks = set(range(10))
        entry = Unreachable((8, 9), "unreachable")
        # 7 of the 8 blocks not excused reached.
        self.assertEqual(share(7, blocks, {7, 8, 9}, entry), 7 / 8)
        # A reached excused block does not count toward the rest.
        self.assertEqual(share(7, blocks, {6, 7, 8}, entry), 6 / 8)
        self.assertEqual(share(0, {8, 9}, {8, 9}, entry), 1.0)

    def test_every_listed_function_has_blocks(self):
        from . import coverage

        for name, entry in coverage.EXCEPTIONS.items():
            with self.subTest(name=name):
                self.assertTrue(entry.blocks)
                self.assertEqual(len(entry.blocks), len(set(entry.blocks)))


class Cache(unittest.TestCase):
    def test_interrupted_reference_inputs(self):
        from .harness import reference_inputs

        with tempfile.TemporaryDirectory() as d:
            for n, name in enumerate(("key.bin", "key.older.0.0.ready", "key.newer.0.4.ready",
                                      "key.incomplete.0.8.part", "key.tmp")):
                path = os.path.join(d, name)
                with open(path, "wb") as f:
                    f.write(b"cached")
                os.utime(path, (n, n))
            self.assertEqual(reference_inputs(d), {"key": [os.path.join(d, name) for name in
                             ("key.bin", "key.older.0.0.ready", "key.newer.0.4.ready")]})

    def test_driver_failure_does_not_seal_its_last_file(self):
        from types import SimpleNamespace
        from .harness import Build, reference_inputs

        with tempfile.TemporaryDirectory() as d:
            b = Build.__new__(Build)
            b.reference_dir, b.reference_keys, b.run_tag = d, {0: "a", 1: "b"}, "run"
            units = [(SimpleNamespace(tid=k), 0, 1) for k in range(2)]
            for tid, key in b.reference_keys.items():
                with open(os.path.join(d, f"{key}.run.{tid:x}.0.part"), "wb") as f:
                    f.write(b"possibly incomplete")
            b.seal_references(units, complete=False)
            self.assertEqual(reference_inputs(d), {"a": [os.path.join(d, "a.run.0.0.ready")]})
            self.assertTrue(os.path.exists(os.path.join(d, "b.run.1.0.part")))

    def test_runs_compact_the_same_sealed_inputs(self):
        # Two runs that reused the same sealed shard of an interrupted run
        # each drop it once they have compacted: the second finds it gone.
        from .harness import Build, reference_inputs

        with tempfile.TemporaryDirectory() as d:
            shard = os.path.join(d, "key.interrupted.0.0.ready")
            with open(shard, "wb") as f:
                f.write(b"old")
            runs = []
            for tag in ("one", "two"):
                b = Build.__new__(Build)
                b.run_tag = tag
                with open(os.path.join(d, f"key.{tag}.0.0.ready"), "wb") as f:
                    f.write(tag.encode())
                b.reference_inputs = reference_inputs(d)
                runs.append(b)
            for b in runs:
                b.compact_references(d)
            self.assertEqual(os.listdir(d), ["key.bin"])
            with open(os.path.join(d, "key.bin"), "rb") as f:
                self.assertEqual(f.read(), b"two")

    def test_compaction_skips_a_pruned_part(self):
        # Another run's pruning may drop this run's part between the listing
        # and its reading: its states are not kept, the others are.
        from .harness import Build

        with tempfile.TemporaryDirectory() as d:
            b = Build.__new__(Build)
            b.run_tag, b.reference_inputs = "run", {}
            names = ["key.run.0.0.ready", "key.run.0.8.ready"]
            with open(os.path.join(d, names[1]), "wb") as f:
                f.write(b"kept")
            with mock.patch("os.listdir", return_value=names):
                b.compact_references(d)
            with open(os.path.join(d, "key.bin"), "rb") as f:
                self.assertEqual(f.read(), b"kept")

    def test_sealed_references_share_the_cache_budget(self):
        from . import harness

        with tempfile.TemporaryDirectory() as d:
            folder = os.path.join(d, "set")
            os.mkdir(folder)
            for n, name in enumerate(("old.bin", "new.run.0.0.ready", "unfinished.part")):
                path = os.path.join(folder, name)
                with open(path, "wb") as f:
                    f.write(b"1234")
                os.utime(path, (n, n))
            with mock.patch.object(harness, "REFERENCE_BYTES", 4):
                harness.prune_references(d)
            self.assertEqual(set(os.listdir(folder)), {"new.run.0.0.ready", "unfinished.part"})

    def test_kept_by_contents(self):
        from .. import cache

        with tempfile.TemporaryDirectory() as d:
            a, b = os.path.join(d, "a"), os.path.join(d, "b")
            for path in (a, b):
                with open(path, "w") as f:
                    f.write("same")
            # Files are keyed by their contents, not their paths.
            self.assertEqual(cache.key({"input": a}, ["x"]), cache.key({"input": b}, ["x"]))
            self.assertNotEqual(cache.key({"input": a}, ["x"]), cache.key({"input": a}, ["y"]))
            self.assertNotEqual(cache.key({"input": a}, ["x"]), cache.key({"input": None}, ["x"]))
            out, kept, back = (os.path.join(d, n) for n in ("out", "kept", "back"))
            os.makedirs(out)
            with open(os.path.join(out, "f.cpp"), "w") as f:
                f.write("code")
            self.assertIsNone(cache.restore(kept, "k", back))
            cache.keep(kept, "k", out, "summary")
            self.assertEqual(cache.restore(kept, "k", back), "summary")
            self.assertEqual(os.listdir(back), ["f.cpp"])


class RunCosts(unittest.TestCase):
    def setUp(self):
        from .harness import Build, Snippet, StateGen, Test
        self.enterContext(mock.patch.dict(os.environ, {"DIFFTEST_FILL_TRACES": "0"}))
        for name in ("DIFFTEST_TRACE", "DIFFTEST_REACHES"):
            os.environ.pop(name, None)
        self.stderr = io.StringIO()
        self.enterContext(contextlib.redirect_stderr(self.stderr))
        self.b = Build.__new__(Build)
        self.b.jobs, self.b.fresh, self.b.long_ok = 1, True, False
        self.b.reference_dir = self.enterContext(tempfile.TemporaryDirectory())
        self.b.reference_keys = {0: "known", 1: "unknown"}
        self.timings = {}
        self.b.load_timings = lambda: self.timings
        self.t = Test(Snippet(["ret"]), "self", "cost", "known", StateGen(),
                      nstates=4000, big=True, limits=(1, 1), tid=0)

    def check(self, tests=None):
        tests = [self.t] if tests is None else tests
        _, costs, measured = self.b.plan(tests, 48)
        self.b.check_cost(tests, costs, measured)
        return costs, measured

    def test_guesses_only_warn(self):
        costs, measured = self.check()
        self.assertGreater(sum(costs), 20 * 60)
        self.assertEqual(sum(measured), 0)
        self.assertIn("includes guesses", self.stderr.getvalue())

    def test_measured_long_work_requires_long(self):
        from .harness import timing_key
        self.timings[timing_key(self.t)] = {"make": 0.0, "unicorn": 1.0}
        with self.assertRaisesRegex(SystemExit, "measured work"):
            self.check()
        self.b.long_ok = True
        _, measured = self.check()
        self.assertEqual(sum(measured), 4000)

    def test_an_unknown_test_does_not_bypass_measured_work(self):
        from dataclasses import replace
        from .harness import timing_key
        self.timings[timing_key(self.t)] = {"make": 0.0, "unicorn": 1.0}
        unknown = replace(self.t, desc="unknown", tid=1)
        with self.assertRaisesRegex(SystemExit, "measured work"):
            self.check([self.t, unknown])

    def test_measured_work_at_the_budget_can_run(self):
        from .harness import timing_key
        self.timings[timing_key(self.t)] = {"make": 0.0, "unicorn": 0.3}
        self.check()

    def test_measured_generation_alone_can_exceed_budget(self):
        from .harness import timing_key
        self.timings[timing_key(self.t)] = {"make": 1.0}
        with self.assertRaisesRegex(SystemExit, "measured work"):
            self.check()

    def test_unknown_reference_time_does_not_inflate_measured_work(self):
        from .harness import timing_key
        self.timings[timing_key(self.t)] = {"make": 0.001}
        _, measured = self.check()
        self.assertLess(sum(measured), 20 * 60)
        self.assertIn("includes guesses", self.stderr.getvalue())

    def test_slow_unsplittable_test_still_requires_long(self):
        from .harness import timing_key
        self.b.jobs = 8
        self.t.reserve = 1
        self.timings[timing_key(self.t)] = {"make": 0.0, "unicorn": 1.0}
        with self.assertRaisesRegex(SystemExit, "measured work"):
            self.check()

    def test_cached_runs_need_cached_reference_timings(self):
        from .harness import timing_key
        self.b.fresh = False
        with open(os.path.join(self.b.reference_dir, "known.bin"), "wb"):
            pass
        times = self.timings[timing_key(self.t)] = {"make": 0.0, "unicorn": 1.0}
        _, measured = self.check()
        self.assertEqual(sum(measured), 0)
        times["kept"] = 1.0
        with self.assertRaisesRegex(SystemExit, "measured work"):
            self.check()
        times["kept"] = 0.0
        costs, measured = self.check()
        self.assertEqual(sum(costs), 0)
        self.assertEqual(sum(measured), 0)

    def test_reaches_runs_unicorn_despite_kept_references(self):
        from .harness import timing_key
        self.b.fresh = False
        with open(os.path.join(self.b.reference_dir, "known.bin"), "wb"):
            pass
        self.timings[timing_key(self.t)] = {"make": 0.0, "unicorn": 1.0, "kept": 0.001}
        os.environ["DIFFTEST_REACHES"] = "30000000"
        with self.assertRaisesRegex(SystemExit, "measured work"):
            self.check()

    def test_explicit_tracing_requires_long(self):
        from .harness import check_tracing
        for env in ({"DIFFTEST_TRACE": "1"}, {"DIFFTEST_TRACE": "0"}, {"DIFFTEST_FILL_TRACES": "1"}):
            with self.subTest(env=env), mock.patch.dict(os.environ, env):
                with self.assertRaisesRegex(SystemExit, "requires --long"):
                    check_tracing(False)
                with self.assertRaisesRegex(SystemExit, "requires --long"):
                    self.check()
                check_tracing(True)
        for n in ("", "0", "-1"):
            with mock.patch.dict(os.environ, {"DIFFTEST_FILL_TRACES": n}):
                check_tracing(False)

    def test_tracing_cli_guard_runs_before_the_heavy_lock(self):
        from . import __main__, heavy, selfcheck
        with mock.patch.object(heavy, "acquire", side_effect=AssertionError("lock reached")):
            for main in (__main__.main, selfcheck.main):
                with self.subTest(main=main), mock.patch.dict(os.environ, {"DIFFTEST_FILL_TRACES": "1"}):
                    with self.assertRaisesRegex(SystemExit, "requires --long"):
                        main([])
                    with self.assertRaisesRegex(AssertionError, "lock reached"):
                        main(["--long"])
            with mock.patch.dict(os.environ, {"DIFFTEST_FILL_TRACES": "1"}):
                with self.assertRaisesRegex(AssertionError, "lock reached"):
                    __main__.main(["--fill-traces", "0"])


class RealValues(unittest.TestCase):
    """The record of real games' values and the check against it (ranges.py)."""

    def test_native_snapshots_keep_known_bytes(self):
        import random
        from . import ranges, invariants
        rng = random.Random(7)
        writes, expected = [], {}
        inv = invariants.Memory(writes)
        for k in range(80):
            at = rng.choice((0x3D, 0x3F, 0x7F, 0xFFD, 0xFFF, 0x1001))
            data = rng.randbytes(rng.randrange(1, 12))
            writes.append((at, data))
            expected.update((at + j, v) for j, v in enumerate(data))
            inv.update(writes)
            mem = ranges.Memory(writes)
            for a in range(at - 1, at + len(data) + 1):
                for n in (1, 2, 4, 8):
                    want = bytes(expected[a + j] for j in range(n)) if all(a + j in expected for j in range(n)) else None
                    self.assertEqual(inv.read(a, n), want)
                    self.assertEqual(mem.read(a, n), want)
                b = inv.read(a, 4)
                self.assertEqual(inv.read32(a), None if b is None else struct.unpack("<I", b)[0])
                self.assertEqual(inv.s32(a), None if b is None else struct.unpack("<i", b)[0])
                self.assertEqual(mem.u32(a), inv.read32(a))
                for n in (1, 2, 4):
                    b = inv.read(a, n)
                    self.assertEqual(mem.word32(a, n), 0 if b is None else (1 << 32) | int.from_bytes(b, "little"))
        self.assertEqual(invariants.Memory([]).read(0, 0), b"")
        self.assertIsNone(ranges.Memory([]).read(0, 0))

    def test_native_field_scan_matches_scalar_loop(self):
        import random
        from . import harness, ranges
        rng = random.Random(11)
        fields = {}
        for name, off, size, kind, count in (("byte", 0, 1, "i", 8), ("word", 8, 2, "u", 8),
                                            ("int", 24, 4, "i", 8), ("ptr", 56, 4, "p", 8),
                                            ("float", 88, 4, "f", 8), ("wide", 120, 8, "i", 4)):
            fields[name] = {"offset": off, "size": size, "type": kind, "dims": [[size, count]],
                            "n": 5, "lo": -10, "hi": 30, "nulls": 1, "addresses": 1}
        rec = ranges.Record({"bases": {"root": {"kind": "r", "addr": 0x500000, "size": 160,
                                                "fields": fields}}, "functions": {}})
        base = harness.game_place(0x500000)
        for k in range(100):
            st = harness.State(0, [0] * 8, 0)
            for _ in range(20):
                off, n = rng.randrange(160), rng.randrange(1, 12)
                st.write(base + off, rng.randbytes(n))
            if k % 3:
                st.typed_parts[("root", base)] = [(base + 4, base + 40), (base + 60, base + 148)]
            if k % 2:
                ranges.reached(st, base, "a marked byte", 12)
            used = [(base, base + rng.randrange(80, 161))]
            actual = ranges.check(st, rec, "f", [], [], [], 0, False, used)
            expected = ranges.check(st, rec, "f", [], [], [], 0, False, used, native_fields=False)
            self.assertEqual(actual, expected, k)

    def test_walk_releases_memory_without_collection(self):
        import gc
        import weakref
        from . import ranges

        rec = ranges.Record({"bases": {
            "root": {"kind": "r", "addr": 0x400000, "size": 0x20, "fields": {}},
            "root[]": {"kind": "e", "parent": "root", "offset": 0, "size": 4, "dims": [[4, 8]], "fields": {}},
        }, "functions": {}})
        enabled = gc.isenabled()
        gc.disable()
        try:
            mem = ranges.Memory([(0x21000000, bytes(4))])
            ref = weakref.ref(mem)
            walk = ranges.walker(rec, mem)
            self.assertEqual(walk("root[]"), [0x21000000])
            del walk, mem
            self.assertIsNone(ref())
        finally:
            if enabled:
                gc.enable()

    def test_native_field_passes_match_the_full_check(self):
        from . import ranges

        values = (0, 1, 2, 3, 4, -1, -10, -11, 30, 31, 40, 50, 51, 0x7FFFFFFF, 0x80000000,
                  0x20000000, 0x20000001, 0x21000100, 0x23000000, 0x2F000000, 0xFFFFFFFF)
        for size in (1, 2, 4):
            for kind in ("i", "u", "p") if size == 4 else ("i", "u"):
                for n, addresses, nulls in ((5, 0, 0), (5, 0, 5), (5, 2, 1), (0, 1, 0)):
                    field = {"n": n, "addresses": addresses, "nulls": nulls, "lo": -10, "hi": 30}
                    for limit in (None, {"lo": -20, "hi": 40}, {"mask": 15}, {"values": [4, 40]},
                                  {"lo": -20, "hi": 40, "even": True}, {"lo": 0.5, "hi": 40.5}):
                        for scenarios in (None, (40, 50)):
                            fast = ranges.FieldCheck(size, kind, field, limit, scenarios)
                            for value in values:
                                data = (value & ((1 << (8 * size)) - 1)).to_bytes(size, "little")
                                for at, written in ((0x1000, data), (0xFFF, data), (0x1000, data[:-1])):
                                    mem = ranges.Memory([(at, written)])
                                    if fast.passes(mem, at):
                                        self.assertIsNone(ranges._field_finding(mem, at, size, kind, field,
                                                                               limit, scenarios),
                                                          (kind, size, field, limit, value, at, written))

    def test_repeated_field_findings_stay_with_their_state(self):
        from . import harness, ranges

        rec = ranges.Record({"bases": {
            "root": {"kind": "r", "addr": 0x500000, "size": 8, "fields": {}},
            "root[]": {"kind": "e", "parent": "root", "offset": 0, "size": 4, "dims": [[4, 2]],
                       "fields": {"value": {"offset": 0, "size": 4, "type": "i", "dims": [],
                                            "n": 1, "lo": 1, "hi": 1}}},
        }, "functions": {}})
        at = harness.game_place(0x500000)
        for first, marked, expected in ((5, False, 5), (7, False, 7), (9, True, 10)):
            st = harness.State(0, [], 0)
            st.write(at, struct.pack("<ii", first, first + 1))
            if marked:
                ranges.reached(st, at, "first element's edge case")
            found = ranges.check(st, rec, "f", [], [], [], 0, False)
            self.assertEqual(found, [("root[]|value", f"{expected}, outside 1..1", False)])

    def test_placement_ends(self):
        import random
        from .ranges import M32, placement_ends

        rng = random.Random(1)
        for spans in ([], [(2, 10), (4, 7), (6, 12), (12, 15), (4, 7)],
                      [(rng.randrange(100), rng.randrange(100)) for _ in range(200)]):
            end = placement_ends(spans)
            for at in range(-1, 102):
                expected = min((hi for lo, hi in spans if lo <= at < hi), default=M32 + 1)
                self.assertEqual(end(at), expected, (spans, at))

    def test_pointer_boundaries(self):
        from .ranges import _TESTER, tester_pointer

        for lo, hi in _TESTER:
            for v in (lo - 1, lo, lo + 1, hi - 1, hi, hi + 1, 0, -1, 0xFFFFFFFF):
                self.assertEqual(tester_pointer(v), any(a <= v < b for a, b in _TESTER))

    def test_written_spans(self):
        from .ranges import Memory

        writes = [(0xFFF, b"ab"), (0x1008, b"c"), (0x1001, b"de"), (0x1002, b"fgh")]
        mem = Memory(writes)
        for a in range(0xFFC, 0x100B):
            for n in range(10):
                self.assertEqual(mem.written(a, n),
                                 any(a <= at + k < a + n for at, data in writes for k in range(len(data))))

    @staticmethod
    def session(lo: int, hi: int, nulls: int) -> dict:
        field = {"type": "i", "size": 4, "offset": 8, "dims": [[4, 2]], "n": 2, "addresses": 0, "lo": lo, "hi": hi,
                 "values": [lo, hi]}
        return {"walks": 1, "calls": 3,
                "bases": {"game": {"kind": "r", "parent": "", "addr": 0x500000, "size": 0x20, "offset": 0, "n": 1,
                                   "dims": [], "fields": {"turn[]": field}}},
                "functions": {"f": {"calls": 3, "inputs": {"ecx": {"n": 3, "nulls": nulls, "pointers": 1,
                                                                   "scalars": nulls, "lo": 0, "hi": 0,
                                                                   "values": [0]}}}}}

    def test_merge(self):
        from . import ranges

        m = ranges.merge([self.session(1, 5, 0), self.session(-2, 3, 2)])
        f = m["bases"]["game"]["fields"]["turn[]"]
        self.assertEqual((f["lo"], f["hi"], f["n"], f["values"]), (-2, 5, 4, [-2, 1, 3, 5]))
        i = m["functions"]["f"]["inputs"]["ecx"]
        self.assertEqual((i["n"], i["nulls"], i["pointers"], i["scalars"]), (6, 2, 2, 2))

    def test_check(self):
        from . import harness, ranges

        rec = ranges.Record(ranges.merge([self.session(1, 5, 0)]))
        game = harness.game_place(0x500000)
        st = harness.State(0, [0] * 8, 0)
        st.write(game + 8, struct.pack("<ii", 3, 9))
        kind = type("Kind", (), {"base": "pointer", "text": "pointer:4"})()
        found = ranges.check(st, rec, "f", ["ecx"], [("ecx", kind)], [0], 0, False)
        self.assertEqual({i for i, _, _ in found}, {"ecx pointer:4", "game|turn[]"})
        # A value the generator marks as reached passes.
        ranges.reached(st, game + 12, "the game's own")
        ranges.reached(st, "ecx", "the game's own")
        self.assertEqual(ranges.check(st, rec, "f", ["ecx"], [("ecx", kind)], [0], 0, False), [])

    def test_limits(self):
        from . import harness, ranges

        # A value outside the record passes inside the game's limit, and an
        # odd map width fails where the game makes them even.
        f = {"type": "i", "size": 4, "offset": 0, "dims": [], "n": 1, "lo": 60, "hi": 60}
        mem = ranges.Memory([(0x1000, struct.pack("<iii", 20, 21, 10))])
        limit = {"lo": 16, "hi": 362, "even": True, "why": "the setup"}
        self.assertIsNone(ranges._field_finding(mem, 0x1000, 4, "i", f, limit))
        self.assertIsNotNone(ranges._field_finding(mem, 0x1004, 4, "i", f, limit))
        self.assertIsNotNone(ranges._field_finding(mem, 0x1008, 4, "i", f, limit))
        # Or inside the scenario files' values of it.
        self.assertIsNone(ranges._field_finding(mem, 0x1008, 4, "i", f, None, (5, 20)))
        self.assertIsNotNone(ranges._field_finding(mem, 0x1004, 4, "i", f, None, (5, 20)))
        # A pointer field holding a number fails.
        p = {"type": "p", "size": 4, "offset": 0, "dims": [], "n": 2, "nulls": 1}
        self.assertIsNotNone(ranges._field_finding(mem, 0x1000, 4, "p", p))
        mem = ranges.Memory([(0x1000, struct.pack("<I", harness.DATA + 0x100))])
        self.assertIsNone(ranges._field_finding(mem, 0x1000, 4, "p", p))

    def test_embedded_walk_keeps_neighbouring_objects_apart(self):
        from . import harness, ranges

        lst = harness.game_place(0x500000)
        slots, city, entries = (harness.DATA + off for off in (0x100, 0x200, 0x400))
        rec = ranges.Record({"bases": {
            "city_list": {"kind": "r", "addr": 0x500000, "size": 0x18},
            "cities[]": {"kind": "h", "parent": "city_list", "size": 0x80},
            "cities[].queue": {"kind": "e", "parent": "cities[]", "offset": 0x20, "size": 0x10,
                                  "dims": [], "fields": {"entries": {"offset": 0, "type": "p"}}},
            "cities[].queue.entries[]": {"kind": "h", "parent": "cities[].queue", "size": 4},
        }, "functions": {}})
        mem = ranges.Memory([(lst + 4, struct.pack("<I", slots)), (lst + 0x10, bytes(4)),
                             (slots, struct.pack("<iI", -1, city + 0x1C)), (city + 4, bytes(4)),
                             (city + 0x20, struct.pack("<I", entries) + bytes(12)), (entries, bytes(4))])
        for disjoint in (False, True):
            for extent in (0x10, 0x24, 0x80):
                with self.subTest(disjoint=disjoint, extent=extent):
                    # A short city's neighbour has pointer-shaped bytes at
                    # the place a full city's queue would occupy. Moving
                    # those bytes into the city's own allocation makes
                    # the queue real, even when only its pointer prefix
                    # is placed, and its entries must be followed.
                    present = extent >= 0x24
                    stop = city + extent
                    end = lambda at: stop if city <= at < stop and not disjoint else 0xFFFFFFFF
                    parts = [(city + 4, city + 8, city)] if disjoint else []
                    if disjoint and present:
                        parts.append((city + 0x20, city + min(0x30, extent), city))
                    objects = ranges.walker(rec, mem, end, parts)
                    self.assertEqual(objects("cities[].queue"), [city + 0x20] if present else [])
                    self.assertEqual(objects("cities[].queue.entries[]"), [entries] if present else [])

    def test_embedded_array_keeps_every_element(self):
        from . import harness, ranges

        at = harness.game_place(0x500000)
        rec = ranges.Record({"bases": {
            "players": {"kind": "r", "addr": 0x500000, "size": 0x20},
            "players[]": {"kind": "e", "parent": "players", "offset": 0, "size": 0x10, "dims": [[0x10, 2]]},
        }, "functions": {}})
        objects = ranges.walker(rec, ranges.Memory([(at, bytes(0x20))]), lambda _: at + 0x20)
        self.assertEqual(objects("players[]"), [at, at + 0x10])

    def test_borrowed_flags_are_recorded_as_integers(self):
        from . import harness, ranges

        rec = ranges.record()
        if rec is None:
            self.skipTest("no record")
        for base, field in (("scenario.terrains[]", "resource_bits_borrowed"),
                            ("scenario.governments[]", "relations_borrowed")):
            with self.subTest(base=base):
                f = rec.bases[base]["fields"][field]
                self.assertEqual(f["type"], "u")
                # Both setters use 1 to mark borrowed storage, rather
                # than storing its address. It can be outside the sample
                # while remaining a number, never a pointer-kind error.
                mem = ranges.Memory([(harness.DATA, struct.pack("<I", 1))])
                finding = ranges._field_finding(mem, harness.DATA, 4, f["type"], f)
                if finding:
                    self.assertIn("outside", finding[0])

    def test_array_walk_stops_before_neighbour_allocation(self):
        from types import SimpleNamespace
        from . import harness, ranges

        at, slots = harness.game_place(0x500000), harness.DATA + 0x100
        rec = SimpleNamespace(bases={
            "city_list": {"kind": "r", "addr": 0x500000, "size": 0x18,
                          "fields": {"slots": {"offset": 4, "type": "p"}}},
            "city_list.slots[]": {"kind": "h", "parent": "city_list", "size": 8},
        })
        mem = ranges.Memory([(at + 4, struct.pack("<I", slots)), (slots, bytes(8)), (slots + 8, bytes(8))])
        for count in (1, 2):
            with self.subTest(count=count):
                end = lambda p: slots + 8 * count if slots <= p < slots + 8 * count else 0xFFFFFFFF
                objects = ranges.walker(rec, mem, end)
                self.assertEqual(objects("city_list.slots[]"), [slots + 8 * i for i in range(count)])

    def test_partial_record_does_not_claim_another_pointer(self):
        from . import harness, ranges

        root, item = harness.game_place(0x500000), harness.DATA + 0x200
        rec = ranges.Record({"bases": {
            "scenario": {"kind": "r", "addr": 0x500000, "size": 8, "dims": [], "fields": {
                "terrains": {"type": "p", "offset": 4, "size": 4, "dims": [], "n": 1, "nulls": 0}}},
            "scenario.terrains[]": {"kind": "h", "parent": "scenario", "size": 12, "dims": [], "fields": {
                "value": {"type": "u", "offset": 8, "size": 4, "dims": [], "n": 1, "lo": 0, "hi": 0}}}},
            "functions": {"f": {"inputs": {"ecx": {
                "n": 1, "nulls": 0, "pointers": 1, "scalars": 0, "pointees": {"scenario+0x0": 1}}}}}})
        kind = type("Kind", (), {"base": "pointer", "text": "fighter"})()
        for anchored in (False, True):
            with self.subTest(anchored=anchored):
                st = harness.State(0, [0] * 8, 0)
                st.write(root + 4, struct.pack("<I", item))
                st.write(item + 8, struct.pack("<I", 9))
                st.parts.append((item + 8, item + 12, item))
                if anchored:
                    st.write(item, bytes(4))
                    st.parts.append((item, item + 4, item))
                found = ranges.check(st, rec, "f", ["ecx"], [("ecx", kind)], [item], 0, False)
                # Its late fields still get checked, but only owning its
                # base makes it evidence of an argument's pointer kind.
                labels = {i for i, _, _ in found}
                self.assertIn("scenario.terrains[]|value", labels)
                self.assertEqual("ecx fighter" in labels, anchored)

    def test_partial_records_with_same_base_keep_their_own_fields(self):
        from . import harness, ranges

        root, item, table = harness.game_place(0x500000), harness.DATA + 0x200, harness.DATA + 0x800
        pointer = {"type": "p", "offset": 0, "size": 4, "dims": [], "n": 1, "nulls": 0}
        number = {"type": "u", "offset": 0, "size": 4, "dims": [], "n": 1, "lo": 0, "hi": 0}
        rec = ranges.Record({"bases": {
            "scenario": {"kind": "r", "addr": 0x500000, "size": 8, "dims": [], "fields": {
                "jobs": pointer, "peers": pointer | {"offset": 4}}},
            "scenario.jobs[]": {"kind": "h", "parent": "scenario", "size": 12, "dims": [], "fields": {
                "unread": number, "value": number | {"offset": 8}}},
            "scenario.peers[]": {"kind": "h", "parent": "scenario", "size": 12, "dims": [], "fields": {
                "vtable": pointer, "neighbour": number | {"offset": 8}}}},
            "functions": {"f": {"inputs": {"ecx": {
                "n": 1, "nulls": 0, "pointers": 1, "scalars": 0, "pointees": {"scenario+0x0": 1}}}}}})
        st = harness.State(0, [0] * 8, 0)
        st.write(root, struct.pack("<II", item, item))
        st.write(item, struct.pack("<I", table))
        st.write(item + 8, struct.pack("<I", 9))
        st.parts = [(item, item + 4, item), (item + 8, item + 12, item)]
        st.typed_parts = {("scenario.jobs[]", item): [(item + 8, item + 12)],
                          ("scenario.peers[]", item): [(item, item + 4)]}
        kind = type("Kind", (), {"base": "pointer", "text": "fighter"})()
        found = {i: why for i, why, _ in ranges.check(st, rec, "f", ["ecx"], [("ecx", kind)], [item], 0, False)}
        self.assertIn("scenario.jobs[]|value", found)
        self.assertNotIn("scenario.jobs[]|unread", found)
        self.assertNotIn("scenario.peers[]|neighbour", found)
        self.assertIn("pointer to scenario.peers[]", found["ecx fighter"])
        # A normal short allocation sharing that nominal base also ends
        # with its own bytes, before the partial record's late field.
        st.typed_parts.pop(("scenario.peers[]", item))
        st.parts = [(item + 8, item + 12, item)]
        found = {i: why for i, why, _ in ranges.check(st, rec, "f", ["ecx"], [("ecx", kind)], [item], 0, False,
                                                    [(item, item + 4), (item + 8, item + 12)])}
        self.assertIn("scenario.jobs[]|value", found)
        self.assertNotIn("scenario.jobs[]|unread", found)
        self.assertNotIn("scenario.peers[]|neighbour", found)
        self.assertIn("pointer to scenario.peers[]", found["ecx fighter"])

    def test_limits_name_recorded_fields(self):
        from . import ranges

        # Every limit is of a field that the record has, or of an input it
        # records: a global's of some function, an argument's of its
        # function.
        rec = ranges.record()
        if rec is None:
            self.skipTest("no record")
        for key in ranges.limits():
            if key.startswith(("kind:", "input:")):
                continue
            if key.startswith("g:"):
                self.assertTrue(any(key in f["inputs"] for f in rec.functions.values()), key)
                continue
            if "|" not in key:
                fn, _, where = key.partition(":")
                self.assertIn(where, rec.functions.get(fn, {}).get("inputs", {}), key)
                continue
            base, _, field = key.partition("|")
            self.assertIn(field, rec.bases.get(base, {}).get("fields", {}), key)


class Answers(unittest.TestCase):
    """The game stubs' answers (answers.py): fit() maps any result into its
    range, keeping one in it, and check() traps outside it, run under
    Unicorn."""

    def run_code(self, lines: list[str], eax: int, mem: dict[int, int] | None = None) -> int | None:
        """eax after `lines` from `eax`, or None where they trapped."""
        import subprocess
        import unicorn as uc
        from unicorn import x86_const as x
        from .harness import BINUTILS
        base, data = 0x1000000, 0x2000000
        with tempfile.TemporaryDirectory() as d:
            src, obj, out = (os.path.join(d, n) for n in ("a.s", "a.o", "a.bin"))
            with open(src, "w") as f:
                f.write("\n".join([".intel_syntax noprefix", ".text"] + lines + ["hlt", ""]))
            subprocess.run([BINUTILS + "as", "--32", "-o", obj, src], check=True)
            subprocess.run([BINUTILS + "objcopy", "-O", "binary", "-j", ".text", obj, out], check=True)
            with open(out, "rb") as f:
                code = f.read()
        m = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_32)
        m.mem_map(base, 0x10000)
        m.mem_map(data, 0x10000)
        m.mem_write(base, code)
        for a, v in (mem or {}).items():
            m.mem_write(a, struct.pack("<I", v))
        m.reg_write(x.UC_X86_REG_ESP, data + 0x8000)
        m.reg_write(x.UC_X86_REG_EAX, eax)
        try:
            m.emu_start(base, base + len(code) - 1)
        except uc.UcError:
            return None
        return m.reg_read(x.UC_X86_REG_EAX)

    RESULTS = (0, 1, 2, 3, 7, 8, 12, 0x100, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF, 0x12345678)

    def test_fit_and_check(self):
        from . import answers
        for r in (answers.span(0, 1), answers.span(-1, 31), answers.span(1, 9999), answers.boolean(),
                  answers.one_of(0, 3, 0xE), answers.one_of(-1, 5), answers.span(-1, 7, part="al")):
            for v in self.RESULTS:
                got = self.run_code(list(answers.fit(r)) + answers.check(r), v)
                self.assertIsNotNone(got, f"{r} traps on the fit of {v:#x}")
                self.assertTrue(r.holds(got), f"{r}: fit({v:#x}) = {got:#x}")
                if r.holds(v) and r.part == "eax":
                    self.assertEqual(got, v, f"{r} changed {v:#x}, which is in it")
                self.assertEqual(self.run_code(answers.check(r), v) is None, not r.holds(v), f"{r}'s check of {v:#x}")

    def test_count(self):
        from . import answers
        r = answers.index("count", none=True)
        count = 0x2000100
        for n in (0, 1, 5):
            code = [line.replace("{count}", hex(count)) for line in list(answers.fit(r)) + answers.check(r)]
            for v in self.RESULTS:
                got = self.run_code(code, v, {count: n})
                self.assertIsNotNone(got)
                self.assertTrue(got == 0xFFFFFFFF or got < n, f"index below {n}: fit({v:#x}) = {got:#x}")

    def test_pointer(self):
        from . import answers
        r = answers.pointer(null=True)
        self.assertIsNone(self.run_code(answers.check(r), 0x1234))
        self.assertEqual(self.run_code(answers.check(r), 0), 0)
        self.assertEqual(self.run_code(answers.check(r), answers.STATE_LO + 8), answers.STATE_LO + 8)
        self.assertIsNone(self.run_code(answers.check(answers.pointer()), 0))


class Invariants(unittest.TestCase):
    """The game's invariants that every overrides state keeps (invariants.py)."""

    PLAYERS, GAME, SCENARIO, CITIES = 0x21100000, 0x21200000, 0x21300000, 0x21400000

    def test_incremental_memory(self):
        import random
        from .invariants import Memory

        rng = random.Random(1)
        writes, expected = [], {}
        mem = Memory(writes)
        for _ in range(100):
            at, data = rng.randrange(0xFF0, 0x1010), rng.randbytes(rng.randrange(20))
            writes.append((at, data))
            expected.update((at + k, v) for k, v in enumerate(data))
            mem.update(writes)
            for a in range(0xFEF, 0x1021):
                for n in (0, 1, 2, 4, 8):
                    want = bytes(expected[a + k] for k in range(n)) if all(a + k in expected for k in range(n)) else None
                    self.assertEqual(mem.read(a, n), want)

    def state(self):
        from .harness import State
        return State(seed=0, regs=[0] * 8, eflags=0)

    def places(self):
        return {"players": self.PLAYERS, "game": self.GAME, "scenario": self.SCENARIO, "city_list": self.CITIES}

    def broken(self, st, placed=()) -> str | None:
        from . import invariants
        try:
            invariants.check(st, self.places(), placed)
        except invariants.InvalidState as e:
            return e.invariant
        return None

    def test_wars(self):
        import random
        from . import invariants
        size = invariants.PLAYER_SIZE
        st = self.state()
        for p, row in enumerate(invariants.wars(random.Random(1), 1 / 2)):
            st.write(self.PLAYERS + size * p + invariants.PLAYER_AT_WAR, row)
        self.assertIsNone(self.broken(st))
        st.write(self.PLAYERS + size * 3 + invariants.PLAYER_AT_WAR + 3, b"\1")
        self.assertEqual(self.broken(st), "war-with-itself")
        st = self.state()
        st.write(self.PLAYERS + size * 1 + invariants.PLAYER_AT_WAR + 2, b"\1")
        self.assertIsNone(self.broken(st))  # player 2's toward 1 is the fill's
        st.write(self.PLAYERS + size * 2 + invariants.PLAYER_AT_WAR + 1, b"\0")
        self.assertEqual(self.broken(st), "war-mutual")
        # Not in the game, not checked.
        st.write(self.GAME + invariants.GAME_PLAYER_BITS, struct.pack("<I", 0b11))
        self.assertIsNone(self.broken(st))

    def test_contact_bits(self):
        import random
        from . import invariants
        size = invariants.PLAYER_SIZE
        st = self.state()
        rng = random.Random(2)
        m = invariants.contacts(rng, lambda: rng.getrandbits(32))
        for p, row in enumerate(m):
            st.write(self.PLAYERS + size * p + invariants.PLAYER_CONTACT, b"".join(struct.pack("<I", v) for v in row))
        self.assertIsNone(self.broken(st))
        self.assertTrue(any(m[p][q] != m[q][p] for p in range(32) for q in range(32)))
        st.write(self.PLAYERS + size * 4 + invariants.PLAYER_CONTACT + 4 * 5, struct.pack("<I", m[5][4] ^ 1))
        self.assertEqual(self.broken(st), "contact-mutual")

    def test_section_array(self):
        from . import invariants
        from .harness import DATA
        count, array, size = invariants.SECTIONS["TECH"]
        st = self.state()
        st.write(self.SCENARIO + count, struct.pack("<i", 3))
        st.write(self.SCENARIO + array, struct.pack("<I", DATA + 0x1000))
        self.assertEqual(self.broken(st), "section-array")
        self.assertIsNone(self.broken(st, [(DATA + 0x1000, DATA + 0x1000 + 3 * size)]))
        # Only the fields the code reads, apart (unit_queries.place_strided).
        self.assertIsNone(self.broken(st, [(DATA + 0x1000 + size * k + 8, DATA + 0x1000 + size * k + 12)
                                           for k in range(3)]))
        self.assertEqual(self.broken(st, [(DATA + 0x1000, DATA + 0x1000 + 2 * size)]), "section-array")
        st.write(self.SCENARIO + array, bytes(4))
        self.assertIsNone(self.broken(st))
        st.write(self.SCENARIO + count, struct.pack("<i", -1))
        self.assertEqual(self.broken(st), "section-count")

    def test_ids(self):
        from . import invariants
        from .harness import DATA
        size = invariants.PLAYER_SIZE
        count = invariants.SECTIONS["GOVT"][0]
        st = self.state()
        st.write(self.GAME + invariants.GAME_PLAYER_BITS, struct.pack("<I", 1))
        st.write(self.SCENARIO + count, struct.pack("<i", 2))
        st.write(self.PLAYERS + invariants.PLAYER_GOVERNMENT, struct.pack("<i", 1))
        self.assertIsNone(self.broken(st))
        st.write(self.PLAYERS + size + invariants.PLAYER_GOVERNMENT, struct.pack("<i", 5))
        self.assertIsNone(self.broken(st))  # player 1 is not in the game
        st.write(self.PLAYERS + invariants.PLAYER_GOVERNMENT, struct.pack("<i", 2))
        self.assertEqual(self.broken(st), "player-government")
        # A city in the list is its slot's, of a player.
        st = self.state()
        city = DATA + 0x2000
        st.write(self.CITIES + invariants.LIST_SLOTS, struct.pack("<I", DATA + 0x1000))
        st.write(self.CITIES + invariants.LIST_LAST, struct.pack("<i", 1))
        st.write(DATA + 0x1000, struct.pack("<iIiI", -1, 0, -1, city + invariants.ITEM_BASE))
        placed = [(DATA + 0x1000, DATA + 0x1010), (city, city + 0x544)]
        self.assertEqual(self.broken(st), "list-object")
        st.write(city + invariants.OBJECT_ID, struct.pack("<i", 0))
        self.assertEqual(self.broken(st, placed), "list-id")
        st.write(city + invariants.OBJECT_ID, struct.pack("<i", 1))
        st.write(city + invariants.CITY_OWNER, b"\x20")
        self.assertEqual(self.broken(st, placed), "city-owner")
        st.write(city + invariants.CITY_OWNER, b"\x1f")
        self.assertIsNone(self.broken(st, placed))
        st.write(self.CITIES + invariants.LIST_LAST, struct.pack("<i", 2))
        self.assertEqual(self.broken(st, placed), "list-slots")

    def test_registered(self):
        from . import invariants
        from .harness import DATA
        st = self.state()
        invariants.register(st, "player", DATA + 0x100)
        st.write(DATA + 0x100 + invariants.PLAYER_ID, struct.pack("<i", 0x101))
        self.assertEqual(self.broken(st), "player-id")


if __name__ == "__main__":
    unittest.main()
