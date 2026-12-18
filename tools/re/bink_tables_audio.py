#!/usr/bin/env python3
"""Prints the constant tables of binkw32.dll's audio decoder as Rust consts.

Usage: tools/re/bink_tables_audio.py <path to binkw32.dll>

Its output follows tools/re/bink_tables_video.py's in
platform/movie/src/bink/tables.rs.

Every value is read from the DLL's bytes at the virtual address given in the
comment above it; nothing is typed in by hand.
"""
import struct
import sys

data = open(sys.argv[1], "rb").read()
pe = struct.unpack_from("<I", data, 0x3C)[0]
count = struct.unpack_from("<H", data, pe + 6)[0]
optional_header_size = struct.unpack_from("<H", data, pe + 20)[0]
base = struct.unpack_from("<I", data, pe + 24 + 28)[0]
sections = []
section_offset = pe + 24 + optional_header_size
for _ in range(count):
    virtual_size, rva, raw_size, raw_offset = struct.unpack_from("<IIII", data, section_offset + 8)
    sections.append((base + rva, raw_size, raw_offset))
    section_offset += 40


def at(va):
    for start, size, offset in sections:
        if start <= va < start + size:
            return offset + va - start
    raise SystemExit(f"address {va:#x} is not in the file")


def table(name, ty, va, fmt, n, note):
    values = struct.unpack_from(f"<{n}{fmt}", data, at(va))
    print(f"// {note}")
    print(f"// binkw32.dll {va:#010x}, {n} entries.")
    body = ", ".join(repr(v) if fmt == "d" else str(v) for v in values)
    print(f"pub const {name}: [{ty}; {n}] = [{body}];\n")
    return values


crit = table("CRITICAL_FREQS", "u32", 0x30063C70, "I", 25,
             "Band edge frequencies in Hz; the leading 0 is part of the table.")
assert crit[0] == 0 and crit[1] == 100 and crit[24] == 15500
rle = table("RLE_LENGTHS", "u8", 0x30063C60, "B", 16,
            "Run lengths, in units of 8 coefficients, by 4-bit code.")
assert rle[0] == 2 and rle[15] == 64
scale = table("FLOAT_SCALE", "f64", 0x30063CD8, "d", 24,
              "Scale of a packed float by its 5-bit exponent e: 2^(e-23).")
assert all(scale[e] == 2.0 ** (e - 23) for e in range(24))

bits, = struct.unpack_from("<I", data, at(0x30047778))
value, = struct.unpack_from("<f", data, at(0x30047778))
print("// Step of the quantiser exponent, a single-precision constant.")
print("// binkw32.dll 0x30047778.")
print(f"pub const QUANT_STEP: f32 = f32::from_bits({bits:#010x}); // {value!r}\n")
ten, = struct.unpack_from("<d", data, at(0x30047780))
two, = struct.unpack_from("<f", data, at(0x30047774))
print(f"// Quantiser base, binkw32.dll 0x30047780 (f64): {ten!r}")
print(f"// Numerator of the output scale 2/sqrt(n), binkw32.dll 0x30047774 (f32): {two!r}")
