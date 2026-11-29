// Names, native class tables and global definitions for jgl.dll.
#pragma once

#include "civ3/guest/global.h"
#include "civ3/guest/hand_written.h"
#include "civ3/guest/literal.h"
#include "civ3/guest/platform.h"
#include "civ3/guest/vtable.h"
#include "jgl/symbols.h"

// One of jgl.dll's vtables, by name (civ3::Vtable). jgl.dll's _purecall
// (0x1004deb0) is part of its dropped debug C runtime.
#define JGL_VTABLE(name) (::civ3::Vtable(&::civ3::native_table<::jgl::globals::name>))
#define JGL_VSLOT(fn) CIV3_VSLOT_IN(fn)
#define JGL_VPURE() CIV3_VPURE_IN(0x1004deb0u)
#define JGL_VDROPPED(addr, group) CIV3_VDROPPED_IN(addr, group)
#define JGL_VTABLE_DEF(name, ...) CIV3_VTABLE_DEF_IN(jgl, name, __VA_ARGS__)
#define JGL_VTABLE_ALIAS(name, target) CIV3_VTABLE_ALIAS_IN(jgl, name, target)

// A mutable global, string or constant of jgl.dll.
#define JGL_GLOBAL(accessor, name, ...) CIV3_GLOBAL_IN(jgl, accessor, name, __VA_ARGS__)
#define JGL_GLOBAL_INIT(accessor, name, T, ...) CIV3_GLOBAL_INIT_IN(jgl, accessor, name, T, __VA_ARGS__)
#define JGL_SHARED(accessor, owner, name, ...) CIV3_SHARED_IN(jgl, accessor, owner, name, __VA_ARGS__)
#define JGL_SHARED_INIT(accessor, owner, name, T, ...) CIV3_SHARED_INIT_IN(jgl, accessor, owner, name, T, __VA_ARGS__)
#define JGL_LITERAL(name, T, ...) CIV3_LITERAL_IN(jgl, name, T, __VA_ARGS__)
#define JGL_STRING(name, text) CIV3_LITERAL_IN(jgl, name, char[sizeof(text)], text)
