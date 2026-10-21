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
// CIV3_RECOMPILED declares one, and civ3::call calls it, as it calls a
// hand-written function of another file that CIV3_HAND_WRITTEN declares. So
// are the game globals it uses ([globals]) and the Win32 functions it calls
// ([imports]): civ3_names.h, which the recompiler writes for the release,
// has their addresses as civ3::globals::<name>, the IAT slots of the imports
// as civ3::imports::<name>, and the entries of the functions as
// civ3::entries::<name>. Guest function pointers (callbacks, vtables) and
// imports are called with civ3::call_indirect and its variants.
//
// The code runs in the tester's driver too (tools/recomp/tests), which has
// guest memory of its own and none of the HLE: guest memory is `c.mem`, never
// rc::mem(), and only rc/guest.h and the log (rc/log.h) are available. The
// tester writes a civ3_names.h of its own, with the addresses where it keeps
// the globals and the import table.
#pragma once

#include "civ3_names.h"
#include "rc/guest.h"
#ifdef CIV3_COVERAGE
#include "rc/coverage.h"
#endif
#include "rc/log.h"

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

// What a readable function (docs/ARCHITECTURE.md, "Levels of hand-written
// code"), which keeps no frame, leaves below esp because later code reads it
// (tools/recomp/data/kept.json): `value` at `offset` from its entry esp, which
// is c.esp in its body, as it pushes nothing (civ3::call pops what it pushes).
inline void leave(rc::Cpu& c, int32_t offset, uint32_t value) {
	rc::wr32(c.mem, c.esp + static_cast<uint32_t>(offset), value);
}

// A callee-saved register of a readable function that holds what the
// original's holds at the calls in its scope, where a callee saves it below
// the stack in bytes that later code reads (kept.json) or that the tester
// compares: those that game code saves, which the call log of the stubs and
// callbacks that stand for it notes, and the heap's kept bytes
// (`const Holding esi(c, &rc::Cpu::esi, fh);`). It gets its own value back
// at the end of the scope. Within it the function may set the register as
// the original's paths do.
class Holding {
public:
	Holding(rc::Cpu& c, uint32_t rc::Cpu::*reg, uint32_t value) : c_(c), reg_(reg), own_(c.*reg) { c.*reg = value; }
	~Holding() { c_.*reg_ = own_; }
	Holding(const Holding&) = delete;
	Holding& operator=(const Holding&) = delete;

private:
	rc::Cpu& c_;
	uint32_t rc::Cpu::*reg_;
	uint32_t own_;
};

// The frame pointer of a function that starts with `push ebp; mov ebp, esp`,
// which its callees save: it points at the saved ebp, just below the entry
// esp, while the function runs (`const Holding ebp = frame_pointer(c);`).
inline Holding frame_pointer(rc::Cpu& c) { return {c, &rc::Cpu::ebp, c.esp - 4}; }

// The exception registration of a function with objects to destroy, at `at`
// in its frame: the previous registration, the function's handler and its
// state, -1 for none. It is linked into fs:[0] while it lives, as code that
// the function calls links its own registrations to it and saves the link in
// its frame. Guest exceptions are never dispatched (docs/ARCHITECTURE.md,
// "Exceptions"), so nothing reads the state that the original updates as
// its objects are made and destroyed, but where later code reads it below
// the stack (`state`).
class Registration {
public:
	Registration(rc::Cpu& c, uint32_t at, uint32_t handler) : c_(c), at_(at), previous_(rc::rd32(c.mem, c.fs_base)) {
		rc::wr32(c.mem, at, previous_);
		rc::wr32(c.mem, at + 4, handler);
		state(0xFFFFFFFFu);
		rc::wr32(c.mem, c.fs_base, at);
	}
	~Registration() { rc::wr32(c_.mem, c_.fs_base, previous_); }
	Registration(const Registration&) = delete;
	Registration& operator=(const Registration&) = delete;

	void state(uint32_t s) const { rc::wr32(c_.mem, at_ + 8, s); }

private:
	rc::Cpu& c_;
	uint32_t at_, previous_;
};

// `rep movsd` then `rep movsb`, as the compiler inlines memcpy and the string
// copies: n bytes from src to dst, forwards and a dword at a time, so that a
// destination above an overlapping source reads what the copy wrote.
inline void copy_forward(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t n) {
	uint32_t eax = 0, count = n >> 2;
	rc::rep_movs<uint32_t>(c, c.mem, eax, count, src, dst);
	count = n & 3;
	rc::rep_movs<uint8_t>(c, c.mem, eax, count, src, dst);
}

// The original's pushes and pops, for code that keeps the original's whole
// frame: the faithful functions (docs/ARCHITECTURE.md, "Levels of
// hand-written code") and the DCL's internal ones, which are not overrides.
// Such code pushes its saved registers and arguments at the original's
// depths, its calls push the original's return addresses, and it sets the
// registers its callees see (they push them too) and leaves in ecx and edx
// what the original does. A readable function keeps no frame of its own: it
// writes the bytes it keeps with civ3::leave and calls at the original's
// depths (civ3::call_at).
inline void push(rc::Cpu& c, uint32_t v) {
	c.esp -= 4;
	rc::wr32(c.mem, c.esp, v);
}
inline uint32_t pop(rc::Cpu& c) {
	const uint32_t v = rc::rd32(c.mem, c.esp);
	c.esp += 4;
	return v;
}

// What the original's `pop ecx` after a cdecl call leaves in ecx: the top
// argument slot, as the callee left it (callees may write their arguments).
inline void pop_ecx(rc::Cpu& c) { c.ecx = rc::rd32(c.mem, c.esp - 4); }

// The frame of a function MSVC compiled without optimisation, as the game's
// random number generator is in Steam's release: `push ebp; mov ebp, esp;
// sub esp, locals; push ebx; push esi; push edi`. Returns ebp, below which
// the locals are; the callees see it in ebp, as they push it.
inline uint32_t enter_frame(rc::Cpu& c, uint32_t locals) {
	push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= locals;
	push(c, c.ebx);
	push(c, c.esi);
	push(c, c.edi);
	return c.ebp;
}
// Its epilogue, `pop edi; pop esi; pop ebx; mov esp, ebp; pop ebp`. The
// saved registers hold what the function left in them, as its callees keep
// them.
inline void leave_frame(rc::Cpu& c) {
	c.esp = c.ebp;
	c.ebp = pop(c);
}

namespace detail {

// Pushes `args` right to left and a return address, as the original's `call`
// does.
inline void push_call(rc::Cpu& c, std::initializer_list<uint32_t> args, uint32_t ret) {
	for (auto it = args.end(); it != args.begin();) {
		--it;
		push(c, *it);
	}
	push(c, ret);
}

} // namespace detail

// Calls `fn` as the original's `call` would: `args` pushed right to left,
// then the return address `ret`. Recompiled code returns to its C++ caller,
// never to that address, so it is only what the original leaves in its
// frame: the address after its call, civ3::entries::<function> plus the
// offset, or by default rc::guest_call's, for a call whose return address no
// byte that later code reads holds. Afterwards the arguments are popped,
// whether the callee popped them (stdcall) or not (cdecl), without
// rc::guest_call's check that it popped the right number. Returns eax (edx is
// c.edx); `fn` keeps ebx, esi, edi and ebp, as the original's callee does.
inline uint32_t call(rc::Cpu& c, rc::HostFn fn, std::initializer_list<uint32_t> args = {},
                     uint32_t ret = rc::return_to_host) {
	const uint32_t esp = c.esp;
	detail::push_call(c, args, ret);
	fn(c);
	c.esp = esp;
	return c.eax;
}

// Calls the guest function at `target` as the original's `call eax` or
// `call [mem]` would, through rc::call_indirect, which reaches recompiled and
// hand-written functions, the HLE's imports and, in the tester, its stubs and
// callbacks. Otherwise like civ3::call.
inline uint32_t call_indirect(rc::Cpu& c, uint32_t target, std::initializer_list<uint32_t> args = {},
                              uint32_t ret = rc::return_to_host) {
	const uint32_t esp = c.esp;
	detail::push_call(c, args, ret);
	rc::call_indirect(c, target);
	c.esp = esp;
	return c.eax;
}

// civ3::call and civ3::call_indirect from `depth` bytes below the entry esp,
// where the original's call is: a readable function keeps no frame, but
// later code reads its callees' frames where the original's calls left them
// (docs/ARCHITECTURE.md, "What a hand-written function keeps").
inline uint32_t call_at(rc::Cpu& c, uint32_t depth, rc::HostFn fn, std::initializer_list<uint32_t> args = {},
                        uint32_t ret = rc::return_to_host) {
	c.esp -= depth;
	call(c, fn, args, ret);
	c.esp += depth;
	return c.eax;
}
inline uint32_t call_indirect_at(rc::Cpu& c, uint32_t depth, uint32_t target, std::initializer_list<uint32_t> args = {},
                                 uint32_t ret = rc::return_to_host) {
	c.esp -= depth;
	call_indirect(c, target, args, ret);
	c.esp += depth;
	return c.eax;
}

// The same for a thiscall target: `self` in ecx.
inline uint32_t call_thiscall(rc::Cpu& c, uint32_t target, uint32_t self, std::initializer_list<uint32_t> args = {},
                              uint32_t ret = rc::return_to_host) {
	c.ecx = self;
	return call_indirect(c, target, args, ret);
}

// A virtual call: the thiscall method at byte offset `slot` of the vtable that
// `self` starts with.
inline uint32_t call_virtual(rc::Cpu& c, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args = {},
                             uint32_t ret = rc::return_to_host) {
	return call_thiscall(c, rc::rd32(c.mem, rc::rd32(c.mem, self) + slot), self, args, ret);
}

// Calls an import as the original's `call [import]` does, through its IAT
// slot (civ3::imports::<name>).
inline uint32_t call_import(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args = {},
                            uint32_t ret = rc::return_to_host) {
	return call_indirect(c, rc::rd32(c.mem, slot), args, ret);
}

// The same from `depth` bytes below the entry esp (civ3::call_at): the
// thiscall method `fn` of `self`, the method at byte offset `slot` of the
// vtable of `self`, and an import through its IAT slot.
inline uint32_t method_at(rc::Cpu& c, uint32_t depth, rc::HostFn fn, uint32_t self,
                          std::initializer_list<uint32_t> args = {}, uint32_t ret = rc::return_to_host) {
	c.ecx = self;
	return call_at(c, depth, fn, args, ret);
}
inline uint32_t virtual_at(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t slot,
                           std::initializer_list<uint32_t> args = {}, uint32_t ret = rc::return_to_host) {
	c.ecx = self;
	return call_indirect_at(c, depth, rc::rd32(c.mem, rc::rd32(c.mem, self) + slot), args, ret);
}
inline uint32_t import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args = {},
                          uint32_t ret = rc::return_to_host) {
	return call_indirect_at(c, depth, rc::rd32(c.mem, slot), args, ret);
}

} // namespace civ3

#define A(i) ::civ3::arg(c, (i))
#define A64(i) ::civ3::arg64(c, (i))

#define CIV3_CAT2(a, b) a##b
#define CIV3_CAT(a, b) CIV3_CAT2(a, b)

// What the definitions below start with: nothing, but the tester builds civ3/
// with weak definitions, so that the stub of a function that ends the
// process (exit, tools/recomp/tests/README.md, `overrides`) takes its place
// for the code that calls it, and the self-check's hand-written functions
// with planted bugs take the others'.
#ifndef CIV3_DEFINE
#define CIV3_DEFINE
#endif

// The tester (CIV3_TESTER) also gives each function an entry of its own,
// `civ3_tested_<name>`, through which the function's own tests reach it where
// a stub takes the place of `civ3_<name>`.
#ifdef CIV3_TESTER
#define CIV3_TESTER_ENTRY(name) \
	CIV3_DEFINE void CIV3_CAT(civ3_tested_, name)(::rc::Cpu & c) { CIV3_CAT(wrap_, name)(c); }
#else
#define CIV3_TESTER_ENTRY(name)
#endif

// The coverage build (CIV3_COVERAGE, rc/coverage.h) counts the calls of
// `civ3_<name>` in the counter of its entry in the function table.
#ifdef CIV3_COVERAGE
#define CIV3_COVERAGE_HIT(name)                                                                   \
	static uint64_t& coverage_ = ::rc::coverage::counter(CIV3_CAT(civ3_, name));                   \
	::rc::coverage::hit(coverage_);
#else
#define CIV3_COVERAGE_HIT(name)
#endif

// `civ3_<name>`, which runs the body that follows (the wrapper of a macro
// below).
#define CIV3_ENTRY(name)                                                                           \
	static void CIV3_CAT(wrap_, name)(::rc::Cpu & c);                                               \
	CIV3_DEFINE void CIV3_CAT(civ3_, name)(::rc::Cpu & c) {                                         \
		CIV3_COVERAGE_HIT(name)                                                                     \
		CIV3_CAT(wrap_, name)(c);                                                                   \
	}                                                                                               \
	CIV3_TESTER_ENTRY(name)                                                                         \
	static void CIV3_CAT(wrap_, name)(::rc::Cpu & c)

// Declares the recompiled function overrides.toml names `name`, for civ3::call.
#define CIV3_RECOMPILED(name) void CIV3_CAT(civ3_, name)(::rc::Cpu & c)
// Declares a hand-written function of another file, for civ3::call.
#define CIV3_HAND_WRITTEN(name) void CIV3_CAT(civ3_, name)(::rc::Cpu & c)

// cdecl, result in eax: the caller pops the arguments.
#define CIV3_CDECL(name)                                          \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c);         \
	CIV3_ENTRY(name) {                                            \
		const uint32_t r_ = CIV3_CAT(impl_, name)(c);             \
		c.eax = r_;                                               \
		c.esp += 4;                                               \
	}                                                             \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c)

// Pops `nargs` stack dwords (`ret 4 * nargs`), result in edx:eax: the CRT's
// 64-bit arithmetic helpers.
#define CIV3_STDCALL64(name, nargs)                               \
	static uint64_t CIV3_CAT(impl_, name)(::rc::Cpu & c);         \
	CIV3_ENTRY(name) {                                            \
		const uint64_t r_ = CIV3_CAT(impl_, name)(c);             \
		c.eax = static_cast<uint32_t>(r_);                        \
		c.edx = static_cast<uint32_t>(r_ >> 32);                  \
		c.esp += 4 + 4 * (nargs);                                 \
	}                                                             \
	static uint64_t CIV3_CAT(impl_, name)(::rc::Cpu & c)

// cdecl, result in edx:eax: the caller pops the arguments.
#define CIV3_CDECL64(name) CIV3_STDCALL64(name, 0)

// thiscall, result in eax: `this` in ecx, and the wrapper pops `nargs` stack
// dwords (`ret 4 * nargs`).
#define CIV3_THISCALL(name, nargs)                                \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c);         \
	CIV3_ENTRY(name) {                                            \
		const uint32_t r_ = CIV3_CAT(impl_, name)(c);             \
		c.eax = r_;                                               \
		c.esp += 4 + 4 * (nargs);                                 \
	}                                                             \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c)

// stdcall, result in eax: the wrapper pops `nargs` stack dwords (`ret 4 *
// nargs`).
#define CIV3_STDCALL(name, nargs)                                 \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c);         \
	CIV3_ENTRY(name) {                                            \
		const uint32_t r_ = CIV3_CAT(impl_, name)(c);             \
		c.eax = r_;                                               \
		c.esp += 4 + 4 * (nargs);                                 \
	}                                                             \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c)

// thiscall, result in ST(0): the wrapper pushes the value the body returns
// onto the x87 model's stack, which the body has rounded as the original's
// arithmetic would (rc::fprec). eax is what the body leaves in it.
#define CIV3_THISCALL_ST0(name, nargs)                            \
	static double CIV3_CAT(impl_, name)(::rc::Cpu & c);           \
	CIV3_ENTRY(name) {                                            \
		const double r_ = CIV3_CAT(impl_, name)(c);               \
		::rc::fpush(c, r_);                                       \
		c.esp += 4 + 4 * (nargs);                                 \
	}                                                             \
	static double CIV3_CAT(impl_, name)(::rc::Cpu & c)

// cdecl, result in ST(0) that the body leaves on the x87 model's stack itself,
// as the original's last load or a callee leaves it there; eax is what the
// body leaves in it. The C runtime's math functions.
#define CIV3_CDECL_X87(name)                                      \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c);             \
	CIV3_ENTRY(name) {                                            \
		CIV3_CAT(impl_, name)(c);                                 \
		c.esp += 4;                                               \
	}                                                             \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c)

// Arguments and results in registers: the body reads and sets c's registers
// itself, and the wrapper pops only the return address.
#define CIV3_REGISTERS(name)                                      \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c);             \
	CIV3_ENTRY(name) {                                            \
		CIV3_CAT(impl_, name)(c);                                 \
		c.esp += 4;                                               \
	}                                                             \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c)

// Arguments and results in registers, esp among them: the body leaves esp
// where the original's `ret` leaves it, which need not be above the return
// address the call pushed (the C runtime's _chkstk, which returns with the
// stack lowered by the size it is asked for).
#define CIV3_ESP(name)                                            \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c);             \
	CIV3_ENTRY(name) {                                            \
		CIV3_CAT(impl_, name)(c);                                 \
	}                                                             \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c)
