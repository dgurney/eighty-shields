#!/usr/bin/env python3
"""Writes tests/pyrandom.txt from the real interpreter:
tools/.venv/bin/python crates/gen/tests/pyrandom_fixture.py > crates/gen/tests/pyrandom.txt

A line is an operation with its arguments and what it gave: S seeds, the rest
continue the stream of the last S, integers in decimal, floats as their bits."""

import itertools
import random
import struct


def fbits(v):
    return struct.unpack("<Q", struct.pack("<d", v))[0]


def show(*parts):
    print(" ".join(str(p) for p in parts))


# The driver of the choices: its own stream, so that the fixture's operations
# do not depend on what they draw.
script = random.Random(20261108)


def ops(r, count):
    for _ in range(count):
        op = script.randrange(13)
        if op == 0:
            show("random", fbits(r.random()))
        elif op == 1:
            k = script.choice((0, 1, 2, 7, 8, 16, 31, 32, 33, 40, 63, 64, 65, 100, 128))
            show("bits", k, r.getrandbits(k))
        elif op == 2:
            n = script.choice((0, 1, 2, 3, 4, 5, 7, 8, 9, 16, 33))
            show("bytes", n, r.randbytes(n).hex() or "-")
        elif op == 3:
            n = script.choice((1, 2, 3, 4, 5, 8, 100, 256, 1 << 31, 1 << 32, (1 << 32) + 1, 1 << 62, 1 << 63, 1 << 64))
            show("below", n, r.randrange(n))
        elif op == 4:
            a = script.choice((-(1 << 63), -(1 << 31), -1000, -20, -1, 0, 1, 5))
            w = script.choice((1, 2, 3, 41, 2001, 1 << 32, 1 << 53, 1 << 63, 1 << 64))
            w = min(w, (1 << 63) - 1 - a)
            show("range", a, a + w, r.randrange(a, a + w))
        elif op == 5:
            a = script.choice((0, 0x400, -0x200, 100, -100))
            b = a + script.choice((1, 3, 4, 0x200, 0x3C00, 0x10000))
            s = script.choice((1, 2, 3, 4, 8, -1, -4))
            if s < 0:
                a, b = b, a
            show("step", a, b, s, r.randrange(a, b, s))
        elif op == 6:
            a = script.choice((-(1 << 63), -(1 << 31), -1000, -100, -20, -8, 0, 1))
            b = a + script.choice((0, 1, 8, 40, 200, 2000, (1 << 32) - 1))
            if a == -(1 << 63):
                b = (1 << 63) - 1
            show("randint", a, b, r.randint(a, b))
        elif op == 7:
            n = script.choice((1, 2, 3, 5, 8, 16, 32, 64, 1000))
            show("choice", n, r.choice(range(n)))
        elif op == 8:
            n, k = script.choice((1, 2, 7, 13, 1000)), script.choice((0, 1, 2, 5, 20))
            show("choices", n, k, *r.choices(range(n), k=k))
        elif op == 9:
            weights = [script.choice((0, 1, 2, 3, 0.5, 2.5, 10)) for _ in range(script.randint(1, 7))] + [1]
            k = script.choice((1, 2, 5, 20))
            show("weighted", len(weights), *weights, k, *r.choices(range(len(weights)), weights, k=k))
        elif op == 10:
            n = script.choice((1, 3, 7, 8, 21, 22, 100, 150000, 1 << 20))
            k = script.choice((0, 1, 2, 3, 5, 6, 7, 30, 4000) if n > 4000 else range(min(n, 8) + 1))
            k = min(k, n)
            show("sample", n, k, *r.sample(range(n), k))
        elif op == 11:
            n = script.choice((0, 1, 2, 3, 8, 32))
            x = list(range(n))
            r.shuffle(x)
            show("shuffle", n, *x)
        else:
            a, b = script.choice(((-1e4, 1e4), (-7, 7), (-1e6, 1e6), (-1, 1), (-0.29, 0.29), (-60, 60)))
            show("uniform", fbits(float(a)), fbits(float(b)), fbits(r.uniform(a, b)))


seeds = ["", "a", "1:edge:shift shl r/m8, imm:shl al, 0 | setcc", "x" * 1000, "é中", "1:x87:fld m32 | "]
for s in seeds:
    show("S", "s", s.encode().hex() or "-")
    ops(random.Random(s), 300)
for s in (0, 1, -1, 2, 1 << 31, 1 << 32, (1 << 32) + 7, (1 << 64) + 3, -(1 << 70), 20261108):
    show("S", "i", s)
    ops(random.Random(s), 300)
# Past a refill, more than once.
show("S", "i", 7)
r = random.Random(7)
for k in range(2000):
    show("bits", 32, r.getrandbits(32))
