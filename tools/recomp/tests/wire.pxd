from libc.stdint cimport uint64_t

cdef extern from "wire.h" namespace "difftest":
    cdef cppclass Wire:
        Wire() except +
        void text(const char*, size_t) except +
        void hex(uint64_t) except +
        void byte(char) except +
        size_t size()
        const char* data()
        void clear()
