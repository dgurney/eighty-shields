// Helpers that MSVC 6 calls on its own (docs/re/crt.md, "Compiler helpers"):
// the iterators that construct and destroy the elements of arrays of
// objects (its runtime's ehvec.cpp) and the stack probe that functions with
// large frames call (chkstk.asm).
//
// The iterators call the elements' constructors and destructors, game code
// that runs on their stack, at the original's depths; of their frames they
// leave only what later code reads (tools/recomp/data/kept.json). The code
// is the same in both releases, at other addresses.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"

namespace {

// _chkstk's page: it touches the stack a page at a time.
constexpr uint32_t page = 0x1000;

// The exception registration of each iterator's __try, 0x14 bytes below its
// entry esp: the previous registration, _except_handler3, the scope table
// and the try level, 0 inside the __try. It stays linked into fs:[0] while
// the elements' constructors or destructors run, as code they run links its
// own registrations to it and saves the link in its frame.
//
// The __try's __finally calls __ArrayUnwind to destroy what was built when
// a constructor or destructor throws. Guest exceptions are fatal, never
// dispatched (docs/ARCHITECTURE.md, "Exceptions"), so that cannot happen and
// the iterators leave it out.
constexpr uint32_t registration = 0x14;

// Links the registration in; returns the previous one.
uint32_t link(rc::Cpu& c, uint32_t scopetable) {
	const uint32_t at = c.esp - registration;
	const uint32_t previous = rc::rd32(c.mem, c.fs_base);
	rc::wr32(c.mem, at, previous);
	rc::wr32(c.mem, at + 4, civ3::entries::_except_handler3);
	rc::wr32(c.mem, at + 8, scopetable);
	rc::wr32(c.mem, at + 0xc, 0);
	rc::wr32(c.mem, c.fs_base, at);
	return previous;
}

void unlink(rc::Cpu& c, uint32_t previous) { rc::wr32(c.mem, c.fs_base, previous); }

// The constructor iterators: (array, element size, count, constructor,
// destructor), the destructor for __ArrayUnwind only. The constructor is a
// thiscall function; a virtual base's takes 1, which tells it to construct
// its virtual bases too. The elements are constructed from the first to the
// last; the count is signed, and none is constructed for one below 1.
// Returns the count of the elements constructed.
uint32_t construct(rc::Cpu& c, uint32_t scopetable, bool vbase, uint32_t array, uint32_t size, int32_t count,
                   uint32_t ctor) {
	// Later code reads the edi the original saves.
	civ3::leave(c, -0x30, c.edi);
	const uint32_t previous = link(c, scopetable);
	// The constructors run with the original's ebp frame, the element in
	// esi and, for a virtual base's, its argument 1 in edi.
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const civ3::Holding edi(c, &rc::Cpu::edi, vbase ? 1 : c.edi);
	int32_t index = 0;
	for (uint32_t element = array; index < count; element += size, ++index) {
		const civ3::Holding esi(c, &rc::Cpu::esi, element);
		// The call pops a virtual base's argument, as a constructor does.
		c.ecx = element;
		if (vbase)
			civ3::call_indirect_at(c, 0x30, ctor, {1});
		else
			civ3::call_indirect_at(c, 0x30, ctor);
	}
	unlink(c, previous);
	return static_cast<uint32_t>(index);
}

// One page of the stack, read as _chkstk's `test` reads it: for Windows'
// guard page, which the runtime's stack, mapped in full, does not have, but
// a read outside the stack faults as the original's does.
void touch(const rc::Cpu& c, uint32_t a) {
	volatile uint32_t v = rc::rd32(c.mem, a);
	static_cast<void>(v);
}

} // namespace

// `eh vector destructor iterator'(array, element size, count, destructor):
// destroys the elements from the last to the first. The count is signed,
// and none is destroyed for one below 1. Returns what the last destructor
// returned, or the size times the count if none ran.
uint32_t civ3::crt::eh_vector_destructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count,
                                                  uint32_t dtor) {
	// Later code reads the ebx (Steam) and esi (GOG) the original saves and
	// its flag that the __try finished.
	leave(c, -0x24, c.ebx);
	leave(c, -0x28, c.esi);
	leave(c, -0x20, 1);
	const uint32_t previous = link(c, globals::vector_destructor_scopetable);
	uint32_t r = size * static_cast<uint32_t>(count);
	// The destructors run with the original's ebp frame and the size in esi.
	const Holding ebp = frame_pointer(c);
	const Holding esi(c, &rc::Cpu::esi, size);
	// The original decrements the count until it is negative: a count of
	// INT_MIN wraps to INT_MAX first.
	for (uint32_t n = static_cast<uint32_t>(count) - 1; static_cast<int32_t>(n) >= 0; --n) {
		c.ecx = array.addr + n * size;
		r = call_indirect_at(c, 0x2c, dtor);
	}
	unlink(c, previous);
	return r;
}

// `eh vector constructor iterator'(array, element size, count, constructor,
// destructor).
uint32_t civ3::crt::eh_vector_constructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count,
                                                   uint32_t ctor, uint32_t) {
	return construct(c, globals::vector_constructor_scopetable, false, array.addr, size, count, ctor);
}

CIV3_ADAPTER(eh_vector_destructor_iterator, civ3::crt::eh_vector_destructor_iterator);
CIV3_ADAPTER(eh_vector_constructor_iterator, civ3::crt::eh_vector_constructor_iterator);

// `eh vector vbase constructor iterator'(array, element size, count,
// constructor, destructor), for classes with virtual bases.
CIV3_STDCALL(eh_vector_vbase_constructor_iterator, 5) {
	return construct(c, civ3::globals::vector_vbase_constructor_scopetable, true, A(0), A(1),
	                 static_cast<int32_t>(A(2)), A(3));
}

// _chkstk (_alloca_probe): allocates eax bytes of stack for its caller's
// frame, touching each page from the top down, and returns with esp lowered
// by that many bytes, its return address moved down to the new top. It
// keeps ecx, which its callers rely on, and leaves the return address in
// eax. tools/recomp/stack.py follows the stack depth across its calls by its
// first bytes, which the image keeps.
CIV3_ESP(_chkstk) {
	const uint32_t ret = rc::rd32(c.mem, c.esp);
	// The original saves ecx below its return address, which is in the
	// caller's new frame for a size of 8 or more.
	civ3::leave(c, -4, c.ecx);
	uint32_t top = c.esp + 4; // the caller's esp after the return
	uint32_t size = c.eax;
	for (; size >= page; size -= page) {
		top -= page;
		touch(c, top);
	}
	top -= size;
	touch(c, top);
	c.eax = ret;
	c.esp = top;
}
