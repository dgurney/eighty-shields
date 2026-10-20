"""The overrides suite's kinds for the C runtime's formatted output and
input (civ3/crt/output.cpp, input.cpp, cvt.cpp, ld12.cpp, wchar.cpp):
printf and scanf formats of MSVC 6's syntax with the arguments and the
input that go with them, and the values of the conversions between doubles
and text, from the 12-byte numbers to the digit strings.

A test's printf- kinds share one format per state (printf_case): the
format string, its arguments (as the dwords of a va_list, which the
printf-varargs kind puts on the stack and printf-va-list in the data
region), and a guess of the output's length that printf-count, _vsnprintf's
count, goes around. The scanf- kinds likewise share a format, the input it
reads (scanf-input, a string, or scanf-stream, a string stream over it) and
the pointers its conversions assign through. The first states go through
the formats the game passes (the survey of docs/re/crt.md), then edge cases
of the syntax; the others are random, with every conversion, flag, width,
precision and size, '*', integers at their limits and doubles at the edges
of each conversion's rounding, infinities, NaNs and denormals.
"""

from __future__ import annotations

import math
import random
import struct

M32 = 0xFFFFFFFF
M64 = (1 << 64) - 1


def dbits(v: float) -> int:
    return struct.unpack("<Q", struct.pack("<d", v))[0]


# The numeric kinds: their edge values (the first states go through them),
# and random ones (numeric()).
NUMERIC = {
    # write_multi_char's counts: none, a few, negative.
    "write-count": [0, 1, 2, 3, 0x10, M32, 0x80000000],
    # _cfltcvt's format characters: its own, then those it takes for %g.
    "cvt-format": [ord(ch) for ch in "efgEG"] + [ord("F"), 0, ord("a"), 0x165],
    # Precisions, digit counts and shift distances of the conversions: around
    # 17 significant digits, none, negative and large.
    "cvt-precision": [0, 1, 2, 5, 6, 15, 16, 17, 18, 20, 40, M32, -5 & M32, 100],
    # $I10_OUTPUT's digits: around its 21 and the 17 of _fltout2, negative.
    "digits-wanted": [0, 1, 2, 16, 17, 18, 20, 21, 22, M32, -17 & M32, -21 & M32, 0x7FFFFFFF],
    # ___multtenpow12's powers: each octal digit's table entries, the
    # extended range and the most __strgtold12 passes.
    "pow10": [v & M32 for v in (0, 1, 7, 8, 9, 63, 64, 65, 511, 512, 4096, 4932, 5200, -1, -7, -8, -64, -4096,
                                -4932, -5200)],
    # ___mtold12's digit counts: at least one digit, as many as
    # __strgtold12 keeps.
    "digit-count": [1, 2, 9, 10, 17, 19, 20, 24, 25],
    # Bit numbers of a 96-bit mantissa, from the top: a float's and a
    # double's precision and the dwords' edges.
    "mantissa-bit": [0, 1, 23, 24, 25, 31, 32, 33, 52, 53, 54, 63, 64, 65, 95, 96, M32],
    # __strgtold12's scale and decpt.
    "scale": [v & M32 for v in (0, 1, -1, 5, -5, 300, -300, 0x1450, -0x1450, 0x1451, -0x1451)],
    # wctomb's wide characters: bytes, beyond a byte, and junk in the high
    # word of the argument (wchar_t is its low word).
    "wide-char": [0, 0x41, 0x7F, 0x80, 0xFF, 0x100, 0x1234, 0xFFFF, 0x10041, 0xFFFF00FF, M32],
}


def numeric(rng: random.Random, base: str) -> int:
    r = rng.random()
    if r < 0.2:
        return rng.choice(NUMERIC[base])
    if base == "write-count":
        return rng.randrange(0x41)
    if base == "cvt-format":
        return rng.choice(b"efgEG") if r < 0.9 else rng.getrandbits(8)
    if base == "cvt-precision":
        return rng.randrange(25) if r < 0.85 else rng.randrange(-8, 121) & M32
    if base == "digits-wanted":
        return rng.randrange(-25, 30) & M32
    if base == "pow10":
        return rng.randrange(-5300, 5301) & M32 if r < 0.7 else rng.randrange(-400, 401) & M32
    if base == "digit-count":
        return rng.randrange(1, 26)
    if base == "mantissa-bit":
        return rng.randrange(97)
    if base == "scale":
        return rng.randrange(-40, 41) & M32 if r < 0.9 else rng.randrange(-6000, 6001) & M32
    # wide-char
    return rng.randrange(0x100) if r < 0.6 else rng.randrange(0x10000) if r < 0.9 else rng.getrandbits(32)


# ------------------------------------------------------------- doubles

# Doubles at the edges of the conversions' rounding: halves at each digit,
# around the 17 significant digits that MSVC 6 keeps, powers of ten where
# %g changes style, the limits of the range, denormals, infinities and
# NaNs (no signalling ones: QEMU's fld does not quiet them, README.md).
EDGE_DOUBLES = [0.0, -0.0, 0.5, -0.5, 1.5, 2.5, 0.05, 0.15, 0.25, 0.35, 0.45, 0.005, 9.5, 99.5, 999.95, 0.95,
                0.000123456, 1e-5, 1e-4, 9.9999999e-5, 0.0001, 123456.5, 999999.5, 1234567.0, 9999995.0,
                123456789.0, 1e15, 1e16, 1e17, 1e21, 1e22, 1e23, 2.0 ** 53, 2.0 ** 63, 2.0 ** 64, 1 / 3, 2 / 3,
                123.456, -123.456, 0.1, 0.2, 0.3, 1.0, -1.0, 10.0, 100.0, 12345678901234567890.0,
                9007199254740993.0, 0.30000000000000004, 1.0000000000000002, 0.9999999999999999,
                5e-324, -5e-324, 2.2250738585072014e-308, 2.225073858507201e-308, 1.7976931348623157e308,
                -1.7976931348623157e308, 1e308, 1e-307, 1e-310, 4.9406564584124654e-320,
                math.inf, -math.inf, 31.4159, 2.71828, 65.5, 0.0625, 3.0517578125e-05]
NAN_BITS = [0x7FF8000000000000, 0xFFF8000000000000, 0x7FF8000000000001, 0xFFFC000000000000, 0x7FFFFFFFFFFFFFFF]


def double_bits(rng: random.Random, edge: int | None = None) -> int:
    """A double's bits: EDGE_DOUBLES and the NaNs by edge, else random ones
    of every magnitude, values that round at a digit, and any bits but a
    signalling NaN's."""
    edges = [dbits(v) for v in EDGE_DOUBLES] + NAN_BITS
    if edge is not None:
        return edges[edge % len(edges)]
    r = rng.random()
    if r < 0.25:
        return rng.choice(edges)
    if r < 0.45:
        # A half at some digit, or just either side of it.
        v = (rng.randrange(10 ** rng.randrange(1, 9)) + 0.5) * 10.0 ** rng.randrange(-12, 12)
        b = dbits(v * rng.choice((1, -1)))
        return b + rng.choice((0, 0, 1, -1)) & M64
    if r < 0.7:
        return dbits(math.ldexp(1.0 + rng.random(), rng.randrange(-1074, 1024)) * rng.choice((1, -1)))
    if r < 0.85:
        return dbits(rng.uniform(-1e6, 1e6))
    b = rng.getrandbits(64)
    if b & 0x7FF0000000000000 == 0x7FF0000000000000 and b & 0x000FFFFFFFFFFFFF:
        b |= 0x0008000000000000
    return b


EDGE_DOUBLE_COUNT = len(EDGE_DOUBLES) + len(NAN_BITS)


def ldouble_bytes(rng: random.Random, edge: int | None) -> bytes:
    """An 80-bit extended value: a double's (as the runtime's __dtold makes
    them), or zero, denormals, unnormals, pseudo-infinities, the extended
    range, infinities and the NaNs ($I10_OUTPUT's 1#SNAN, 1#IND, 1#QNAN)."""
    specials = [(0, 0, 0), (0x8000, 0, 0), (0, 0, 1), (0, 0x40000000, 0), (0x7FFF, 0x80000000, 0),
                (0xFFFF, 0x80000000, 0), (0x7FFF, 0xC0000000, 0), (0xFFFF, 0xC0000000, 0),
                (0x7FFF, 0xC0000000, 1), (0x7FFF, 0x80000000, 1), (0x7FFF, 0xA0000000, 0),
                (0x3FFF, 0x80000000, 0), (0x3FFE, 0xFFFFFFFF, 0xFFFFFFFF), (0x7FFE, 0xFFFFFFFF, 0xFFFFFFFF),
                (0x0001, 0x80000000, 0), (0x4000, 0x40000000, 0), (0x43FF, 0x80000000, 0x12345678),
                (0x3BFF, 0xFFFFFFFF, 0)]
    if edge is not None and edge < len(specials) or edge is None and rng.random() < 0.2:
        se, hi, lo = specials[edge] if edge is not None else rng.choice(specials)
    elif rng.random() < 0.5 and edge is None or edge is not None:
        b = double_bits(rng, None if edge is None else edge - len(specials))
        sign, e, f = b >> 63, b >> 52 & 0x7FF, b & ((1 << 52) - 1)
        if e == 0x7FF:
            se, m = sign << 15 | 0x7FFF, 1 << 63 | f << 11
        elif e == 0:
            # A denormal double, normalised.
            se, m = sign << 15, 0
            if f:
                n = f.bit_length()
                se, m = sign << 15 | 0x3C01 - (53 - n), f << (64 - n)
        else:
            se, m = sign << 15 | e + 0x3C00, 1 << 63 | f << 11
        hi, lo = m >> 32, m & M32
    else:
        se = rng.getrandbits(16) if rng.random() < 0.3 else rng.getrandbits(1) << 15 | rng.randrange(0x3F00, 0x4100)
        hi, lo = rng.getrandbits(32) | (0x80000000 if rng.random() < 0.9 else 0), rng.getrandbits(32)
    return struct.pack("<IIH", lo, hi, se)


def ld12_bytes(rng: random.Random, edge: int | None) -> bytes:
    """A 12-byte _LDBL12 as __strgtold12 and the multiplications make them:
    a 16-bit extension of the mantissa below an LDOUBLE (ldouble_bytes)."""
    ext = rng.getrandbits(16) if rng.random() < 0.7 else rng.choice((0, 0x8000, 0x7FFF, 0xFFFF))
    return struct.pack("<H", ext) + ldouble_bytes(rng, edge)


def man12_bytes(rng: random.Random, edge: int | None) -> bytes:
    """A mantissa of three dwords (and room after it): zero, single bits
    at the dwords' edges, all ones, top bits set, random."""
    edges = [(0, 0, 0), (0x80000000, 0, 0), (0, 0, 1), (1, 0, 0), (0, 0x80000000, 0), (M32, M32, M32),
             (0x80000000, 0, 0x80000000), (0xFFFFFFFF, 0, 0), (0, 0, 0x800), (0x80000000, 0x400, 0)]
    if edge is not None and edge < len(edges):
        words = edges[edge]
    elif rng.random() < 0.3:
        words = rng.choice(edges)
    else:
        words = [rng.getrandbits(32) if rng.random() < 0.8 else rng.choice((0, M32)) for _ in range(3)]
    return struct.pack("<III", *words) + rng.randbytes(0x14)


# ------------------------------------------------------------- text

def float_text(rng: random.Random, edge: int | None) -> bytes:
    """Text for __strgtold12, atof and scanf's floating point: numbers with
    signs, points, exponents (e, E, d, D, and the implicit E of a sign),
    leading and trailing zeros, more digits than are kept, exponents out of
    range, white space (some that only isspace skips) and the forms that end
    early."""
    edges = [b"0", b"1", b"-1", b"+1.5", b"1.5e10", b"1e308", b"1.8e308", b"1e-308", b"4.9e-324", b"2e-324",
             b"1e400", b"1e-400", b"123456789012345678901234567890", b"0.000000000000000000000000000001",
             b"1.2345678901234567890123456789e5", b"99999999999999999999999999", b"9999999999999999999999995",
             b"1234567890123456789012345", b"12345678901234567890123456", b".5", b"-.5", b"5.", b".", b"-", b"+",
             b"e5", b"1e", b"1e+", b"1e-", b"1E+05", b"1d5", b"1D-5", b"1+5", b"1-5", b"  \t\n\r12.5",
             b"\v1", b"\f1", b"00001.0000", b"0x10", b"inf", b"nan", b"1e5201", b"1e-5201", b"1e99999",
             b"0e99999", b"0.0", b"-0", b"1.e5", b"--1", b"1..5", b"3.14159265358979323846", b"2.5", b"0.1",
             b"65.5", b"1e-5200"]
    if edge is not None:
        return edges[edge % len(edges)]
    if rng.random() < 0.25:
        return rng.choice(edges)
    out = bytearray(rng.choice((b"", b"", b" ", b"\t ", b"\n")))
    out += rng.choice((b"", b"", b"-", b"+"))
    n = rng.choice((0, 1, 1, 2, 3, 5, 10, 17, 20, 26, 40))
    out += bytes(rng.choice(b"0123456789") for _ in range(n))
    if rng.random() < 0.6:
        out += b"." + bytes(rng.choice(b"0123456789") for _ in range(rng.choice((0, 1, 2, 4, 8, 20, 30))))
    if rng.random() < 0.4:
        out += rng.choice(b"eEdD").to_bytes(1, "little") + rng.choice((b"", b"-", b"+"))
        out += str(rng.choice((rng.randrange(10), rng.randrange(400), rng.randrange(6000)))).encode()
    if rng.random() < 0.3:
        out += rng.choice((b"x", b"e", b"+", b" 5", b"\x80", b".5", b"-1"))
    return bytes(out)


FLOAT_TEXT_EDGES = 60


def cvt_text(rng: random.Random, edge: int | None) -> bytes:
    """What printf's floating-point conversions write before _forcdecpt and
    _cropzeros see it: digits with and without a point and zeros, an
    exponent, a sign, the infinities' and NaNs' names."""
    edges = [b"123", b"-123", b"1.2300", b"1.0000", b"100.000", b"0.000", b"1.2300e+005", b"1.000000e-005",
             b"-1.2e+000", b"1e+005", b"0", b"1#INF", b"-1#IND", b"1.#INF00", b"1.#QNAN0", b"10", b"1.5E+300",
             b"0.000100", b"", b"-0.000"]
    if edge is not None and edge < len(edges):
        return edges[edge]
    if rng.random() < 0.3:
        return rng.choice(edges)
    out = bytearray(rng.choice((b"", b"-")))
    out += str(rng.randrange(10 ** rng.randrange(1, 6))).encode()
    if rng.random() < 0.7:
        out += b"." + bytes(rng.choice(b"0123456789000") for _ in range(rng.randrange(8)))
    if rng.random() < 0.4:
        out += rng.choice(b"eE").to_bytes(1, "little") + rng.choice(b"+-").to_bytes(1, "little") + \
            b"%03d" % rng.randrange(400)
    return bytes(out)


def digits(rng: random.Random, n: int) -> bytes:
    return bytes(rng.choice(b"0123456789") for _ in range(n))


# ------------------------------------------------------------- printf

# The formats the game passes (docs/re/crt.md, "Formatted output and
# input": the literals in the exe and in its text files), each with the
# arguments' kinds: i an int, s a string, c a character, u an unsigned
# int, q an int64, f a double.
GAME_PRINTF = [(b"%d", "i"), (b"%s", "s"), (b"%s: %d", "si"), (b"%s %s", "ss"), (b"+%d", "i"),
               (b"%s: $LINK<%s=%d>", "ssi"), (b"%d / %d", "ii"), (b"%d.%02d%c", "iic"), (b"%I64u", "q"),
               (b"%d.%02d", "ii"), (b"%5.1f", "f"), (b"{%d}", "i"), (b"%lu", "u"), (b"%ld wants to contact us", "i"),
               (b"X%08lxX", "u"), (b"%d%%", "i"), (b"%02x", "u"), (b"%03d", "i"), (b"%s=", "s"),
               (b"\\Player_%d\\%s", "is"), (b"%d.%d.%d.%d", "iiii"), (b"%s %s (%s)", "sss"),
               (b"^%d%% %s", "is"), (b"Our %s defeated %s near %s.", "sss"), (b"30-50% of surface", ""),
               (b"% of world population:", ""), (b"%s(%s)", "ss"), (b"%s|%d", "si"), (b"MODE %s +b *!*@%s", "ss")]
# Edge cases of the syntax: formats that end inside a conversion, lone and
# repeated parts, flags in every order, '*' widths and precisions, the
# sizes, and characters that are no conversion.
EDGE_PRINTF = [(b"", ""), (b"%", ""), (b"%5", ""), (b"%-", ""), (b"%.", ""), (b"%.*", "i"), (b"%I", ""), (b"%I6", ""),
               (b"%I64", ""), (b"%I6d", "i"), (b"%l", ""), (b"%h", ""), (b"%%", ""), (b"%y%d%y", "i"),
               (b"%-+ #05d", "i"), (b"%+-d|%0-5d|% d|% +d", "iiii"), (b"%*d|%-*d", "iiii"), (b"%.*s", "is"),
               (b"%*.*f", "iif"), (b"%#x %#X %#o %#o", "iiii"), (b"%#.0f %#g %#e", "fff"), (b"%.0e %.0f %.0g", "fff"),
               (b"%p %08p %-12p", "iii"), (b"%hd %hu %hx", "iii"), (b"%I64d %I64x %I64o", "qqq"), (b"%c%C%lc%wc", "iiii"),
               (b"%S %ls %ws %hs", "SSSs"), (b"%Z %wZ", "ZY"), (b"%n%hn", "nn"), (b"%e %E %g %G %f", "fffff"),
               (b"%.20f %.17e %.30g", "fff"), (b"%5%|%-5%", ""), (b"%3c|%-3c", "ii"), (b"%.3s|%10.3s", "ss"),
               (b"%010.3f|%+.2e|% g", "fff"), (b"%#.3g|%#g|%g", "fff"), (b"%u %u", "ii"), (b"%x%X", "ii"),
               (b"%i", "i"), (b"%-08d|%08.3d", "ii"), (b"%.0d|%.0x", "ii"), (b"%lld %Lf", "if"), (b"%w", ""),
               (b"%hc %hC", "ii"), (b"\x81%d", "i"), (b"%\x81d", "i")]
PRINTF_EDGES = len(GAME_PRINTF) + len(EDGE_PRINTF)

INT_EDGES = [0, 1, M32, 0x7FFFFFFF, 0x80000000, 0xFFFF, 0x8000, 0x7FFF, 0x10000, 255, 256, 9, 10, 99, 100, 0xFFFF8000,
             1234567890, 42]
INT64_EDGES = [0, 1, M64, 1 << 63, (1 << 63) - 1, 0xFFFFFFFF, 1 << 32, 10 ** 19, 12345678901234567890 & M64]


def int_value(rng: random.Random) -> int:
    r = rng.random()
    if r < 0.3:
        return rng.choice(INT_EDGES)
    if r < 0.6:
        return rng.randrange(-1000, 1000) & M32
    return rng.getrandbits(rng.choice((8, 16, 24, 32)))


def text_value(rng: random.Random, n: int) -> bytes:
    return bytes(rng.choice(b"abcdefghij KLMNOPQ012345.-%\xe9\x80") for _ in range(n))


class Case:
    """A format with the data it needs in place: `fmt` its address, `words`
    the dwords of its arguments, `length` the output's length as far as the
    tester can tell (printf), `input` the scanned text (scanf)."""

    def __init__(self):
        self.fmt = 0
        self.words: list[int] = []
        self.length = 0
        self.input = b""


def place(lay, st, data: bytes, align: int | None = None, rng: random.Random | None = None) -> int:
    a = lay.place(len(data), align if align is not None else rng.randrange(4))
    st.write(a, data)
    return a


def printf_arg(rng: random.Random, lay, st, kind: str, words: list[int]) -> int:
    """Appends an argument of `kind` (GAME_PRINTF's letters, and S a wide
    string, Z and Y counted strings, n a %n target) to `words`; returns its
    output's length, as far as it is known."""
    if kind in "iuc":
        words.append(int_value(rng) if kind != "c" else rng.randrange(0x20, 0x7F))
        return 11
    if kind == "q":
        v = rng.choice(INT64_EDGES) if rng.random() < 0.4 else rng.getrandbits(64)
        words += [v & M32, v >> 32]
        return 20
    if kind == "f":
        b = double_bits(rng)
        words += [b & M32, b >> 32]
        return 24
    if kind == "n":
        words.append(place(lay, st, rng.randbytes(4), 0))
        return 0
    if kind in "sS":
        if rng.random() < 0.08:
            words.append(0)
            return 6
        n = rng.choice((0, 1, 3, 8, 20, 40))
        if kind == "s":
            words.append(place(lay, st, text_value(rng, n) + b"\0", rng=rng))
        else:
            units = [rng.randrange(0x20, 0x100) if rng.random() < 0.9 else rng.randrange(0x100, 0x10000)
                     for _ in range(n)]
            words.append(place(lay, st, b"".join(u.to_bytes(2, "little") for u in units) + b"\0\0",
                               rng.randrange(2) * 2))
        return n
    # A counted string: {Length, MaximumLength, Buffer}, wide for Y.
    r = rng.random()
    if r < 0.1:
        words.append(0)
        return 6
    n = rng.choice((0, 1, 5, 12))
    data = text_value(rng, n) if kind == "Z" else b"".join(bytes([c, 0]) for c in text_value(rng, n))
    buf = 0 if r < 0.2 else place(lay, st, data + b"\0\0", 0)
    words.append(place(lay, st, struct.pack("<HHI", len(data), len(data) + 2, buf), 0))
    return n


def printf_conversion(rng: random.Random) -> tuple[bytes, str]:
    """A random conversion specification and the kinds of its arguments."""
    kinds = ""
    spec = bytearray(b"%")
    spec += bytes(rng.sample(b"-+ #0", rng.choice((0, 0, 0, 1, 1, 2, 3, 5))))
    conv = rng.choices("disuxXcfeEgGpnoCSZ%y", (20, 4, 15, 4, 4, 2, 3, 4, 2, 1, 3, 1, 2, 1, 2, 1, 1, 1, 1, 1))[0]
    floating = conv in "feEgG"
    r = rng.random()
    if r < 0.15:
        spec += b"*"
        kinds += "w"
    elif r < 0.5:
        spec += str(rng.choice((0, 1, 2, 3, 5, 8, 10, 12, 20, 40))).encode()
    r = rng.random()
    if r < 0.15:
        spec += b".*"
        kinds += "p"
    elif r < 0.5:
        spec += b"." + (str(rng.choice((0, 1, 2, 3, 5, 6, 10, 15, 16, 17, 18, 20, 30, 60))).encode()
                        if rng.random() < 0.9 else b"")
    size = rng.choices(("", "h", "l", "w", "I64", "L"), (30, 3, 5, 1, 2, 1))[0]
    if conv in "diuxXo" and size == "I64":
        kinds += "q"
    elif conv in "diuxXopcC":
        kinds += "i"
    elif floating:
        kinds += "f"
    elif conv == "n":
        kinds += "n"
    elif conv in "sS":
        wide = conv == "S" and size != "h" or conv == "s" and size in ("l", "w")
        kinds += "S" if wide else "s"
    elif conv == "Z":
        kinds += "Y" if size == "w" else "Z"
    return bytes(spec) + size.encode() + conv.encode(), kinds


def printf_case(rng: random.Random, lay, st, edge: int | None) -> Case:
    """A printf format and its arguments (module doc), in place."""
    case = Case()
    if edge is not None:
        fmt, kinds = (GAME_PRINTF + EDGE_PRINTF)[edge % PRINTF_EDGES]
    elif rng.random() < 0.25:
        fmt, kinds = rng.choice(GAME_PRINTF + EDGE_PRINTF)
    else:
        fmt, kinds = bytearray(), ""
        for _ in range(rng.choice((1, 1, 2, 3, 5, 8))):
            if rng.random() < 0.4:
                fmt += text_value(rng, rng.randrange(1, 6)).replace(b"%", b"%%")
            spec, k = printf_conversion(rng)
            fmt += spec
            kinds += k
        fmt = bytes(fmt)
    length = len(fmt)
    for k in kinds:
        if k in "wp":
            # A '*' width or precision: small, now and then negative.
            v = rng.choice((0, 1, 5, 10, 20, M32, -5 & M32, -20 & M32)) if k == "w" else \
                rng.choice((0, 1, 3, 6, 17, 30, M32, -2 & M32))
            case.words.append(v)
            length += v if v < 100 else 0
        else:
            length += printf_arg(rng, lay, st, k, case.words)
    case.length = length
    case.fmt = place(lay, st, fmt + b"\0", rng=rng)
    return case


def printf_count(rng: random.Random, case: Case, edge: int | None) -> int:
    """_vsnprintf's count, around the output's length."""
    n = case.length
    picks = [0, 1, n - 2, n - 1, n, n + 1, n + 2, 0x7FFFFFFF, M32, 0x400]
    if edge is not None:
        return picks[edge % len(picks)] & M32
    return max(0, n + rng.randint(-4, 4)) if rng.random() < 0.7 else rng.choice(picks) & M32


# ------------------------------------------------------------- scanf

# The game's formats (docs/re/crt.md) with input for them.
GAME_SCANF = [(b" = %d", b" = 12"), (b" = %d", b"=-7"), (b"%d\n", b"42\n"), (b"%d\n", b"x"),
              (b"%s %d %d %d %d %d\n", b"name 1 2 3 4 5\n"), (b"%s %d %d %d %d %d\n", b"name 1 2"),
              (b"%x", b"ffFF"), (b"%x", b"0x1a"), (b"HTTP/%d.%d %d %n", b"HTTP/1.1 200 OK"),
              (b"HTTP/%d.%d %d %n", b"HTTP/1.0 404")]
EDGE_SCANF = [(b"", b"abc"), (b"%d", b""), (b"%d", b"   "), (b"%%", b"%"), (b"%%", b"x"), (b"%5d", b"1234567"),
              (b"%0d", b"5"), (b"%*d %d", b"1 2"), (b"%i %i %i", b"0x10 010 -10"), (b"%o %o", b"777 8"),
              (b"%u %u", b"-1 4294967296"), (b"%I64d %I64x", b"-9223372036854775808 ffffffffffffffff"),
              (b"%hd %ld %Ld", b"70000 70000 1"), (b"%c%c%3c", b"abcdef"), (b"%s", b"word rest"),
              (b"%3s %s", b"abcdef g"), (b"%[a-z]%[^a-z]", b"abcXYZ"), (b"%[]abc]", b"]a]b"),
              (b"%[z-a]", b"mmm"), (b"%[^]]", b"abc]"), (b"%[", b"x"), (b"%e %f %g", b"1.5 -2e3 .5"),
              (b"%lf %Lf %le", b"1e308 1e-400 3.5e"), (b"%5f", b"123.456"), (b"%f", b"-"), (b"%f", b"1e+x"),
              (b"%p %n", b"12345678 "), (b"%d%n%d", b"1 2"), (b"abc%d", b"abd5"), (b" %d", b"\t\n\v\f 9"),
              (b"%x", b"0x"), (b"%i", b"0x"), (b"%i", b"09"), (b"%X%d", b"ag"), (b"%2x", b"abc"),
              (b"%1i", b"-5"), (b"%2i", b"0x5"), (b"%lc %C %S %ls", b"ab cd"), (b"%w", b"1"), (b"%y", b"y"),
              (b"%*s%*c%*[a-z]", b"ab c def"), (b"%d %d", b"5"), (b"%F%N%d", b"7"), (b"%I6d", b"1"),
              (b"%n", b""), (b"%d%%", b"5%"), (b"%\x80", b"\x80")]
SCANF_EDGES = len(GAME_SCANF) + len(EDGE_SCANF)


def scanf_conversion(rng: random.Random) -> tuple[bytes, bytes]:
    """A random conversion and input for it (or not quite)."""
    conv = rng.choices("dixXoupcsSCefgn[%", (12, 3, 4, 1, 2, 2, 1, 3, 6, 1, 1, 2, 3, 2, 1, 3, 1))[0]
    spec = bytearray(b"%")
    if rng.random() < 0.15:
        spec += b"*"
    width = rng.choice((None, None, None, 1, 2, 3, 5, 10, 400))
    if width is not None:
        spec += str(width).encode()
    if conv in "dixXoun":
        spec += rng.choice((b"", b"", b"h", b"l", b"I64", b"L", b"F", b"N"))
    elif conv in "efg":
        spec += rng.choice((b"", b"l", b"L", b"h"))
    elif conv in "csCS[":
        spec += rng.choice((b"", b"", b"l", b"h", b"w"))
    if conv == "[":
        sets = [b"a-z]", b"^a-z]", b"]a-c]", b"^]]", b"0-9.]", b"-a]", b"a-]", b"z-a]", b"^ \t]", b"abc"]
        spec += b"[" + rng.choice(sets)
    else:
        spec += conv.encode()
    if conv in "di":
        text = rng.choice((b"", b"-", b"+")) + str(rng.choice((0, 1, 7, 42, 2147483647, 2147483648, 99999999999,
                                                               rng.randrange(10 ** 6)))).encode()
        if conv == "i" and rng.random() < 0.4:
            text = rng.choice((b"0x1F", b"017", b"0X", b"08", b"-0x10"))
    elif conv in "xXp":
        text = rng.choice((b"", b"0x", b"0X")) + b"%x" % rng.getrandbits(rng.choice((4, 16, 32, 40)))
    elif conv == "o":
        text = b"%o" % rng.getrandbits(20) + rng.choice((b"", b"8", b"9"))
    elif conv == "u":
        text = rng.choice((b"", b"-")) + str(rng.getrandbits(33)).encode()
    elif conv in "efg":
        text = float_text(rng, None).strip()
    elif conv in "cC":
        text = text_value(rng, rng.randrange(1, 6))
    elif conv in "sS[":
        text = bytes(rng.choice(b"abcxyz019.-]^ \t") for _ in range(rng.randrange(0, 12)))
    else:
        text = b""
    if rng.random() < 0.1:
        text = text_value(rng, 3)
    return bytes(spec), text


def scanf_targets(rng: random.Random, lay, st, fmt: bytes, words: list[int]):
    """A pointer to room enough for each assignment of `fmt` (a field of the
    widest kind, or a string of the input's length and more), in place."""
    k = 0
    while (k := fmt.find(b"%", k)) >= 0:
        k += 1
        if fmt[k:k + 1] == b"%":
            k += 1
            continue
        if fmt[k:k + 1] == b"*":
            continue
        words.append(place(lay, st, rng.randbytes(0x1A0), 0))


def scanf_case(rng: random.Random, lay, st, edge: int | None) -> Case:
    """A scanf format, its input and the pointers it assigns through, in
    place."""
    case = Case()
    if edge is not None:
        fmt, text = (GAME_SCANF + EDGE_SCANF)[edge % SCANF_EDGES]
    elif rng.random() < 0.2:
        fmt, text = rng.choice(GAME_SCANF + EDGE_SCANF)
    else:
        fmt, text = bytearray(), bytearray()
        for _ in range(rng.choice((1, 1, 2, 3, 4, 6))):
            r = rng.random()
            if r < 0.15:
                lit = rng.choice((b",", b"x", b"=", b"ab"))
                fmt += lit
                text += lit if rng.random() < 0.85 else b"?"
            elif r < 0.3:
                fmt += rng.choice((b" ", b"\t", b"\n"))
            spec, t = scanf_conversion(rng)
            fmt += spec
            text += rng.choice((b"", b" ", b"  ", b"\t", b"\n")) + t
        fmt, text = bytes(fmt), bytes(text)
    scanf_targets(rng, lay, st, fmt, case.words)
    case.input = text
    case.fmt = place(lay, st, fmt + b"\0", rng=rng)
    return case


# ------------------------------------------------------------- placed kinds

# The kinds of arguments that this module places (value()), with their
# numbers of edge cases.
KINDS = {"printf-format": PRINTF_EDGES, "printf-varargs": 1, "printf-va-list": 1, "printf-count": 10,
         "scanf-format": SCANF_EDGES, "scanf-varargs": 1, "scanf-va-list": 1, "scanf-input": 1, "scanf-stream": 1,
         "double-pointer": EDGE_DOUBLE_COUNT, "ldouble": 18 + EDGE_DOUBLE_COUNT, "ld12": 18 + EDGE_DOUBLE_COUNT,
         "man12": 10, "mantissa-digits": 4, "fp-format": 2, "float-text": FLOAT_TEXT_EDGES, "cvt-digits": 6,
         "cvt-text": 20, "strflt": 12, "va-pointer": 1}
# Those that are lists of stack dwords.
LISTS = {"printf-varargs", "scanf-varargs", "ldouble"}
# The IEEE formats' descriptors, as _IeeeDbl and _IeeeFlt hold them.
FP_FORMATS = [(0x400, -0x3FF & M32, 0x35, 0xB, 0x40, 0x3FF), (0x80, -0x7F & M32, 0x18, 8, 0x20, 0x7F)]
# A string FILE for reading (_IOREAD | _IOSTRG), sscanf's.
STRING_READ = 0x49


def value(rng: random.Random, lay, st, base: str, index: int | None, ctx: dict) -> int | list[int]:
    """A value of one of KINDS: an address of what it places, or for LISTS
    the dwords themselves. `index` is the state's in its edge states, else
    None; `ctx` holds the state's printf or scanf case."""
    edge = None if index is None else index % KINDS[base]
    if base.startswith("printf-"):
        case = ctx.get("printf") or ctx.setdefault("printf", printf_case(
            rng, lay, st, None if index is None else index % PRINTF_EDGES))
        if base == "printf-format":
            return case.fmt
        if base == "printf-varargs":
            return list(case.words)
        if base == "printf-count":
            return printf_count(rng, case, edge)
        # Room after the arguments: a malformed format reads on.
        return place(lay, st, b"".join(w.to_bytes(4, "little") for w in case.words) + rng.randbytes(0x20), 0)
    if base.startswith("scanf-"):
        case = ctx.get("scanf") or ctx.setdefault("scanf", scanf_case(
            rng, lay, st, None if index is None else index % SCANF_EDGES))
        if base == "scanf-format":
            return case.fmt
        if base == "scanf-varargs":
            return list(case.words)
        if base == "scanf-va-list":
            return place(lay, st, b"".join(w.to_bytes(4, "little") for w in case.words) + rng.randbytes(0x20), 0)
        text = place(lay, st, case.input + b"\0", rng=rng)
        if base == "scanf-input":
            return text
        # _ptr, _cnt, _base, _flag, _file, _charbuf, _bufsiz, _tmpfname.
        return place(lay, st, struct.pack("<IiIIIIII", text, len(case.input), text, STRING_READ, M32,
                                          rng.getrandbits(32), 0, 0), 0)
    if base == "double-pointer":
        return place(lay, st, double_bits(rng, edge).to_bytes(8, "little") + rng.randbytes(8), 0)
    if base == "ldouble":
        data = ldouble_bytes(rng, edge) + rng.randbytes(2)
        return [int.from_bytes(data[o:o + 4], "little") for o in range(0, 12, 4)]
    if base == "ld12":
        return place(lay, st, ld12_bytes(rng, edge) + rng.randbytes(4), 0)
    if base == "man12":
        return place(lay, st, man12_bytes(rng, edge), 0)
    if base == "mantissa-digits":
        # The first digit nonzero: ___mtold12 of zeros never ends.
        data = bytes([rng.randrange(1, 10)]) + bytes(
            [0] * 0x1F if edge == 1 else [9] * 0x1F if edge == 2 else
            [rng.randrange(10) if rng.random() < 0.8 else 0 for _ in range(0x1F)])
        return place(lay, st, data, rng=rng)
    if base == "fp-format":
        f = FP_FORMATS[edge % 2 if edge is not None else rng.randrange(2)]
        return place(lay, st, struct.pack("<6I", *f), 0)
    if base == "float-text":
        return place(lay, st, float_text(rng, edge) + b"\0", rng=rng)
    if base == "cvt-digits":
        # A digit string with room to move it on by the shifts.
        n = [0, 1, 2, 17, 21, 40][edge] if edge is not None else rng.randrange(30)
        data = digits(rng, n) + b"\0"
        return place(lay, st, data + rng.randbytes(0x200 - len(data)), 0)
    if base == "cvt-text":
        data = cvt_text(rng, edge) + b"\0"
        return place(lay, st, data + rng.randbytes(0x20), rng=rng)
    if base == "strflt":
        # STRFLT {sign, decpt, flag, mantissa}: _fltout2's, and others.
        e = edge if edge is not None else rng.randrange(12)
        mant = digits(rng, rng.choice((1, 5, 17, 17))) if e < 9 else [b"", b"1#INF", b"9" * 17][e - 9]
        if e == 0:
            mant = b"0"
        man = place(lay, st, mant + b"\0" + rng.randbytes(8), rng=rng)
        sign = rng.choice((ord("-"), ord(" "))) if e != 5 else rng.getrandbits(32)
        decpt = [rng.randrange(-5, 25), 1, 0, -1, 309, -307, rng.randrange(-330, 330), 17, 21][e % 9]
        return place(lay, st, struct.pack("<IiII", sign, decpt, rng.randrange(2), man), 0)
    # va-pointer: a va_list's place, pointing into arguments.
    args = rng.randbytes(0x40)
    block = place(lay, st, args, 0)
    return place(lay, st, (block + 4 * rng.randrange(12)).to_bytes(4, "little"), 0)
