from libc.stdint cimport int64_t, uint64_t, uint32_t
from recomp.tests.memory cimport Memory
from recomp.tests.memory cimport Placements
from libcpp.vector cimport vector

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
        size_t base_id
        int64_t object_size
        void add(int64_t, size_t, int64_t) except +
        size_t size()
        size_t first(int64_t)
        int64_t offset(size_t)
        size_t slot(size_t)
    cdef cppclass FieldState:
        FieldState() except +
        void mark(size_t)
        void part(int64_t, int64_t, int64_t, bint) except +
        void seal_parts() except +
        void typed_begin(size_t, int64_t) except +
        void typed_part(size_t, int64_t, int64_t, int64_t) except +
        void partial_at(int64_t, bint) except +
        bint prepare(const FieldTable&, int64_t, int64_t, const Memory&, const Placements&) except +
        int64_t object_stop()
        void kind(size_t, int64_t) except +
        void seal_kinds() except +
        bint has_kind(int64_t, size_t)
        vector[size_t] kinds_at(int64_t) except +
        size_t next(const FieldTable&, const FieldRules&, const Memory&, int64_t, int64_t, size_t, bint) except +
