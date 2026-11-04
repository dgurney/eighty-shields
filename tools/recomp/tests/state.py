"""Sparse input bytes and the tester's generated initial states."""

from __future__ import annotations

import struct
import cython
from dataclasses import dataclass, field

if cython.compiled:
    from cython.cimports.cpython.bytearray import PyByteArray_AS_STRING
    from cython.cimports.cpython.bytes import PyBytes_AS_STRING
    from cython.cimports.libc.string import memcpy, memset

M32 = 0xFFFFFFFF


def choice_bytes(rng, fmt: str, population, count: int) -> bytes:
    """Pack repeated choices from an already valid numeric population.

    Rejection draws and their order stay Python's; the native path packs
    the constant choices once instead of allocating a scalar per draw.
    """
    native = getattr(rng, "choice_bytes", None)
    if native is not None:
        return native(fmt, population, count)
    return b"".join(struct.pack(fmt, rng.choice(population)) for _ in range(count))


@cython.cclass
class Sparse:
    """An object of `size` bytes of which a state sets some: State.write
    writes only those, and the driver fills the others with random words,
    as it does every byte that a state does not write (driver.cpp:
    fill_regions). It reads as a bytearray, but a byte it does not set has
    no value here: reading one is an error, so that a state maker cannot
    take a decision from a byte that the driver gives another value."""

    data = cython.declare(bytearray, visibility="public")
    set = cython.declare(bytearray, visibility="public")

    def __init__(self, size: int):
        self.data = bytearray(size)
        self.set = bytearray(size)

    def __len__(self) -> int:
        return len(self.data)

    def _span(self, key) -> tuple[int, int]:
        if isinstance(key, slice):
            lo, hi, step = key.indices(len(self.data))
            if step != 1:
                raise ValueError("a Sparse takes only contiguous slices")
            return lo, max(lo, hi)
        k = key + len(self.data) if key < 0 else key
        if not 0 <= k < len(self.data):
            raise IndexError(key)
        return k, k + 1

    def __setitem__(self, key, value):
        lo, hi = self._span(key)
        if isinstance(key, slice):
            value = bytes(value)
            if len(value) != hi - lo:
                raise ValueError("a Sparse does not change size")
            self.data[lo:hi] = value
        else:
            self.data[lo] = value
        self.set[lo:hi] = b"\1" * (hi - lo)

    def __getitem__(self, key):
        lo, hi = self._span(key)
        if self.set.find(0, lo, hi) >= 0:
            raise KeyError(f"bytes {lo:#x}..{hi:#x} of a Sparse are not all set: the driver fills them")
        return self.data[key]

    def pack_into(self, fmt: str, offset: int, *values):
        """struct.pack_into into this object."""
        data = cython.declare(bytes, struct.pack(fmt, *values))
        n = cython.declare(cython.Py_ssize_t, len(data))
        at = cython.declare(cython.Py_ssize_t)
        if cython.compiled and 0 <= offset <= len(self.data) - n:
            at = offset
            memcpy(PyByteArray_AS_STRING(self.data) + at, PyBytes_AS_STRING(data), n)
            memset(PyByteArray_AS_STRING(self.set) + at, 1, n)
            return
        self[offset:offset + len(data)] = data

    def unpack_from(self, fmt: str, offset: int = 0) -> tuple:
        return struct.unpack(fmt, self[offset:offset + struct.calcsize(fmt)])

    @cython.locals(at=cython.Py_ssize_t, n=cython.Py_ssize_t, lo=cython.Py_ssize_t, hi=cython.Py_ssize_t)
    def runs(self) -> list[tuple[int, bytes]]:
        """The set bytes: (offset, bytes) of each run of them."""
        out, at, n = [], 0, len(self.set)
        while at < n:
            lo = self.set.find(1, at)
            if lo < 0:
                break
            hi = self.set.find(0, lo)
            hi = n if hi < 0 else hi
            out.append((lo, bytes(self.data[lo:hi])))
            at = hi
        return out


@dataclass
class State:
    seed: int
    regs: list[int]
    eflags: int
    writes: list[tuple[int, bytes]] = field(default_factory=list)
    x87: tuple | None = None  # (cw, sw, tag, [8 x double bits]) in physical order
    files: list[tuple[int, str]] = field(default_factory=list)  # (address, path): written before `writes`
    zeros: list[tuple[int, int]] = field(default_factory=list)  # (address, size): after `files`, before `writes`
    # The values that ranges.reached marks as edge cases the game reaches,
    # and what ranges.check found outside the real games' values.
    reached: list[tuple[int | str, int, str]] = field(default_factory=list)
    ranges: list[tuple[str, str, bool]] = field(default_factory=list)
    # The parts of records of which the code reads those alone, placed apart
    # (unit_queries.place_strided), (lo, hi) or (lo, hi, the record's start):
    # the range check takes a record that has any as those parts, the bytes
    # between them other objects'.
    parts: list[tuple[int, ...]] = field(default_factory=list)
    # A partial record's nominal base can coincide with another's. Where
    # known, keep its kind too so the range walk cannot merge their fields.
    typed_parts: dict[tuple[str, int], list[tuple[int, int]]] = field(default_factory=dict)

    def read_written(self, addr: int, size: int) -> bytes:
        """The latest write containing the whole span, as generators read it.

        Writes only append during construction. Index new ones by page so a
        world's repeated lookups do not scan all its earlier objects.
        Partial later writes are deliberately not combined with that write.
        """
        if not hasattr(self, "_write_pages"):
            self._write_pages = {}
            self._indexed_writes = 0
        for k in range(self._indexed_writes, len(self.writes)):
            at, data = self.writes[k]
            for page in range(at >> 12, ((at + len(data) - 1) >> 12) + 1):
                self._write_pages.setdefault(page, []).append(self.writes[k])
        self._indexed_writes = len(self.writes)
        candidates = self._write_pages.get(addr >> 12, ()) if size else self.writes
        for at, data in reversed(candidates):
            if at <= addr and addr + size <= at + len(data):
                return data[addr - at:addr - at + size]
        raise KeyError(f"the state writes no {size} bytes at {addr:08x}")

    def write(self, addr: int, data: bytes | Sparse):
        """Writes `data` at `addr`, of a Sparse the bytes it sets. A byte
        that no state writes is the driver's random fill: write only those
        that the state sets."""
        if isinstance(data, Sparse):
            for off, run in data.runs():
                self.writes.append(((addr + off) & M32, run))
            return
        self.writes.append((addr & M32, bytes(data)))

    def write_file(self, addr: int, path: str):
        """The bytes of the file at `path`, which the driver reads, at `addr`:
        for data too large to pass in the spec."""
        if any(c.isspace() for c in path):
            raise ValueError(f"the driver cannot read a path with white space: {path!r}")
        self.files.append((addr & M32, path))

    def write_zeros(self, addr: int, size: int):
        """`size` zero bytes at `addr`, before the writes: for a large
        buffer that the game's memory holds cleared."""
        self.zeros.append((addr & M32, size))
