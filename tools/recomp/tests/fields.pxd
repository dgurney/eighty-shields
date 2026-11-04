from libc.stdint cimport int64_t, uint64_t, uint32_t
from recomp.tests.memory cimport Memory

cdef extern from "fields.h" namespace "difftest":
    cdef cppclass FieldRule:
        FieldRule() except +
        uint32_t flags, mask
        unsigned size
        int64_t lo, hi, limit_lo, limit_hi, scenario_lo, scenario_hi
    cdef cppclass FieldRules:
        FieldRules() except +
        void region(uint64_t, uint64_t) except +
        size_t add(const FieldRule&) except +
        size_t size()
    cdef cppclass FieldTable:
        FieldTable() except +
        void add(int64_t, size_t) except +
        size_t size()
        size_t first(int64_t)
        int64_t offset(size_t)
        size_t slot(size_t)
    cdef cppclass FieldState:
        FieldState() except +
        void mark(size_t)
        size_t next(const FieldTable&, const FieldRules&, const Memory&, int64_t, int64_t, size_t, bint) except +
