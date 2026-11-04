from libc.stdint cimport int64_t, uint64_t

cdef extern from "memory.h" namespace "difftest":
    cdef cppclass Placements:
        Placements() except +
        void add(int64_t, int64_t) except +
        void seal() except +
        int64_t end(int64_t)
    cdef cppclass Memory:
        Memory() except +
        void write(int64_t, const char*, size_t) except +
        void seal() except +
        bint has_page(int64_t)
        bint byte_written(int64_t)
        bint read(int64_t, char*, size_t)
        uint64_t word(int64_t, unsigned)
        bint written(int64_t, int64_t)
        size_t first_run(int64_t)
        size_t stop_run(int64_t)
        int64_t run_lo(size_t)
        int64_t run_hi(size_t)
