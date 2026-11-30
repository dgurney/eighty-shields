// Names, native class tables and global definitions for Civ3Conquests.exe.
#pragma once

#include "civ3/globals.h"
#include "civ3/x86.h"
#include "civ3/literals.h"
#include "civ3/host_pointers.h"
#include "civ3/symbols.h"
#include "civ3/vtable_traps.h"

// One of the exe's vtables, by name (civ3::Vtable).
#define CIV3_VTABLE(name) (::civ3::Vtable(&::civ3::native_table<::civ3::globals::name>))

// Mutable globals, strings, and constants of Civ3Conquests.exe.
#define CIV3_GLOBAL(accessor, name, ...) CIV3_GLOBAL_IN(civ3, accessor, name, __VA_ARGS__)
#define CIV3_GLOBAL_INIT(accessor, name, T, ...) CIV3_GLOBAL_INIT_IN(civ3, accessor, name, T, __VA_ARGS__)
#define CIV3_SHARED(accessor, owner, name, ...) CIV3_SHARED_IN(civ3, accessor, owner, name, __VA_ARGS__)
#define CIV3_SHARED_INIT(accessor, owner, name, T, ...) CIV3_SHARED_INIT_IN(civ3, accessor, owner, name, T, __VA_ARGS__)
#define CIV3_LITERAL(name, T, ...) CIV3_LITERAL_IN(civ3, name, T, __VA_ARGS__)
#define CIV3_STRING(name, text) CIV3_LITERAL_IN(civ3, name, char[sizeof(text)], text)
