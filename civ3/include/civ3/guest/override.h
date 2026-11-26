// Hand-written functions that take the place of the original's
// (docs/ARCHITECTURE.md, "Hand-written functions").
//
// civ3/overrides.toml names each one and gives its entry; the
// recompiler then emits no body for it, and direct calls, tail jumps and
// indirect calls reach `civ3_<name>`, which one of the macros below defines.
// Like an HLE_API, the body sees `c` (the guest CPU at the call, with the
// return address at esp), reads stack arguments with A(i) and returns the
// result; the wrapper sets it and pops what the original's `ret` pops.
//
// A hand-written function of another file is called by name:
// CIV3_HAND_WRITTEN declares it, and civ3::call calls it. The game's code
// calls no recompiled function, as the build with overrides compiles none.
// The game globals the code uses ([globals]) and the Win32
// functions it calls ([imports]) have names too: civ3_names.h, which the
// recompiler writes, has their addresses as civ3::globals::<name>, the IAT
// slots of the imports as civ3::imports::<name>, and the entries of the
// functions as civ3::entries::<name>. Guest function pointers (callbacks, vtables) and
// imports are called with civ3::call_indirect and its variants.
//
// The code runs in the tester too (tools/tester), which has
// guest memory of its own and none of the HLE: guest memory is `c.mem`, never
// rc::mem(), and only rc/guest.h and the log (rc/log.h) are available. The
// tester writes a civ3_names.h of its own, with the addresses where it keeps
// the globals and the import table. What jgl.dll's hand-written code shares
// with this is civ3/include/civ3/guest/hand_written.h.
#pragma once

#ifdef _WIN32
// The UCRT defines the original's CRT globals that civ3_names.h names as
// macros for its own. Its headers are included first, so that none of them
// defines them again after this.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#undef __mb_cur_max
#undef _daylight
#undef _pctype
#undef _timezone
#endif

#include "civ3_names.h"
#include "civ3/guest/global.h"
#include "civ3/guest/hand_written.h"
#include "civ3/guest/literal.h"
#include "civ3/guest/platform.h"
#include "civ3/guest/vtable.h"

// `civ3_<name>`, which runs the body that follows (the wrapper of a macro
// below).
#define CIV3_ENTRY(name) CIV3_ENTRY_IN(civ3_, name)

// Declares a hand-written function of another file, for civ3::call.
#define CIV3_HAND_WRITTEN(name) CIV3_DECLARE_IN(civ3_, name)

// One of civ3/overrides.toml's vtables or vbtables, by its name
// (civ3::Vtable), and the source-table definitions checked by --check-literals (#483).
#define CIV3_VTABLE(name) (::civ3::detail::Backing::word<::civ3::Vtable>(::civ3::globals::name))
#define CIV3_VSLOT(fn) CIV3_VSLOT_IN(civ3_, civ3, fn)
#define CIV3_VPURE() CIV3_VPURE_IN(::civ3::entries::_purecall)
#define CIV3_VDROPPED(addr, group) CIV3_VDROPPED_IN(addr, group)
#define CIV3_VTABLE_DEF(name, ...) CIV3_VTABLE_DEF_IN(civ3, name, __VA_ARGS__)
#define CIV3_VTABLE_ALIAS(name, target) CIV3_VTABLE_ALIAS_IN(civ3, name, target)
#define CIV3_VBTABLE_DEF(name, ...) CIV3_VBTABLE_DEF_IN(civ3, name, __VA_ARGS__)
#define CIV3_VBTABLE_ALIAS(name, target) CIV3_VBTABLE_ALIAS_IN(civ3, name, target)

// A mutable global of civ3/overrides.toml's, by its name: `accessor(c)` gives
// it as a T (civ3/guest/global.h). CIV3_GLOBAL_INIT carries its non-zero
// initial image value for --check-literals (#482).
#define CIV3_GLOBAL(accessor, name, ...) CIV3_GLOBAL_IN(civ3, accessor, name, __VA_ARGS__)
#define CIV3_GLOBAL_INIT(accessor, name, T, ...) CIV3_GLOBAL_INIT_IN(civ3, accessor, name, T, __VA_ARGS__)

// The image names this member of a global object in its own right.
#define CIV3_GLOBAL_MEMBER(object, layout, field) \
	static_assert(::civ3::globals::field == ::civ3::globals::object + offsetof(layout, field))

// A string or constant of the exe's, in source (civ3/guest/literal.h):
// `name`, of civ3/overrides.toml's [globals], a T of the value given.
// CIV3_STRING takes its type from the string, NUL included.
#define CIV3_LITERAL(name, T, ...) CIV3_LITERAL_IN(civ3, name, T, __VA_ARGS__)
#define CIV3_STRING(name, text) CIV3_LITERAL_IN(civ3, name, char[sizeof(text)], text)

// cdecl, result in eax: the caller pops the arguments.
#define CIV3_CDECL(name) CIV3_CDECL_IN(civ3_, name)
// thiscall, result in eax: `this` in ecx, and the wrapper pops `nargs` stack
// dwords (`ret 4 * nargs`).
#define CIV3_THISCALL(name, nargs) CIV3_THISCALL_IN(civ3_, name, nargs)
// stdcall, result in eax: the wrapper pops `nargs` stack dwords (`ret 4 *
// nargs`).
#define CIV3_STDCALL(name, nargs) CIV3_STDCALL_IN(civ3_, name, nargs)
// Arguments and results in registers: the body reads and sets c's registers
// itself, and the wrapper pops only the return address.
#define CIV3_REGISTERS(name) CIV3_REGISTERS_IN(civ3_, name)
