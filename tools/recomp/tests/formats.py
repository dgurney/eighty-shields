"""The overrides suite's kinds for the C runtime's formatted output
(civ3/crt/output.cpp): printf formats of MSVC 6's syntax with the arguments
that go with them.

A test's printf- kinds share one format per state (printf_case): the
format string, its arguments (as the dwords of a va_list, which the
printf-varargs kind puts on the stack and printf-va-list in the data
region). The first states go through the formats the game passes (the
survey of docs/re/crt.md), then edge cases of the syntax; the others are
random, with every conversion, flag, width, precision and size, '*',
integers at their limits and doubles at the edges of each conversion's
rounding, infinities, NaNs and denormals.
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
    # write_multi_char's counts, a field's width less its text's length:
    # none, a few, the widest field's (the image's format strings' widest
    # is %32S's) and negative ones, of texts longer than their width (the
    # recorded games' to -28).
    "write-count": [0, 1, 2, 3, 0x10, 32, M32, (-28) & M32],
}


def numeric(rng: random.Random, base: str) -> int:
    r = rng.random()
    if r < 0.2:
        return rng.choice(NUMERIC[base])
    # write-count
    return rng.randrange(-28, 33) & M32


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


# ------------------------------------------------------------- printf

# The formats the game passes (docs/re/crt.md, "Formatted output and
# input": the literals in the exe and in its text files), each with the
# arguments' kinds: i an int, s a string, c a character, u an unsigned
# int, q an int64, f a double.
# (The game passes the two texts with "% o" no argument: their conversion
# takes the caller's next dword, which the state gives as an int.)
GAME_PRINTF = [(b"%d", "i"), (b"%s", "s"), (b"%s: %d", "si"), (b"%s %s", "ss"), (b"+%d", "i"),
               (b"%s: $LINK<%s=%d>", "ssi"), (b"%d / %d", "ii"), (b"%d.%02d%c", "iic"), (b"%I64u", "q"),
               (b"%d.%02d", "ii"), (b"%5.1f", "f"), (b"{%d}", "i"), (b"%lu", "u"), (b"%ld wants to contact us", "i"),
               (b"X%08lxX", "u"), (b"%d%%", "i"), (b"%02x", "u"), (b"%03d", "i"), (b"%s=", "s"),
               (b"\\Player_%d\\%s", "is"), (b"%d.%d.%d.%d", "iiii"), (b"%s %s (%s)", "sss"),
               (b"^%d%% %s", "is"), (b"Our %s defeated %s near %s.", "sss"), (b"30-50% of surface", "i"),
               (b"% of world population:", "i"), (b"%s(%s)", "ss"), (b"%s|%d", "si"), (b"MODE %s +b *!*@%s", "ss")]
# Edge cases of the syntax: formats that end inside a conversion, lone and
# repeated parts, flags in every order, '*' widths and precisions (w and p,
# small ones: a fixed double of a precision of 512, the most, overruns
# _output's buffer, and a width of a billion never ends), the sizes, and
# characters that are no conversion.
EDGE_PRINTF = [(b"", ""), (b"%", ""), (b"%5", ""), (b"%-", ""), (b"%.", ""), (b"%.*", "p"), (b"%I", ""), (b"%I6", ""),
               (b"%I64", ""), (b"%I6d", "i"), (b"%l", ""), (b"%h", ""), (b"%%", ""), (b"%y%d%y", "i"),
               (b"%-+ #05d", "i"), (b"%+-d|%0-5d|% d|% +d", "iiii"), (b"%*d|%-*d", "wiwi"), (b"%.*s", "ps"),
               (b"%*.*f", "wpf"), (b"%#x %#X %#o %#o", "iiii"), (b"%#.0f %#g %#e", "fff"), (b"%.0e %.0f %.0g", "fff"),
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
    the dwords of its arguments."""

    def __init__(self):
        self.fmt = 0
        self.words: list[int] = []


def place(lay, st, data: bytes, align: int | None = None, rng: random.Random | None = None, room: int = 0) -> int:
    """Places `data` with `room` bytes after it, which the driver fills."""
    a = lay.place(len(data) + room, align if align is not None else rng.randrange(4))
    if data:
        st.write(a, data)
    return a


def printf_arg(rng: random.Random, lay, st, kind: str, words: list[int]):
    """Appends an argument of `kind` (GAME_PRINTF's letters, and S a wide
    string, Z and Y counted strings, n a %n target) to `words`."""
    if kind in "iuc":
        words.append(int_value(rng) if kind != "c" else rng.randrange(0x20, 0x7F))
        return
    if kind == "q":
        v = rng.choice(INT64_EDGES) if rng.random() < 0.4 else rng.getrandbits(64)
        words += [v & M32, v >> 32]
        return
    if kind == "f":
        b = double_bits(rng)
        words += [b & M32, b >> 32]
        return
    if kind == "n":
        words.append(place(lay, st, b"", 0, room=4))
        return
    if kind in "sS":
        if rng.random() < 0.08:
            words.append(0)
            return
        n = rng.choice((0, 1, 3, 8, 20, 40))
        if kind == "s":
            words.append(place(lay, st, text_value(rng, n) + b"\0", rng=rng))
        else:
            units = [rng.randrange(0x20, 0x100) if rng.random() < 0.9 else rng.randrange(0x100, 0x10000)
                     for _ in range(n)]
            words.append(place(lay, st, b"".join(u.to_bytes(2, "little") for u in units) + b"\0\0",
                               rng.randrange(2) * 2))
        return
    # A counted string: {Length, MaximumLength, Buffer}, wide for Y.
    r = rng.random()
    if r < 0.1:
        words.append(0)
        return
    n = rng.choice((0, 1, 5, 12))
    data = text_value(rng, n) if kind == "Z" else b"".join(bytes([c, 0]) for c in text_value(rng, n))
    buf = 0 if r < 0.2 else place(lay, st, data + b"\0\0", 0)
    words.append(place(lay, st, struct.pack("<HHI", len(data), len(data) + 2, buf), 0))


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
    if conv in "diuxXop" and size == "I64":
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


# The most a random format may print: sprintf's buffer (buffer:0x400 in
# overrides.toml), which the game's formats never overrun.
PRINTF_MOST = 0x400


def printf_most(spec: bytes) -> int:
    """The most a conversion of printf_conversion's prints: its width or
    its digits, a fixed double's up to 309 of them before the point, and
    its precision after it, 40 for a '*' width or precision (their values
    in printf_case are smaller) and the strings' 40 characters."""
    nums = [int(n) for n in bytes(c if 0x30 <= c <= 0x39 else 0x20 for c in spec.replace(b"*", b"40")).split()]
    return sum(nums) + (330 if spec[-1:] in b"f" else 40)


def printf_case(rng: random.Random, lay, st, edge: int | None) -> Case:
    """A printf format and its arguments (module doc), in place. A random
    format prints at most PRINTF_MOST bytes (printf_most)."""
    case = Case()
    if edge is not None:
        fmt, kinds = (GAME_PRINTF + EDGE_PRINTF)[edge % PRINTF_EDGES]
    elif rng.random() < 0.25:
        fmt, kinds = rng.choice(GAME_PRINTF + EDGE_PRINTF)
    else:
        fmt, kinds, most = bytearray(), "", 0
        for _ in range(rng.choice((1, 1, 2, 3, 5, 8))):
            text = text_value(rng, rng.randrange(1, 6)).replace(b"%", b"%%") if rng.random() < 0.4 else b""
            spec, k = printf_conversion(rng)
            if most + len(text) + printf_most(spec) >= PRINTF_MOST:
                break
            most += len(text) + printf_most(spec)
            fmt += text + spec
            kinds += k
        fmt = bytes(fmt)
    for k in kinds:
        if k in "wp":
            # A '*' width or precision: small, now and then negative.
            v = rng.choice((0, 1, 5, 10, 20, M32, -5 & M32, -20 & M32)) if k == "w" else \
                rng.choice((0, 1, 3, 6, 17, 30, M32, -2 & M32))
            case.words.append(v)
        else:
            printf_arg(rng, lay, st, k, case.words)
    case.fmt = place(lay, st, fmt + b"\0", rng=rng)
    return case


# ------------------------------------------------------------- placed kinds

# The kinds of arguments that this module places (value()), with their
# numbers of edge cases.
KINDS = {"printf-format": PRINTF_EDGES, "printf-varargs": 1, "printf-va-list": 1, "va-pointer": 1}
# Those that are lists of stack dwords.
LISTS = {"printf-varargs"}


def value(rng: random.Random, lay, st, base: str, index: int | None, ctx: dict) -> int | list[int]:
    """A value of one of KINDS: an address of what it places, or for LISTS
    the dwords themselves. `index` is the state's in its edge states, else
    None; `ctx` holds the state's printf case."""
    if base.startswith("printf-"):
        case = ctx.get("printf") or ctx.setdefault("printf", printf_case(
            rng, lay, st, None if index is None else index % PRINTF_EDGES))
        if base == "printf-format":
            return case.fmt
        if base == "printf-varargs":
            return list(case.words)
        # Room after the arguments: a malformed format reads on.
        return place(lay, st, b"".join(w.to_bytes(4, "little") for w in case.words), 0, room=0x20)
    # va-pointer: a va_list's place, pointing into arguments: the numbers a
    # format's caller pushed, small ones and others.
    args = b"".join(struct.pack("<I", rng.choice((rng.randrange(-9, 100) & 0xFFFFFFFF, rng.getrandbits(32))))
                    for _ in range(0x10))
    block = place(lay, st, args, 0)
    return place(lay, st, (block + 4 * rng.randrange(12)).to_bytes(4, "little"), 0)
