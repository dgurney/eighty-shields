"""Flat state writes, boxed only for diagnostics and source consumers."""
from cpython.bytearray cimport PyByteArray_AS_STRING
from cpython.bytes cimport PyBytes_AS_STRING, PyBytes_FromStringAndSize

cdef class WriteList:
    def __init__(self, writes=()):
        self.owners = []
        for at, data in writes:
            self.append_bytes(at, data)

    cpdef append_bytes(self, long long at, bytes data):
        cdef size_t owner = 0
        if len(data) > 8:
            owner = len(self.owners)
            self.owners.append(data)
        self.core.add(at, PyBytes_AS_STRING(data), len(data), owner)

    cpdef sparse(self, long long at, bytearray data, bytearray mask):
        self.core.sparse(at, PyByteArray_AS_STRING(data), PyByteArray_AS_STRING(mask), len(data))

    cpdef word32(self, long long at, unsigned int value):
        self.core.word32(at, value)

    def __len__(self):
        return self.core.size()

    def __getitem__(self, key):
        cdef Py_ssize_t k, n = self.core.size()
        if isinstance(key, slice):
            return [self[i] for i in range(*key.indices(n))]
        k = key
        if k < 0:
            k += n
        if not 0 <= k < n:
            raise IndexError(key)
        return self.core.address(k), (self.owners[self.core.owner(k)] if self.core.external(k) else
                                      PyBytes_FromStringAndSize(self.core.data(k), self.core.length(k)))

    def __iter__(self):
        for k in range(self.core.size()):
            yield self[k]

    cpdef read(self, long long at, size_t n):
        cdef const char* data = self.core.read(at, n)
        if data == NULL:
            raise KeyError(f"the state writes no {n} bytes at {at:08x}")
        return PyBytes_FromStringAndSize(data, n)

    cpdef read32(self, long long at):
        cdef uint64_t value = self.core.read32(at)
        if not value:
            raise KeyError(f"the state writes no 4 bytes at {at:08x}")
        return value & 0xFFFFFFFF

    cpdef maybe32(self, long long at):
        cdef uint64_t value = self.core.read32(at)
        return (value & 0xFFFFFFFF) if value else None

    cpdef bint contains(self, long long at):
        return self.core.read(at, 1) != NULL

    cpdef bint starts(self, long long at):
        return self.core.starts(at)

    cpdef bint overlaps_rows(self, long long first, long long stride, long long count, long long width):
        return self.core.overlaps_rows(first, stride, count, width)
