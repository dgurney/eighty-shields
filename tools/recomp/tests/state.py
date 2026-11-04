"""Sparse input bytes and the tester's generated initial states."""

from __future__ import annotations

import struct
import cython
from dataclasses import dataclass, field

if cython.compiled:
    from cython.cimports.cpython.bytearray import PyByteArray_AS_STRING
    from cython.cimports.cpython.bytes import PyBytes_AS_STRING
    from cython.cimports.cpython.bytes import PyBytes_FromStringAndSize
    from cython.cimports.cpython.unicode import PyUnicode_AsUTF8AndSize
    from cython.cimports.libc.string import memcpy, memset
    from cython.cimports.recomp.tests.wire import Wire
    from cython.cimports.recomp.tests.store import WriteList
else:
    Wire = object
    WriteList = object

M32 = 0xFFFFFFFF


@cython.locals(wire=Wire, a=cython.ulonglong, n=cython.Py_ssize_t, data=bytes, path=str,
               encoded=cython.p_const_char, length=cython.Py_ssize_t)
def write_state(f, st):
    """The existing wire records, with bounded native buffering."""
    if cython.compiled:
        wire.text(b"S", 1)
        for v in [st.seed] + st.regs + [st.eflags]:
            wire.byte(32)
            wire.hex(v & 0xFFFFFFFFFFFFFFFF)
        wire.byte(10)
        if st.x87 is not None:
            cw, sw, tag, regs = st.x87
            wire.text(b"X ", 2)
            wire.hex(cw)
            for v in (sw, tag):
                wire.byte(32)
                wire.hex(v)
            for v in regs:
                wire.byte(32)
                wire.hex(v)
            wire.byte(10)
        for a, path in st.files:
            wire.text(b"F ", 2)
            wire.hex(a)
            wire.byte(32)
            encoded = PyUnicode_AsUTF8AndSize(path, cython.address(length))
            wire.text(encoded, length)
            wire.byte(10)
        for a, size in st.zeros:
            wire.text(b"0 ", 2)
            wire.hex(a)
            wire.byte(32)
            wire.hex(size)
            wire.byte(10)
        writes = cython.declare(WriteList, st.writes)
        k = cython.declare(cython.size_t)
        for k in range(writes.core.size()):
            n = writes.core.length(k)
            wire.text(b"W ", 2)
            wire.hex(writes.core.address(k))
            wire.byte(32)
            wire.hex(n)
            wire.byte(10)
            # Forward large payloads directly. The extra buffer stays at
            # most 128 KiB even for the codec tests' very large states.
            if n > 65536:
                f.write(PyBytes_FromStringAndSize(wire.data(), wire.size()))
                wire.clear()
                if writes.core.external(k):
                    f.write(writes.owners[writes.core.owner(k)])
                else:
                    f.write(PyBytes_FromStringAndSize(writes.core.data(k), n))
            else:
                wire.text(writes.core.data(k), n)
                if wire.size() >= 65536:
                    f.write(PyBytes_FromStringAndSize(wire.data(), wire.size()))
                    wire.clear()
        if wire.size():
            f.write(PyBytes_FromStringAndSize(wire.data(), wire.size()))
        return
    _source_write_state(f, st)


def _source_write_state(f, st):
    vals = [st.seed] + st.regs + [st.eflags]
    f.write(("S " + " ".join(f"{v & 0xFFFFFFFFFFFFFFFF:x}" for v in vals) + "\n").encode())
    if st.x87 is not None:
        cw, sw, tag, regs = st.x87
        f.write((f"X {cw:x} {sw:x} {tag:x} " + " ".join(f"{v:x}" for v in regs) + "\n").encode())
    for a, p in st.files:
        f.write(f"F {a:x} {p}\n".encode())
    for a, size in st.zeros:
        f.write(f"0 {a:x} {size:x}\n".encode())
    for a, data in st.writes:
        f.write(b"W %x %x\n" % (a, len(data)))
        f.write(data)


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

    def __post_init__(self):
        if cython.compiled:
            self.writes = WriteList(self.writes)

    def read_written(self, addr: int, size: int) -> bytes:
        """The latest write containing the whole span, as generators read it.

        Writes only append during construction. Index new ones by page so a
        world's repeated lookups do not scan all its earlier objects.
        Partial later writes are deliberately not combined with that write.
        """
        if cython.compiled:
            writes = cython.declare(WriteList, self.writes)
            return writes.read(addr, size)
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

    def read_word32(self, addr: int) -> int:
        if cython.compiled:
            writes = cython.declare(WriteList, self.writes)
            return writes.read32(addr)
        return struct.unpack("<I", self.read_written(addr, 4))[0]

    def write(self, addr: int, data: bytes | Sparse):
        """Writes `data` at `addr`, of a Sparse the bytes it sets. A byte
        that no state writes is the driver's random fill: write only those
        that the state sets."""
        if cython.compiled and isinstance(data, Sparse):
            sparse = cython.declare(Sparse, data)
            flat = cython.declare(WriteList, self.writes)
            flat.sparse(addr & M32, sparse.data, sparse.set)
            return
        if isinstance(data, Sparse):
            for off, run in data.runs():
                self.write(addr + off, run)
            return
        if cython.compiled:
            writes = cython.declare(WriteList, self.writes)
            writes.append_bytes(addr & M32, bytes(data))
        else:
            self.writes.append((addr & M32, bytes(data)))

    def write32(self, addr: int, value: int):
        if cython.compiled:
            writes = cython.declare(WriteList, self.writes)
            writes.word32(addr & M32, value & M32)
        else:
            self.write(addr, (value & M32).to_bytes(4, "little"))

    def contains_write(self, addr: int) -> bool:
        if cython.compiled:
            writes = cython.declare(WriteList, self.writes)
            return writes.contains(addr)
        else:
            return any(a <= addr < a + len(d) for a, d in self.writes)

    def starts_write(self, addr: int) -> bool:
        if cython.compiled:
            writes = cython.declare(WriteList, self.writes)
            return writes.starts(addr)
        else:
            return any(a == addr for a, _ in self.writes)

    def overlaps_rows(self, first: int, stride: int, count: int, width: int) -> bool:
        if cython.compiled:
            writes = cython.declare(WriteList, self.writes)
            return writes.overlaps_rows(first, stride, count, width)
        for a, data in self.writes:
            p = max(0, (a - first - width) // stride + 1)
            if p < count and first + p * stride < a + len(data):
                return True
        return False

    def maybe_written32(self, addr: int) -> int | None:
        if cython.compiled:
            writes = cython.declare(WriteList, self.writes)
            return writes.maybe32(addr)
        try:
            return self.read_word32(addr)
        except KeyError:
            return None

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
