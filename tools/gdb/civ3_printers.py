"""gdb pretty-printers for the game's few wrapper types; its classes are
ordinary C++ classes, which gdb prints itself.

    (gdb) source tools/gdb/civ3_printers.py
    (gdb) p the_map()->vtable()
    $1 = civ3::Vtable 0x006707d0

- FixedString<N> (civ3/include/civ3/text.h) prints its text to the first
  NUL, in code page 1252.
- Float<T> (civ3/include/civ3/float.h) prints its value as stored: on
  ARM64 a NaN has the sign the original's x87 code stores.
- Vtable (civ3/include/civ3/classes.h) prints the original vtable's
  address, which a hash or a save holds.
- Word (civ3/include/civ3/word.h) prints its bits.
"""

from __future__ import annotations

import gdb


class _Printer:
    def __init__(self, val: gdb.Value):
        self.val = val


class FixedStringPrinter(_Printer):
    def to_string(self):
        chars = self.val["chars"]
        n = int(self.val.type.strip_typedefs().template_argument(0))
        raw = bytes(int(chars[i]) & 0xFF for i in range(n))
        text = raw.split(b"\0", 1)[0]
        return '"' + text.decode("cp1252", "replace") + '"' + ("" if b"\0" in raw else " (no NUL)")


class FloatPrinter(_Printer):
    def to_string(self):
        return self.val["stored"]


class VtablePrinter(_Printer):
    def to_string(self):
        table = self.val["table_"]
        if int(table) == 0:
            return "civ3::Vtable null"
        return f"civ3::Vtable 0x{int(table.dereference()['identity']):08x}"


class WordPrinter(_Printer):
    def to_string(self):
        return f"civ3::Word 0x{int(self.val['addr']):x}"


_PRINTERS = {
    "civ3::FixedString<": FixedStringPrinter,
    "civ3::Float<": FloatPrinter,
    "civ3::Vtable": VtablePrinter,
    "civ3::Word": WordPrinter,
}


def lookup(val: gdb.Value):
    t = val.type.strip_typedefs().unqualified()
    if t.code != gdb.TYPE_CODE_STRUCT:
        return None
    name = t.name or ""
    for prefix, printer in _PRINTERS.items():
        if name == prefix or (prefix.endswith("<") and name.startswith(prefix)):
            return printer(val)
    return None


gdb.pretty_printers = [p for p in gdb.pretty_printers if getattr(p, "__name__", "") != "civ3_printers"]
lookup.__name__ = "civ3_printers"
gdb.pretty_printers.append(lookup)
