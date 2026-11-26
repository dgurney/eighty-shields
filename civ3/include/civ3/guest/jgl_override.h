// jgl.dll's hand-written functions, which take the place of the original's
// as civ3/include/civ3/guest/override.h's do of the exe's (docs/ARCHITECTURE.md,
// "Hand-written functions"). jgl/overrides.toml names each one and gives its
// entry; the recompiler then emits no body for it, and direct calls, tail
// jumps and indirect calls reach `jgl_<name>`, which one of the macros below
// defines. jgl_names.h, which the recompiler writes, has the globals,
// imports and entries that jgl/overrides.toml names, as jgl::globals::<name>,
// the IAT slots jgl::imports::<name> and jgl::entries::<name>. The calls
// into guest code and the stack's helpers are the exe's (civ3::call and the
// others, civ3/include/civ3/guest/hand_written.h).
#pragma once

#include "jgl_names.h"
#include "civ3/guest/global.h"
#include "civ3/guest/hand_written.h"
#include "civ3/guest/literal.h"
#include "civ3/guest/platform.h"
#include "civ3/guest/vtable.h"

// Declares a hand-written function of another file, for civ3::call.
#define JGL_HAND_WRITTEN(name) CIV3_DECLARE_IN(jgl_, name)

// The conventions, as civ3/include/civ3/guest/override.h's CIV3_CDECL and the
// others.
#define JGL_CDECL(name) CIV3_CDECL_IN(jgl_, name)
#define JGL_THISCALL(name, nargs) CIV3_THISCALL_IN(jgl_, name, nargs)
#define JGL_STDCALL(name, nargs) CIV3_STDCALL_IN(jgl_, name, nargs)
#define JGL_REGISTERS(name) CIV3_REGISTERS_IN(jgl_, name)

// A native function's convention and adapter (civ3/include/civ3/guest/native.h).
#define JGL_NATIVE(convention, fn, name) CIV3_NATIVE_IN(jgl_, jgl, convention, fn, name)
#define JGL_ADAPTER(name, fn) CIV3_ADAPTER_IN(jgl_, jgl, name, fn)

// One of jgl/overrides.toml's vtables, by its name (civ3::Vtable), and the
// source-table definitions checked by --check-literals (#483). jgl.dll's
// _purecall (0x1004deb0) is part of its dropped debug C runtime.
#define JGL_VTABLE(name) (::civ3::detail::Backing::word<::civ3::Vtable>(::jgl::globals::name))
#define JGL_VSLOT(fn) CIV3_VSLOT_IN(jgl_, jgl, fn)
#define JGL_VPURE() CIV3_VPURE_IN(0x1004deb0u)
#define JGL_VDROPPED(addr, group) CIV3_VDROPPED_IN(addr, group)
#define JGL_VTABLE_DEF(name, ...) CIV3_VTABLE_DEF_IN(jgl, name, __VA_ARGS__)
#define JGL_VTABLE_ALIAS(name, target) CIV3_VTABLE_ALIAS_IN(jgl, name, target)

// A mutable global, string or constant of jgl/overrides.toml's, as
// override.h's CIV3_GLOBAL, CIV3_GLOBAL_INIT, CIV3_LITERAL and CIV3_STRING.
#define JGL_GLOBAL(accessor, name, ...) CIV3_GLOBAL_IN(jgl, accessor, name, __VA_ARGS__)
#define JGL_GLOBAL_INIT(accessor, name, T, ...) CIV3_GLOBAL_INIT_IN(jgl, accessor, name, T, __VA_ARGS__)
#define JGL_LITERAL(name, T, ...) CIV3_LITERAL_IN(jgl, name, T, __VA_ARGS__)
#define JGL_STRING(name, text) CIV3_LITERAL_IN(jgl, name, char[sizeof(text)], text)
