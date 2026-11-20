// High-level emulation (HLE) of the Win32 API surface used by the game.
//
// Each API is a host function registered under its DLL and symbol name. The
// HLE_API macro declares a stdcall implementation: the body sees `c` (the
// guest CPU at the call), reads arguments with A(i) and returns the value for
// eax; the wrapper pops the return address and arguments like the real API.
#pragma once

#include "platform/host/guest.h"

namespace hle {
using namespace platform::host;
struct ApiRegistrar {
	ApiRegistrar(const char* dll, const char* name, rc::HostFn fn) { rc::register_api(dll, name, fn); }
};

#define HLE_CAT2(a, b) a##b
#define HLE_CAT(a, b) HLE_CAT2(a, b)

#define HLE_API(dll, name, nargs) HLE_API_AS(dll, #name, name, nargs)
#define HLE_API_AS(dll, sym, ident, nargs)                                                    \
	static uint32_t HLE_CAT(impl_, ident)(::rc::Cpu & c);                                     \
	static void HLE_CAT(thunk_, ident)(::rc::Cpu & c) {                                       \
		const uint32_t r_ = HLE_CAT(impl_, ident)(c);                                         \
		c.eax = r_;                                                                           \
		c.esp += 4 + 4 * (nargs);                                                             \
	}                                                                                         \
	static const ::hle::ApiRegistrar HLE_CAT(reg_, ident)(dll, sym, HLE_CAT(thunk_, ident)); \
	static uint32_t HLE_CAT(impl_, ident)(::rc::Cpu & c)

// cdecl: the caller pops the arguments.
#define HLE_CDECL(dll, name) HLE_CDECL_AS(dll, #name, name)
#define HLE_CDECL_AS(dll, sym, ident)                                                         \
	static uint32_t HLE_CAT(impl_, ident)(::rc::Cpu & c);                                     \
	static void HLE_CAT(thunk_, ident)(::rc::Cpu & c) {                                       \
		const uint32_t r_ = HLE_CAT(impl_, ident)(c);                                         \
		c.eax = r_;                                                                           \
		c.esp += 4;                                                                           \
	}                                                                                         \
	static const ::hle::ApiRegistrar HLE_CAT(reg_, ident)(dll, sym, HLE_CAT(thunk_, ident)); \
	static uint32_t HLE_CAT(impl_, ident)(::rc::Cpu & c)

#define A(i) ::hle::arg(c, (i))

} // namespace hle
