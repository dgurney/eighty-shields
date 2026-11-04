from libc.stdint cimport int64_t, uint64_t

cdef extern from "writes.h" namespace "difftest":
    cdef cppclass WriteIndex:
        WriteIndex() except +
        void add(int64_t, const char*, size_t) except +
        const char* read(int64_t, size_t)
        uint64_t word32(int64_t)
