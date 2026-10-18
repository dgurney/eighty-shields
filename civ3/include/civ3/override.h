// Hand-written functions that take the place of recompiled ones
// (docs/ARCHITECTURE.md, "Hand-written functions").
//
// civ3/overrides.toml names each one and gives its entry in each release; the
// recompiler then emits no body for it, and direct calls, tail jumps and
// indirect calls reach `civ3_<name>`, which one of the macros below defines.
// Like an HLE_API, the body sees `c` (the guest CPU at the call, with the
// return address at esp), reads stack arguments with A(i) and returns the
// result; the wrapper sets it and pops what the original's `ret` pops.
//
// Recompiled functions that the code calls are named in overrides.toml too
// (`recompiled = true`), so that their name does not depend on the release:
// CIV3_RECOMPILED declares one, and civ3::call calls it.
//
// The code runs in the tester's driver too (tools/recomp/tests), which has
// guest memory of its own and none of the HLE: guest memory is `c.mem`, never
// rc::mem(), and only rc/guest.h is available.
#pragma once

#include "rc/guest.h"

#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace civ3 {

inline uint32_t arg(const rc::Cpu& c, int i) { return rc::rd32(c.mem, c.esp + 4 + 4 * static_cast<uint32_t>(i)); }
// A 64-bit argument in stack slots i and i + 1.
inline uint64_t arg64(const rc::Cpu& c, int i) { return arg(c, i) | uint64_t{arg(c, i + 1)} << 32; }

// Guest memory at a guest address, and back. Guest memory is one flat block,
// so host functions such as std::strlen work on it directly.
template <class T = char> inline T* ptr(const rc::Cpu& c, uint32_t a) { return reinterpret_cast<T*>(c.mem + a); }
inline uint32_t addr(const rc::Cpu& c, const void* p) {
	return static_cast<uint32_t>(static_cast<const uint8_t*>(p) - c.mem);
}

// A divide error (#DE) in a function whose original divides with `div`: the
// recompiled `div` traps the same way. The return address says where the
// function was called from.
[[noreturn]] inline void divide_error(rc::Cpu& c, const char* fn) {
	char what[64] = "divide error in ";
	std::strncat(what, fn, sizeof what - std::strlen(what) - 1);
	rc::trap(c, rc::rd32(c.mem, c.esp), what);
}

// Calls `fn` as the original's `call` would: `args` pushed right to left,
// then rc::return_to_host. Afterwards they are popped, whether the callee
// popped them (stdcall) or not (cdecl), without rc::guest_call's check that
// it popped the right number. Returns eax; `fn` keeps ebx, esi, edi and ebp,
// as the original's callee does.
inline uint32_t call(rc::Cpu& c, rc::HostFn fn, std::initializer_list<uint32_t> args = {}) {
	const uint32_t esp = c.esp;
	for (auto it = args.end(); it != args.begin();) {
		--it;
		c.esp -= 4;
		rc::wr32(c.mem, c.esp, *it);
	}
	c.esp -= 4;
	rc::wr32(c.mem, c.esp, rc::return_to_host);
	fn(c);
	c.esp = esp;
	return c.eax;
}

} // namespace civ3

#define A(i) ::civ3::arg(c, (i))
#define A64(i) ::civ3::arg64(c, (i))

#define CIV3_CAT2(a, b) a##b
#define CIV3_CAT(a, b) CIV3_CAT2(a, b)

// Declares the recompiled function overrides.toml names `name`, for civ3::call.
#define CIV3_RECOMPILED(name) void CIV3_CAT(civ3_, name)(::rc::Cpu & c)

// cdecl, result in eax: the caller pops the arguments.
#define CIV3_CDECL(name)                                          \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c);         \
	void CIV3_CAT(civ3_, name)(::rc::Cpu & c) {                   \
		const uint32_t r_ = CIV3_CAT(impl_, name)(c);             \
		c.eax = r_;                                               \
		c.esp += 4;                                               \
	}                                                             \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c)

// Pops `nargs` stack dwords (`ret 4 * nargs`), result in edx:eax: the CRT's
// 64-bit arithmetic helpers.
#define CIV3_STDCALL64(name, nargs)                               \
	static uint64_t CIV3_CAT(impl_, name)(::rc::Cpu & c);         \
	void CIV3_CAT(civ3_, name)(::rc::Cpu & c) {                   \
		const uint64_t r_ = CIV3_CAT(impl_, name)(c);             \
		c.eax = static_cast<uint32_t>(r_);                        \
		c.edx = static_cast<uint32_t>(r_ >> 32);                  \
		c.esp += 4 + 4 * (nargs);                                 \
	}                                                             \
	static uint64_t CIV3_CAT(impl_, name)(::rc::Cpu & c)

// Arguments and results in registers: the body reads and sets c's registers
// itself, and the wrapper pops only the return address.
#define CIV3_REGISTERS(name)                                      \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c);             \
	void CIV3_CAT(civ3_, name)(::rc::Cpu & c) {                   \
		CIV3_CAT(impl_, name)(c);                                 \
		c.esp += 4;                                               \
	}                                                             \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c)
