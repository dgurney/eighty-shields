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
// exceptions); later code reads nothing of their own frames, but they call
// at the original's depths, where their callees' frames are read.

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
constexpr uint32_t record_flags = 0x4, record_params = 0x10, record_info = 0x14;

// A copy of the string that `src` points to, from the heap, for the object
// `e`: strlen, then operator new of its length plus 1, the copy's address in
// `what`, and strcpy into it if the allocation did not fail. Both callers
// call from below their two saved registers, which hold the object in esi
// and `other` in edi, where the heap saves them.
void copy_what(rc::Cpu& c, const CxxException& e, uint32_t src, uint32_t other) {
	const civ3::Holding esi(c, &rc::Cpu::esi, e.addr), edi(c, &rc::Cpu::edi, other);
	const uint32_t size = civ3::call_at(c, 8, civ3_strlen, {rc::rd32(c.mem, src)}) + 1;
	// The original allocates with strlen's argument still pushed.
	const uint32_t copy = civ3::call_at(c, 12, civ3_operator_new, {size});
	e.what().set(copy);
	if (copy) civ3::call_at(c, 8, civ3_strcpy, {copy, rc::rd32(c.mem, src)});
}

// A scalar deleting destructor: the destructor, then operator delete if bit
// 0 of the flags is set. Returns the object, which the original holds in
// esi, where the heap saves it.
uint32_t scalar_delete(rc::Cpu& c, rc::HostFn destruct) {
	const uint32_t obj = c.ecx;
	const civ3::Holding esi(c, &rc::Cpu::esi, obj);
	civ3::call_at(c, 4, destruct);
	if (A(0) & 1) civ3::call_at(c, 4, civ3_operator_delete, {obj});
	return obj;
}

} // namespace

// exception::exception(const char* const& what): a copy of the message,
// which the object owns, even when the copy could not be allocated.
CIV3_THISCALL(exception_construct, 1) {
	const CxxException e(c, c.ecx);
	e.vtable() = civ3::globals::exception_vtable;
	copy_what(c, e, A(0), A(0));
	e.owns_what() = 1;
	return e.addr;
}

// exception::exception(const exception& other): a copy of the message if the
// other owns its own, else the other's pointer.
CIV3_THISCALL(exception_copy, 1) {
	const CxxException e(c, c.ecx), other(c, A(0));
	e.vtable() = civ3::globals::exception_vtable;
	const int32_t owns = other.owns_what();
	e.owns_what() = owns;
	if (owns)
		copy_what(c, e, other.addr + offsetof(CxxException::Layout, what), other.addr);
	else
		e.what().set(other.what().get());
	return e.addr;
}

// exception::~exception: frees the message if the object owns it. eax is
// operator delete's, or the caller's.
CIV3_THISCALL(exception_destruct, 0) {
	const CxxException e(c, c.ecx);
	const bool owns = e.owns_what() != 0;
	e.vtable() = civ3::globals::exception_vtable;
	if (owns) civ3::call(c, civ3_operator_delete, {e.what().get()});
	return c.eax;
}

// exception's scalar deleting destructor (flags), its vtable's first slot.
CIV3_THISCALL(exception_delete, 1) { return scalar_delete(c, civ3_exception_destruct); }

// exception::what, its vtable's second slot: the message, or "Unknown
// exception" if it has none.
CIV3_THISCALL(exception_what, 0) {
	const uint32_t what = CxxException(c, c.ecx).what().get();
	return what ? what : civ3::globals::str_unknown_exception;
}

// type_info::~type_info: frees the cached undecorated name, under the lock.
// eax is _unlock's.
// The original holds the object in esi, then the name, where the heap saves
// it.
CIV3_THISCALL(type_info_destruct, 0) {
	const TypeInfo t(c, c.ecx);
	t.vtable() = civ3::globals::type_info_vtable;
	const civ3::Holding esi(c, &rc::Cpu::esi, t.addr);
	civ3::call_at(c, 4, civ3__lock, {typeinfo_lock});
	const uint32_t name = t.undecorated().get();
	c.esi = name;
	if (name) civ3::call_at(c, 4, civ3_free, {name});
	return civ3::call_at(c, 4, civ3__unlock, {typeinfo_lock});
}

// type_info's scalar deleting destructor (flags), its vtable's one slot.
CIV3_THISCALL(type_info_delete, 1) { return scalar_delete(c, civ3_type_info_destruct); }

// _CxxThrowException(object, throw_info), which `throw` calls: raises the
// C++ exception (0xE06D7363, not continuable) with the object and its
// ThrowInfo, whose catchable types name what was thrown. RaiseException
// does not return.
CIV3_STDCALL(_CxxThrowException, 2) {
	constexpr uint32_t record = civ3::globals::cxx_exception_record;
	// The parameters are where the original's copy of the record has them
	// in its frame, as RaiseException is given their address; the original
	// calls from below the record and two saved registers.
	const uint32_t params = c.esp - 0x24 + record_info;
	rc::wr32(c.mem, params, rc::rd32(c.mem, record + record_info));
	rc::wr32(c.mem, params + 4, A(0));
	rc::wr32(c.mem, params + 8, A(1));
	return civ3::call_indirect_at(c, 0x2c, rc::rd32(c.mem, civ3::imports::RaiseException),
	                              {rc::rd32(c.mem, record), rc::rd32(c.mem, record + record_flags),
	                               rc::rd32(c.mem, record + record_params), params});
}
