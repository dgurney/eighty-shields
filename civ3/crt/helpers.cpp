// Helpers that MSVC 6 calls on its own (docs/re/crt.md, "Compiler helpers"):
// the iterators that construct and destroy the elements of arrays of
// objects (its runtime's ehvec.cpp), the stack probe that functions with
// large frames call (chkstk.asm) and the handler of pure virtual calls
// (purevirt.c).
//
// The iterators call the elements' constructors and destructors, game code
// that runs on their stack, so they keep the original's frames
// (civ3::push), Steam's and GOG's alike: the code is the same in both, at
// other addresses.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(_amsg_exit);

namespace {

// _RT_PUREVIRT, the runtime error of a pure virtual call.
constexpr uint32_t rt_purevirt = 0x19;
// _chkstk's page: it touches the stack a page at a time.
constexpr uint32_t page = 0x1000;

// The frame each iterator opens for its __try: ebp, the exception
// registration (the try level, -1 outside the __try, the scope table,
// _except_handler3 and the previous registration) linked into fs:[0],
// `locals` bytes of locals and the saved ebx, esi and edi. Returns ebp.
//
// The __try's __finally calls __ArrayUnwind to destroy what was built when
// a constructor or destructor throws. Guest exceptions are never dispatched
// (the HLE traps in RaiseException), so that cannot happen (#47 decides what
// becomes of exception handling) and the iterators leave it out; but code
// below them links to the registration and saves the link on its stack, so
// the frame keeps it.
uint32_t enter(rc::Cpu& c, uint32_t scopetable, uint32_t locals) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, 0xFFFFFFFFu);
	civ3::push(c, scopetable);
	civ3::push(c, civ3::entries::_except_handler3);
	c.eax = rc::rd32(c.mem, c.fs_base);
	civ3::push(c, c.eax);
	rc::wr32(c.mem, c.fs_base, c.esp);
	c.esp -= locals;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	return c.ebp;
}

// The end of the __try: its __finally, a function of its own that the
// original calls (with the return address `ret`) and that does nothing once
// the loop has finished, then the registration unlinked through ecx and the
// frame left.
void leave(rc::Cpu& c, uint32_t ret) {
	civ3::push(c, ret);
	c.esp += 4;
	c.ecx = rc::rd32(c.mem, c.ebp - 0x10);
	rc::wr32(c.mem, c.fs_base, c.ecx);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	civ3::leave_frame(c);
}

// The constructor iterators: (array, element size, count, constructor,
// destructor), the destructor for __ArrayUnwind only. The constructor is a
// thiscall function; a virtual base's takes 1, which tells it to construct
// its virtual bases too. The elements are constructed from the first to the
// last, each with the address after the previous one's in esi; the count
// is signed, and none is constructed for one below 1. Returns the count of
// the elements constructed, which the original leaves in eax.
uint32_t construct(rc::Cpu& c, uint32_t scopetable, uint32_t self, bool vbase) {
	const uint32_t frame = enter(c, scopetable, 0x10);
	const uint32_t array = frame + 8, size = frame + 0xc, count = frame + 0x10, ctor = frame + 0x14;
	const uint32_t try_level = frame - 4, done = frame - 0x20, index = frame - 0x1c;
	c.eax = 0;
	rc::wr32(c.mem, done, c.eax);
	rc::wr32(c.mem, try_level, c.eax);
	rc::wr32(c.mem, index, c.eax);
	if (vbase) {
		civ3::push(c, 1);
		c.edi = civ3::pop(c);
	}
	for (;;) {
		c.eax = rc::rd32(c.mem, index);
		if (static_cast<int32_t>(c.eax) >= static_cast<int32_t>(rc::rd32(c.mem, count))) break;
		c.esi = rc::rd32(c.mem, array);
		// Its arguments are the callee's to pop, as a constructor does.
		if (vbase)
			civ3::call_thiscall(c, rc::rd32(c.mem, ctor), c.esi, {c.edi}, self + 0x42);
		else
			civ3::call_thiscall(c, rc::rd32(c.mem, ctor), c.esi, {}, self + 0x3e);
		c.esi += rc::rd32(c.mem, size);
		rc::wr32(c.mem, array, c.esi);
		rc::wr32(c.mem, index, rc::rd32(c.mem, index) + 1);
	}
	rc::wr32(c.mem, done, vbase ? c.edi : 1);
	rc::wr32(c.mem, try_level, 0xFFFFFFFFu);
	const uint32_t r = c.eax;
	leave(c, self + 0x59);
	return r;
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
// and none is destroyed for one below 1. The original keeps the address of
// the next element and the count in its argument slots, and leaves in eax
// what the last destructor returned, or the size times the count if none
// ran.
CIV3_STDCALL(eh_vector_destructor_iterator, 4) {
	constexpr uint32_t self = civ3::entries::eh_vector_destructor_iterator;
	const uint32_t frame = enter(c, civ3::globals::vector_destructor_scopetable, 0xc);
	const uint32_t array = frame + 8, size = frame + 0xc, count = frame + 0x10, dtor = frame + 0x14;
	const uint32_t try_level = frame - 4, done = frame - 0x1c;
	rc::wr32(c.mem, done, 0);
	c.esi = rc::rd32(c.mem, size);
	c.eax = c.esi * rc::rd32(c.mem, count);
	rc::wr32(c.mem, array, rc::rd32(c.mem, array) + c.eax);
	rc::wr32(c.mem, try_level, 0);
	for (;;) {
		const uint32_t n = rc::rd32(c.mem, count) - 1;
		rc::wr32(c.mem, count, n);
		if (static_cast<int32_t>(n) < 0) break;
		rc::wr32(c.mem, array, rc::rd32(c.mem, array) - c.esi);
		civ3::call_thiscall(c, rc::rd32(c.mem, dtor), rc::rd32(c.mem, array), {}, self + 0x45);
	}
	rc::wr32(c.mem, done, 1);
	rc::wr32(c.mem, try_level, 0xFFFFFFFFu);
	const uint32_t r = c.eax;
	leave(c, self + 0x57);
	return r;
}

// `eh vector constructor iterator'(array, element size, count, constructor,
// destructor).
CIV3_STDCALL(eh_vector_constructor_iterator, 5) {
	return construct(c, civ3::globals::vector_constructor_scopetable,
	                 civ3::entries::eh_vector_constructor_iterator, false);
}

// `eh vector vbase constructor iterator'(array, element size, count,
// constructor, destructor), for classes with virtual bases.
CIV3_STDCALL(eh_vector_vbase_constructor_iterator, 5) {
	return construct(c, civ3::globals::vector_vbase_constructor_scopetable,
	                 civ3::entries::eh_vector_vbase_constructor_iterator, true);
}

// _chkstk (_alloca_probe): allocates eax bytes of stack for its caller's
// frame, touching each page from the top down, and returns with esp lowered
// by that many bytes, its return address moved down to the new top. It
// keeps ecx, which it saves below its return address, and leaves the return
// address in eax. tools/recomp/stack.py follows the stack depth across its
// calls by its first bytes, which the image keeps.
CIV3_ESP(_chkstk) {
	const uint32_t ret_at = c.esp;
	civ3::push(c, c.ecx);
	uint32_t top = ret_at + 4; // the caller's esp after the return
	for (; c.eax >= page; c.eax -= page) {
		top -= page;
		touch(c, top);
	}
	top -= c.eax;
	c.eax = c.esp;
	touch(c, top);
	c.esp = top;
	c.ecx = rc::rd32(c.mem, c.eax);
	c.eax = rc::rd32(c.mem, c.eax + 4);
	civ3::push(c, c.eax);
	c.esp += 4; // its ret
}

// _purecall, which the vtables of abstract classes hold for their pure
// virtual functions: a runtime error, which ends the process. It returns
// what _amsg_exit leaves in eax, if that returns.
CIV3_CDECL(_purecall) {
	civ3::call(c, civ3__amsg_exit, {rt_purevirt}, civ3::entries::_purecall + 7);
	civ3::pop_ecx(c);
	return c.eax;
}
