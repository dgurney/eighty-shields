"""gdb pretty-printers for the game's few wrapper types (civ3-base); its
classes are ordinary Rust structs, which gdb prints itself.

    (gdb) source tools/gdb/civ3_printers.py
    (gdb) p city.name
    $1 = "Roma"

rust-gdb loads Rust's own printers (slices, Vec, String and so on) too.

- FixedString<N> (crates/base/src/text.rs) prints its text to the first
  NUL, in code page 1252.
- F32 and F64 (crates/base/src/float.rs) print the value their stored bits
  hold, and the bits: on ARM64 a NaN has the sign the original's x87 code
  stores.
- Vtable (crates/base/src/classes.rs) prints the original vtable's
  address, which a hash or a save holds.
- Handle<T> (crates/base/src/arena.rs) prints its slot and generation.
"""

from __future__ import annotations

import struct

import gdb


class _Printer:
    def __init__(self, val: gdb.Value):
        self.val = val


class FixedStringPrinter(_Printer):
    def to_string(self):
        chars = self.val["chars"]
        low, high = chars.type.strip_typedefs().range()
        raw = bytes(int(chars[i]) & 0xFF for i in range(low, high + 1))
        text = raw.split(b"\0", 1)[0]
        return '"' + text.decode("cp1252", "replace") + '"' + ("" if b"\0" in raw else " (no NUL)")


class F32Printer(_Printer):
    def to_string(self):
        bits = int(self.val["stored"]) & 0xFFFFFFFF
        return f"{struct.unpack('<f', struct.pack('<I', bits))[0]!r} (0x{bits:08x})"


class F64Printer(_Printer):
    def to_string(self):
        bits = int(self.val["stored"]) & 0xFFFFFFFFFFFFFFFF
        return f"{struct.unpack('<d', struct.pack('<Q', bits))[0]!r} (0x{bits:016x})"


class VtablePrinter(_Printer):
    def to_string(self):
        table = int(self.val["__0"]) & 0xFFFFFFFF
        return "Vtable none" if table == 0 else f"Vtable 0x{table:08x}"


class HandlePrinter(_Printer):
    def to_string(self):
        return f"Handle {int(self.val['index'])} (generation {int(self.val['generation'])})"


_PRINTERS = {
    "civ3_base::text::FixedString<": FixedStringPrinter,
    "civ3_base::float::F32": F32Printer,
    "civ3_base::float::F64": F64Printer,
    "civ3_base::classes::Vtable": VtablePrinter,
    "civ3_base::arena::Handle<": HandlePrinter,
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
