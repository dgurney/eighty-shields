// The C++ runtime's classes that a throw uses (docs/re/crt.md, "C++
// exceptions"): `exception`, the base of the standard library's exceptions
// that the game throws, and `type_info`, which describes a thrown type.
#pragma once

#include "civ3/view.h"

namespace civ3 {

// MSVC 6's `exception`: its message, and whether the object owns a copy of
// it (on the heap), which the destructor frees. The message is null if the
// copy could not be allocated.
struct CxxExceptionLayout {
	uint32_t vtable;     // 0x0
	gaddr<char> what;    // 0x4
	int32_t owns_what;   // 0x8
};
static_assert(offsetof(CxxExceptionLayout, what) == 0x4);
static_assert(offsetof(CxxExceptionLayout, owns_what) == 0x8);
static_assert(sizeof(CxxExceptionLayout) == 0xc);

struct CxxException : View<CxxException, CxxExceptionLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(what) CIV3_FIELD(owns_what)
};

// `type_info`: the name that `type_info::name` undecorates, cached on the
// heap (null until something asks for it, which nothing in the game does),
// then the decorated name, ".?AVexception@@" or ".H" for int.
struct TypeInfoLayout {
	uint32_t vtable;          // 0x0
	gaddr<char> undecorated;  // 0x4
	char name[1];             // 0x8, as long as the name
};
static_assert(offsetof(TypeInfoLayout, undecorated) == 0x4);
static_assert(offsetof(TypeInfoLayout, name) == 0x8);

struct TypeInfo : View<TypeInfo, TypeInfoLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(undecorated)
};

} // namespace civ3
