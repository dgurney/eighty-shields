from libc.stdint cimport int64_t, uint64_t, uint32_t
from recomp.tests.memory cimport Memory

cdef extern from "store.h" namespace "difftest":
    cdef cppclass WriteStore:
        WriteStore() except +
        void add(int64_t, const char*, size_t, size_t) except +
        void sparse(int64_t, const char*, const char*, size_t) except +
        void word32(int64_t, uint32_t) except +
        size_t size()
        int64_t address(size_t)
        size_t length(size_t)
        size_t owner(size_t)
        bint external(size_t)
        const char* data(size_t)
        const char* read(int64_t, size_t) except +
        uint64_t read32(int64_t) except +
        bint starts(int64_t)
        bint overlaps_rows(int64_t, int64_t, int64_t, int64_t)
        void copy_to(Memory&, size_t) except +

cdef class WriteList:
    cdef WriteStore core
    cdef list owners
    cpdef append_bytes(self, long long at, bytes data)
    cpdef sparse(self, long long at, bytearray data, bytearray mask)
    cpdef word32(self, long long at, unsigned int value)
    cpdef read(self, long long at, size_t n)
    cpdef read32(self, long long at)
    cpdef maybe32(self, long long at)
    cpdef bint contains(self, long long at)
    cpdef bint starts(self, long long at)
    cpdef bint overlaps_rows(self, long long first, long long stride, long long count, long long width)
