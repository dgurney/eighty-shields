"""The tester's Python-compatible draws, using the standard MT19937 engine."""

import random
import operator
import struct
import itertools
from libc.stdint cimport uint64_t, int64_t
from libcpp.string cimport string
from libcpp.vector cimport vector
from cpython.sequence cimport PySequence_GetItem

SOURCE_RANDOM = random.Random

cdef extern from "rng.h" namespace "difftest":
    cdef cppclass Random:
        Random() except +
        void load(const string&) except +
        string state() except +
        uint64_t bits(unsigned)
        uint64_t below(uint64_t)
        int64_t range(int64_t, int64_t)
        double real()
        string bytes(size_t) except +
        string choices(const string&, size_t, size_t, size_t) except +
        string text_bytes(size_t, const string&, const vector[string]&, const vector[double]&) except +
    int64_t probe_intervals(Random&, const int64_t*, const int64_t*, size_t, int64_t, uint64_t,
                            int64_t, int64_t, size_t, int64_t, size_t)
    int64_t scan_intervals(const int64_t*, const int64_t*, size_t, int64_t, int64_t, int64_t,
                           int64_t, size_t, int64_t)

    cdef cppclass Intervals:
        Intervals() except +
        void add(int64_t, int64_t) except +
        void insert(size_t, int64_t, int64_t) except +
        int64_t probe(Random&, int64_t, uint64_t, int64_t, int64_t, size_t, int64_t, size_t)
        int64_t scan(int64_t, int64_t, int64_t, int64_t, size_t, int64_t)
        int64_t first_fit(int64_t, int64_t, int64_t, int64_t, int64_t)


def interval_scan(const int64_t[::1] starts, const int64_t[::1] ends, int64_t low, int64_t stop,
                  int64_t step, int64_t stride, size_t count, int64_t length):
    cdef int64_t found = scan_intervals(&starts[0], &ends[0], len(starts), low, stop, step, stride, count, length)
    return None if found < 0 else found


cdef class NativeRandom:
    cdef Random core
    cdef object gaussian

    def __init__(self, seed=None):
        self.seed(seed)

    def seed(self, a=None, version=2):
        reference = SOURCE_RANDOM(a)
        if version != 2:
            reference.seed(a, version)
        self.setstate(reference.getstate())

    def getstate(self):
        cdef bytes state = self.core.state()
        return 3, tuple(map(int, state.split())), self.gaussian

    def setstate(self, state):
        reference = SOURCE_RANDOM(0)
        reference.setstate(state)
        version, words, self.gaussian = reference.getstate()
        self.core.load(" ".join(map(str, words)).encode())

    cpdef double random(self):
        return self.core.real()

    def getrandbits(self, k):
        k = operator.index(k)
        if k < 0:
            raise ValueError("number of bits must be non-negative")
        if k <= 64:
            return self.core.bits(k)
        return int.from_bytes(self.core.bytes(k), "little")

    def _randbelow(self, n):
        if 0 < n <= 0xFFFFFFFFFFFFFFFF:
            return self.core.below(n)
        return SOURCE_RANDOM._randbelow(self, n)

    def randrange(self, start, stop=None, step=1):
        if isinstance(start, int) and isinstance(step, int) and step == 1:
            if stop is None:
                if 0 < start <= 0xFFFFFFFFFFFFFFFF:
                    return self.core.below(start)
            elif isinstance(stop, int) and -0x8000000000000000 <= start < stop <= 0x7FFFFFFFFFFFFFFF:
                return self.core.range(start, stop)
        return SOURCE_RANDOM.randrange(self, start, stop, step)

    def randint(self, a, b):
        return self.randrange(a, b + 1)

    def choice(self, seq):
        if not len(seq):
            raise IndexError("Cannot choose from an empty sequence")
        return PySequence_GetItem(seq, self.core.below(len(seq)))

    def choices(self, population, weights=None, *, cum_weights=None, k=1):
        return SOURCE_RANDOM.choices(self, population, weights, cum_weights=cum_weights, k=k)

    def sample(self, population, k, *, counts=None):
        return SOURCE_RANDOM.sample(self, population, k, counts=counts)

    def shuffle(self, x):
        return SOURCE_RANDOM.shuffle(self, x)

    def uniform(self, a, b):
        return a + (b - a) * self.random()

    def randbytes(self, n):
        n = operator.index(n)
        if n < 0:
            return SOURCE_RANDOM.randbytes(self, n)
        return self.core.bytes(n * 8)

    def choice_bytes(self, fmt, population, n):
        n = operator.index(n)
        if n <= 0:
            return b""
        if not len(population):
            raise IndexError("Cannot choose from an empty sequence")
        pool = b"".join(struct.pack(fmt, v) for v in population)
        return self.core.choices(pool, struct.calcsize(fmt), len(population), n)

    def text_bytes(self, n, chars, endings, weights):
        return self.core.text_bytes(operator.index(n), chars, endings, list(itertools.accumulate(weights)))

    def interval_probe(self, const int64_t[::1] starts, const int64_t[::1] ends, int64_t low, uint64_t width,
                       int64_t align, int64_t stride, size_t count, int64_t length, size_t tries):
        cdef int64_t found = probe_intervals(self.core, &starts[0], &ends[0], len(starts), low, width,
                                             align, stride, count, length, tries)
        return None if found < 0 else found

cdef class IntervalIndex:
    cdef Intervals core

    def __init__(self, starts, ends):
        cdef int64_t lo, hi
        for lo, hi in zip(starts, ends):
            self.core.add(lo, hi)

    def insert(self, size_t k, int64_t lo, int64_t hi):
        self.core.insert(k, lo, hi)

    def probe(self, NativeRandom rng, int64_t low, uint64_t width, int64_t align, int64_t stride,
              size_t count, int64_t length, size_t tries):
        cdef int64_t found = self.core.probe(rng.core, low, width, align, stride, count, length, tries)
        return None if found < 0 else found

    def scan(self, int64_t low, int64_t stop, int64_t step, int64_t stride, size_t count, int64_t length):
        cdef int64_t found = self.core.scan(low, stop, step, stride, count, length)
        return None if found < 0 else found

    def first_fit(self, int64_t base, int64_t end, int64_t lo, int64_t size, int64_t align):
        cdef int64_t found = self.core.first_fit(base, end, lo, size, align)
        return None if found < 0 else found
