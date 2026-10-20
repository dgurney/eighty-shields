// The C++ runtime's throw and the classes it uses (docs/re/crt.md, "C++
// exceptions"): `_CxxThrowException`, and the members of `exception` and
// `type_info` (MSVC 6's stdexcpt.cpp and typinfo.cpp).
//
// Guest exceptions are fatal (docs/ARCHITECTURE.md, "Exceptions"): nothing in
// the game catches what it throws, so a throw raises the exception as the
// original does and the HLE's RaiseException reports its type and stops. The
// handlers, unwinders and filters of the rest of the runtime cannot run and
// are not hand-written.
//
// The code is the same in both releases. The members run in the game's
// frames (the standard library's subscript checks construct and destroy
// exceptions), so they keep the original's frames and registers
// (override.h, civ3::push).

#include "civ3/crt/eh.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(strcpy);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(exception_destruct);
CIV3_HAND_WRITTEN(type_info_destruct);

namespace {

using civ3::CxxException;
using civ3::TypeInfo;

// _TYPEINFO_LOCK, which type_info's destructor takes around its cached name.
constexpr uint32_t typeinfo_lock = 0x1b;
// The EXCEPTION_RECORD that _CxxThrowException raises: code, flags, the
// nested record, the address, the parameter count and its three parameters
// (the magic number, the object and its ThrowInfo), at these offsets.
constexpr uint32_t record_size = 0x20, record_flags = 0x4, record_params = 0x10, record_info = 0x14;
constexpr uint32_t info_object = 0x18, info_throw_info = 0x1c;

// A copy of the string at `src`, from the heap, for the object `e`: strlen,
// then operator new of its length plus 1, the copy's address in `what`, and
// strcpy into it if the allocation did not fail. The caller has pushed `src`
// for strlen; the slot is popped into ecx, as the original's second `pop
// ecx` does. `at` is where each call returns to.
void copy_what(rc::Cpu& c, const CxxException& e, uint32_t self, uint32_t at_strlen, uint32_t at_new,
               uint32_t at_strcpy, uint32_t src_field) {
	c.eax = civ3::call(c, civ3_strlen, {}, self + at_strlen) + 1;
	c.eax = civ3::call(c, civ3_operator_new, {c.eax}, self + at_new);
	civ3::pop_ecx(c);
	e.what().set(c.eax);
	c.ecx = civ3::pop(c);
	if (c.eax) {
		civ3::call(c, civ3_strcpy, {c.eax, rc::rd32(c.mem, src_field)}, self + at_strcpy);
		civ3::pop_ecx(c);
	}
}

// A scalar deleting destructor: the destructor, then operator delete if bit
// 0 of the flags is set. Returns the object.
uint32_t scalar_delete(rc::Cpu& c, rc::HostFn destruct, uint32_t self) {
	const uint32_t obj = c.ecx;
	civ3::push(c, c.esi);
	c.esi = obj;
	civ3::call(c, destruct, {}, self + 8);
	if (rc::rd8(c.mem, c.esp + 8) & 1) {
		civ3::call(c, civ3_operator_delete, {obj}, self + 0x15);
		civ3::pop_ecx(c);
	}
	c.esi = civ3::pop(c);
	return obj;
}

} // namespace

// exception::exception(const char* const& what): a copy of the message,
// which the object owns, even when the copy could not be allocated.
CIV3_THISCALL(exception_construct, 1) {
	constexpr uint32_t self = civ3::entries::exception_construct;
	const CxxException e(c, c.ecx);
	const uint32_t what = A(0);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = what;
	c.esi = e.addr;
	e.vtable() = civ3::globals::exception_vtable;
	civ3::push(c, rc::rd32(c.mem, c.edi));
	copy_what(c, e, self, 0x15, 0x1c, 0x2d, c.edi);
	e.owns_what() = 1;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return e.addr;
}

// exception::exception(const exception& other): a copy of the message if the
// other owns its own, else the other's pointer.
CIV3_THISCALL(exception_copy, 1) {
	constexpr uint32_t self = civ3::entries::exception_copy;
	const CxxException e(c, c.ecx), other(c, A(0));
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = other.addr;
	c.esi = e.addr;
	e.vtable() = civ3::globals::exception_vtable;
	c.eax = static_cast<uint32_t>(other.owns_what().get());
	e.owns_what() = static_cast<int32_t>(c.eax);
	if (c.eax) {
		civ3::push(c, other.what().get());
		copy_what(c, e, self, 0x20, 0x27, 0x39, other.addr + offsetof(CxxException::Layout, what));
	} else {
		c.eax = other.what().get();
		e.what().set(c.eax);
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return e.addr;
}

// exception::~exception: frees the message if the object owns it. eax is
// operator delete's, or the caller's.
CIV3_THISCALL(exception_destruct, 0) {
	const CxxException e(c, c.ecx);
	const bool owns = e.owns_what() != 0;
	e.vtable() = civ3::globals::exception_vtable;
	if (owns) {
		civ3::call(c, civ3_operator_delete, {e.what().get()}, civ3::entries::exception_destruct + 0x14);
		civ3::pop_ecx(c);
	}
	return c.eax;
}

// exception's scalar deleting destructor (flags), its vtable's first slot.
CIV3_THISCALL(exception_delete, 1) {
	return scalar_delete(c, civ3_exception_destruct, civ3::entries::exception_delete);
}

// exception::what, its vtable's second slot: the message, or "Unknown
// exception" if it has none.
CIV3_THISCALL(exception_what, 0) {
	const uint32_t what = CxxException(c, c.ecx).what().get();
	return what ? what : civ3::globals::str_unknown_exception;
}

// type_info::~type_info: frees the cached undecorated name, under the lock.
// eax is _unlock's.
CIV3_THISCALL(type_info_destruct, 0) {
	constexpr uint32_t self = civ3::entries::type_info_destruct;
	const TypeInfo t(c, c.ecx);
	civ3::push(c, c.esi);
	c.esi = t.addr;
	civ3::push(c, typeinfo_lock);
	t.vtable() = civ3::globals::type_info_vtable;
	civ3::call(c, civ3__lock, {}, self + 0x10);
	c.esi = t.undecorated().get();
	c.ecx = civ3::pop(c);
	if (c.esi) {
		civ3::call(c, civ3_free, {c.esi}, self + 0x1e);
		civ3::pop_ecx(c);
	}
	civ3::call(c, civ3__unlock, {typeinfo_lock}, self + 0x26);
	civ3::pop_ecx(c);
	c.esi = civ3::pop(c);
	return c.eax;
}

// type_info's scalar deleting destructor (flags), its vtable's one slot.
CIV3_THISCALL(type_info_delete, 1) {
	return scalar_delete(c, civ3_type_info_destruct, civ3::entries::type_info_delete);
}

// _CxxThrowException(object, throw_info), which `throw` calls: raises the
// C++ exception (0xE06D7363, not continuable) with the object and its
// ThrowInfo, whose catchable types name what was thrown. RaiseException
// does not return; the code after it is the original's all the same.
CIV3_STDCALL(_CxxThrowException, 2) {
	const uint32_t object = A(0), throw_info = A(1);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= record_size;
	const uint32_t record = c.ebp - record_size;
	c.eax = object;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	// The template, copied with `rep movsd`.
	c.esi = civ3::globals::cxx_exception_record;
	c.edi = record;
	c.ecx = record_size / 4;
	rc::rep_movs<uint32_t>(c, c.mem, c.eax, c.ecx, c.esi, c.edi);
	rc::wr32(c.mem, record + info_object, object);
	c.eax = throw_info;
	rc::wr32(c.mem, record + info_throw_info, c.eax);
	c.eax = record + record_info;
	civ3::call_import(c, civ3::imports::RaiseException,
	                  {rc::rd32(c.mem, record), rc::rd32(c.mem, record + record_flags),
	                   rc::rd32(c.mem, record + record_params), c.eax},
	                  civ3::entries::_CxxThrowException + 0x34);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}
