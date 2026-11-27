// Names, native class tables and global definitions for this module.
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

// Declares a hand-written function of another file, for civ3::call.
#define CIV3_HAND_WRITTEN(name) CIV3_DECLARE_IN(civ3_, name)

// One of civ3/overrides.toml's vtables or vbtables, by its name
// (civ3::Vtable), and the source-table definitions checked by --check-literals (#483).
#define CIV3_VTABLE(name) (::civ3::Vtable(&::civ3::native_table<::civ3::globals::name>))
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

// A string or constant of the exe's, in source (civ3/guest/literal.h):
// `name`, of civ3/overrides.toml's [globals], a T of the value given.
// CIV3_STRING takes its type from the string, NUL included.
#define CIV3_LITERAL(name, T, ...) CIV3_LITERAL_IN(civ3, name, T, __VA_ARGS__)
#define CIV3_STRING(name, text) CIV3_LITERAL_IN(civ3, name, char[sizeof(text)], text)
