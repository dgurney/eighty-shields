// Helpers that MSVC 6 calls on its own:
// the iterators that construct and destroy the elements of arrays of
// objects (its runtime's ehvec.cpp), which hand-written code calls
// (civ3/crt/runtime.h), and the pure virtual call's stub (purevirt.c),
// which the game's abstract classes' vtables hold. The stack probe is not
// hand-written: only the originals call it, and the build with overrides
// leaves it out with the rest of the runtime (tools/tester/data/areas.toml,
// crt).
//
// The iterators call the elements' constructors and destructors, game code.
// Their __try's __finally calls __ArrayUnwind to destroy what was built when
// a constructor or destructor throws. Guest exceptions are fatal, never
// dispatched (docs/ARCHITECTURE.md, "Exceptions"), so that cannot happen and
// the iterators leave it out, with their exception registrations.

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "platform/process.h"

namespace {

using ElementFunction = civ3::Code<void(civ3::gaddr<void>), civ3::Convention::thiscall>;
using VirtualBaseConstructor = civ3::Code<void(civ3::gaddr<void>, uint32_t), civ3::Convention::thiscall>;

} // namespace

// `eh vector destructor iterator'(array, element size, count, destructor):
// destroys the elements from the last to the first. The count is signed,
// and none is destroyed for one below 1.
void civ3::crt::eh_vector_destructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count,
                                              uint32_t dtor) {
	// The original decrements the count until it is negative: a count of
	// INT_MIN wraps to INT_MAX first.
	const ElementFunction destroy(dtor);
	const Bytes elements(c, array);
	for (uint32_t n = static_cast<uint32_t>(count) - 1; static_cast<int32_t>(n) >= 0; --n)
		destroy(c, (elements + n * size).ptr());
}

// `eh vector constructor iterator'(array, element size, count, constructor,
// destructor), the destructor for __ArrayUnwind only. The constructor is a
// thiscall function. The elements are constructed from the first to the
// last; the count is signed, and none is constructed for one below 1.
// Returns the count of the elements constructed.
uint32_t civ3::crt::eh_vector_constructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count,
                                                   uint32_t ctor, uint32_t) {
	const ElementFunction construct(ctor);
	Bytes element(c, array);
	int32_t index = 0;
	for (; index < count; element = element + size, ++index)
		construct(c, element.ptr());
	return static_cast<uint32_t>(index);
}

// `eh vector vbase constructor iterator'(array, element size, count,
// constructor, destructor): the same for a class with virtual bases, whose
// constructor takes 1 on the stack, the flag that it constructs the virtual
// bases too (0x0064bdea, `push edi` with edi 1).
uint32_t civ3::crt::eh_vector_vb_constructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count,
                                                      uint32_t ctor, uint32_t) {
	const VirtualBaseConstructor construct(ctor);
	Bytes element(c, array);
	int32_t index = 0;
	for (; index < count; element = element + size, ++index)
		construct(c, element.ptr(), 1);
	return static_cast<uint32_t>(index);
}

CIV3_ADAPTER(eh_vector_destructor_iterator, civ3::crt::eh_vector_destructor_iterator);
CIV3_ADAPTER(eh_vector_constructor_iterator, civ3::crt::eh_vector_constructor_iterator);
CIV3_ADAPTER(eh_vector_vb_constructor_iterator, civ3::crt::eh_vector_vb_constructor_iterator);

// _purecall (0x0064a3e7), the slot of a pure virtual function in the
// vtables of the game's abstract classes (178 slots of .rdata, from 0x006654f0
// to 0x006716dc), which a virtual call reaches only on an object under
// construction or destruction, a bug of the game's where it happens: the C
// runtime's fatal error R6025 (_amsg_exit(25), 0x0064a3e9), the platform's
// end of the process.
void pure_virtual_call_error(rc::Cpu& c) {
	constexpr uint32_t pure_virtual_call = 25;
	platform::process::runtime_error(c, pure_virtual_call, "R6025, pure virtual function call");
}

CIV3_NATIVE(cdecl, pure_virtual_call_error, _purecall);
CIV3_ADAPTER(_purecall, pure_virtual_call_error);
