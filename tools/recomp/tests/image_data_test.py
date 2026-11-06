"""Numeric ctype entries must survive relocation of actual data pointers."""
from __future__ import annotations
import struct
import unittest

from ..overrides import Names
from ..pe import Image, Section
from .gen_overrides import ImageData
from .harness import game_place


class ImageDataRelocation(unittest.TestCase):
    def test_ctype_flags_are_numeric_and_adjacent_pointers_relocate(self):
        base = 0x723000
        mem = bytearray(0x1000)
        pointer, table, other_pointer, target = base+0x10, base+0x200, base+0x18, base+0x800
        struct.pack_into('<I', mem, pointer-base, table)
        struct.pack_into('<I', mem, other_pointer-base, target)
        # These two digit flags resemble an address in the image's .bss.
        struct.pack_into('<HH', mem, table-base+ord('0')*2, 0x84, 0x84)
        img = Image(path='ctype-unit', md5='', file_size=len(mem), fnv1a=0,
                    base=base, size=0x900000, entry=base, is_dll=False, mem=mem,
                    sections=[Section('.data', base, 0x900000, len(mem), False, True)],
                    imports=[], exports={})
        names = Names({'_pctype': pointer, 'ansi_empty': base+0x2000,
                       'advisor_words': base+0x2008}, {})
        relocated = ImageData(img, names)
        self.assertEqual(relocated.read(table-2, 514), img.read(table-2, 514))
        self.assertEqual(relocated.read(pointer, 4), struct.pack('<I', game_place(table)))
        self.assertEqual(relocated.read(other_pointer, 4), struct.pack('<I', game_place(target)))


if __name__ == '__main__':
    unittest.main()
