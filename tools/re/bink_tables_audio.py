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

d = open(sys.argv[1], "rb").read()
pe = struct.unpack_from("<I", d, 0x3C)[0]
count = struct.unpack_from("<H", d, pe + 6)[0]
opt = struct.unpack_from("<H", d, pe + 20)[0]
base = struct.unpack_from("<I", d, pe + 24 + 28)[0]
sections = []
o = pe + 24 + opt
for _ in range(count):
    vsize, rva, rsize, roff = struct.unpack_from("<IIII", d, o + 8)
    sections.append((base + rva, rsize, roff))
    o += 40


def at(va):
    for start, size, off in sections:
        if start <= va < start + size:
            return off + va - start
    raise SystemExit(f"address {va:#x} is not in the file")


def table(name, ty, va, fmt, n, note):
    values = struct.unpack_from(f"<{n}{fmt}", d, at(va))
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

bits, = struct.unpack_from("<I", d, at(0x30047778))
value, = struct.unpack_from("<f", d, at(0x30047778))
print("// Step of the quantiser exponent, a single-precision constant.")
print("// binkw32.dll 0x30047778.")
print(f"pub const QUANT_STEP: f32 = f32::from_bits({bits:#010x}); // {value!r}\n")
ten, = struct.unpack_from("<d", d, at(0x30047780))
two, = struct.unpack_from("<f", d, at(0x30047774))
print(f"// Quantiser base, binkw32.dll 0x30047780 (f64): {ten!r}")
print(f"// Numerator of the output scale 2/sqrt(n), binkw32.dll 0x30047774 (f32): {two!r}")
