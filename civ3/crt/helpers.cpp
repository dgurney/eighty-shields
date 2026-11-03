// Helpers that MSVC 6 calls on its own (docs/re/crt.md, "Compiler helpers"):
// the iterators that construct and destroy the elements of arrays of
// objects (its runtime's ehvec.cpp), which hand-written code calls
// (civ3/crt/runtime.h). The iterator of classes with virtual bases and the
// stack probe stay recompiled: only recompiled code calls them.
//
// The iterators call the elements' constructors and destructors, game code.
// Their __try's __finally calls __ArrayUnwind to destroy what was built when
// a constructor or destructor throws. Guest exceptions are fatal, never
// dispatched (docs/ARCHITECTURE.md, "Exceptions"), so that cannot happen and
// the iterators leave it out, with their exception registrations.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"

namespace {


} // namespace

// `eh vector destructor iterator'(array, element size, count, destructor):
// destroys the elements from the last to the first. The count is signed,
// and none is destroyed for one below 1. Returns what the last destructor
// returned, or the size times the count if none ran.
uint32_t civ3::crt::eh_vector_destructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count,
                                                  uint32_t dtor) {
	uint32_t r = size * static_cast<uint32_t>(count);
	// The original decrements the count until it is negative: a count of
	// INT_MIN wraps to INT_MAX first.
	for (uint32_t n = static_cast<uint32_t>(count) - 1; static_cast<int32_t>(n) >= 0; --n) {
		c.ecx = array.addr + n * size;
		r = civ3::call_indirect(c, dtor);
	}
	return r;
}

// `eh vector constructor iterator'(array, element size, count, constructor,
// destructor), the destructor for __ArrayUnwind only. The constructor is a
// thiscall function. The elements are constructed from the first to the
// last; the count is signed, and none is constructed for one below 1.
// Returns the count of the elements constructed.
uint32_t civ3::crt::eh_vector_constructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count,
                                                   uint32_t ctor, uint32_t) {
	int32_t index = 0;
	for (uint32_t element = array.addr; index < count; element += size, ++index) {
		c.ecx = element;
		civ3::call_indirect(c, ctor);
	}
	return static_cast<uint32_t>(index);
}

CIV3_ADAPTER(eh_vector_destructor_iterator, civ3::crt::eh_vector_destructor_iterator);
CIV3_ADAPTER(eh_vector_constructor_iterator, civ3::crt::eh_vector_constructor_iterator);
