// What the hand-written functions of every module stand on
// (docs/ARCHITECTURE.md, "Hand-written functions"): calls into guest code as
// the original's `call` makes them, the guest stack's helpers, and the
// macros that define `<prefix><name>`, the function that takes the place of
// the original's. Each module's header gives the macros its prefix and
// includes the names the recompiler writes for it: civ3/include/civ3/guest/override.h
// the exe's (`CIV3_CDECL`, `civ3_<name>`, civ3_names.h), and
// civ3/include/civ3/guest/jgl_override.h jgl.dll's (`JGL_CDECL`, `jgl_<name>`,
// jgl_names.h).
//
// The code runs in the tester too (tools/tester), which has guest memory of
// its own and none of the HLE: guest memory is `c.mem`, never rc::mem(), and
// only rc/guest.h and the log (rc/log.h) are available.
#pragma once

#include "civ3/guest/call_guard.h"
#include "rc/guest.h"
#ifdef CIV3_COVERAGE
#include "rc/coverage.h"
#endif
#include "rc/log.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <utility>

#ifdef CIV3_TESTER
// The bottom of the stack that the running test's esp is in, which the
// tester's shim sets (tools/tester/crates/engine/cpp/lifted.cpp).
extern "C" uint32_t civ3_tester_stack_floor;
#endif

namespace civ3 {

inline uint32_t arg(const rc::Cpu& c, int i) { return rc::rd32(c.mem, c.esp + 4 + 4 * static_cast<uint32_t>(i)); }

// Guest memory at a guest address, and back. Guest memory is one flat block,
// so host functions such as std::strlen work on it directly.
template <class T = char> inline T* ptr(const rc::Cpu& c, uint32_t a) { return reinterpret_cast<T*>(c.mem + a); }
inline uint32_t addr(const rc::Cpu& c, const void* p) {
	return static_cast<uint32_t>(static_cast<const uint8_t*>(p) - c.mem);
}

// Writes of guest memory with the host's memmove and memset, past rc/guest.h's
// accessors, told to the audits as the guest's own writes are (rc/audit.h).
// The stack audit takes a byte it never saw written for one that nothing set,
// and its poison then overwrites it (#368). A copy of guest bytes is told as
// a copy, as the recompiled memcpy's `rep movs` is, so that the heap audit's
// record of them goes with them; `src` may be guest memory or the host's.
// Hand-written code writes guest memory with the host's functions only
// through these (tools/tests/raw_writes.cmake checks it).
inline void guest_copy(uint8_t* mem, uint32_t dst, const void* src, size_t n) {
	std::memmove(mem + dst, src, n); // raw: the helper
#ifdef RC_STACK_AUDIT
	const uintptr_t from = reinterpret_cast<uintptr_t>(src) - reinterpret_cast<uintptr_t>(mem);
	if (from < (uintptr_t{1} << 32)) RC_AUDIT_COPY(dst, static_cast<uint32_t>(from), static_cast<uint32_t>(n));
	else RC_AUDIT_WRITE(dst, static_cast<uint32_t>(n));
#endif
}
inline void guest_fill(uint8_t* mem, uint32_t dst, int byte, size_t n) {
	std::memset(mem + dst, byte, n); // raw: the helper
	RC_AUDIT_WRITE(dst, static_cast<uint32_t>(n));
}
inline void guest_copy(const rc::Cpu& c, uint32_t dst, const void* src, size_t n) { guest_copy(c.mem, dst, src, n); }
inline void guest_copy(const rc::Cpu& c, uint32_t dst, uint32_t src, size_t n) { guest_copy(c.mem, dst, c.mem + src, n); }
inline void guest_fill(const rc::Cpu& c, uint32_t dst, int byte, size_t n) { guest_fill(c.mem, dst, byte, n); }
// strcpy and strcat into guest memory.
inline void guest_strcpy(const rc::Cpu& c, uint32_t dst, const char* src) {
	guest_copy(c, dst, src, std::strlen(src) + 1);
}
inline void guest_strcpy(const rc::Cpu& c, uint32_t dst, uint32_t src) { guest_strcpy(c, dst, ptr(c, src)); }
inline void guest_strcat(const rc::Cpu& c, uint32_t dst, const char* src) {
	guest_strcpy(c, dst + static_cast<uint32_t>(std::strlen(ptr(c, dst))), src);
}
inline void guest_strcat(const rc::Cpu& c, uint32_t dst, uint32_t src) { guest_strcat(c, dst, ptr(c, src)); }

// strcpy of guest strings.
inline void copy_str(const rc::Cpu& c, uint32_t dst, uint32_t src) { guest_strcpy(c, dst, src); }

// MSVC 6's _ftol: truncate a double toward zero to 64 bits (returning
// 0x8000000000000000, the x87 integer indefinite, for NaN and values outside
// [-2^63, 2^63)) and return the low 32 bits. Plain C++ casts are undefined
// for those values and diverge between x86-64 and ARM64.
inline int32_t ftol(double v) {
	const double r = std::trunc(v);
	constexpr double lo = static_cast<double>(std::numeric_limits<int64_t>::min());
	if (!(r >= lo && r < -lo)) return 0; // low 32 bits of INT64_MIN
	return static_cast<int32_t>(static_cast<int64_t>(r));
}

[[noreturn]] inline void trap_at_return(rc::Cpu& c, const char* reason) {
	rc::trap(c, rc::rd32(c.mem, c.esp), reason);
}

[[noreturn]] inline void trap_at_address(rc::Cpu& c, uint32_t instruction, const char* reason) {
	rc::trap(c, instruction, reason);
}

// For a path that leaves the original caller's return register alone in a
// function which returns a value from another path.
inline uint32_t previous_result(const rc::Cpu& c) { return c.eax; }

// A divide error (#DE) in a function whose original divides with `div`: the
// recompiled `div` traps the same way. The return address says where the
// function was called from.
[[noreturn]] inline void divide_error(rc::Cpu& c, const char* fn) {
	char what[64] = "divide error in ";
	std::strncat(what, fn, sizeof what - std::strlen(what) - 1); // raw: a host buffer
	trap_at_return(c, what);
}

// `rep movsd` then `rep movsb`, as the compiler inlines memcpy and the string
// copies: n bytes from src to dst, forwards and a dword at a time, so that a
// destination above an overlapping source reads what the copy wrote.
inline void copy_forward(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t n) {
	uint32_t eax = 0, count = n >> 2;
	rc::rep_movs<uint32_t>(c, c.mem, eax, count, src, dst);
	count = n & 3;
	rc::rep_movs<uint8_t>(c, c.mem, eax, count, src, dst);
}

// The original's pushes and pops, for code that follows it register by
// register: the DCL's internal functions, which are not overrides, and the
// calls of _chkstk, which takes its size in eax and moves esp.
inline void push(rc::Cpu& c, uint32_t v) {
	c.esp -= 4;
	rc::wr32(c.mem, c.esp, v);
}
inline uint32_t pop(rc::Cpu& c) {
	const uint32_t v = rc::rd32(c.mem, c.esp);
	c.esp += 4;
	return v;
}

namespace detail {

// The call guard: a callee may write anything below the esp it is called
// from, so every call from hand-written code fills the bytes below that esp
// with the stack poison's byte (docs/re/stack.md, "What the reads change"),
// before the call and after it. A local kept below that esp and read after
// the call, or handed to the callee, then reads the fill, whatever the
// callee of the day pushes (docs/ARCHITECTURE.md, "What a hand-written
// function keeps"). How many bytes: civ3/guest/call_guard.h.
//
// Fills the guard's bytes below `top`, down to the stack's limit: a raw
// write, which leaves the stack audit's record of the bytes as it was.
inline void scribble(const rc::Cpu& c, uint32_t top) {
	if (!scribble_width) return;
#ifdef CIV3_TESTER
	const uint32_t floor = civ3_tester_stack_floor;
#else
	uint32_t floor; // the TEB's stack limit
	std::memcpy(&floor, c.mem + c.fs_base + 8, 4);
#endif
	const uint32_t n = top - floor < scribble_width ? top - floor : scribble_width;
	std::memset(c.mem + top - n, 0xa5, n); // raw: the guard's fill, which the audit must not take for set
}

// Pushes `args` right to left and rc::guest_call's return address, as the
// original's `call` does.
inline void push_call(rc::Cpu& c, std::initializer_list<uint32_t> args) {
	for (auto it = args.end(); it != args.begin();) {
		--it;
		push(c, *it);
	}
	push(c, rc::return_to_host);
}

// Traps where the callee popped neither none of the `n` arguments (cdecl)
// nor all of them (stdcall, thiscall): it was passed another number than it
// takes, and reads one it was not given or leaves one on the stack. A host
// helper that models no `ret` (dcl.cpp's) leaves the return address, and
// what it pushed, which tells nothing: a function as the game's pops the
// return address at least.
inline void check_pops(rc::Cpu& c, uint32_t esp, size_t n) {
	const uint32_t popped = c.esp - (esp - 4 * static_cast<uint32_t>(n));
	if (static_cast<int32_t>(popped) < 0 || popped == 0 || popped == 4 * n) return;
	static thread_local char what[64];
	char* at = what;
	const auto put = [&](const char* text) {
		while (*text) *at++ = *text++;
	};
	const auto number = [&](uint32_t v) {
		char digits[10];
		int k = 0;
		do digits[k++] = static_cast<char>('0' + v % 10); while (v /= 10);
		while (k) *at++ = digits[--k];
	};
	put("a call popped ");
	number(popped);
	put(" bytes of its arguments' ");
	number(4 * static_cast<uint32_t>(n));
	*at = 0;
	rc::trap(c, rc::return_to_host, what);
}

// civ3::call_indirect without the call guard's fills.
inline void call_indirect_unguarded(rc::Cpu& c, uint32_t target, std::initializer_list<uint32_t> args) {
	const uint32_t esp = c.esp;
	push_call(c, args);
	rc::call_indirect(c, target);
	check_pops(c, esp, args.size());
	c.esp = esp;
}

} // namespace detail

// Calls `fn` as the original's `call` would: `args` pushed right to left,
// then a return address, which no callee returns to. Afterwards
// the arguments are popped, whether the callee popped them (stdcall) or not
// (cdecl); one that popped some of them was given the wrong number
// (detail::check_pops). Returns eax (edx is c.edx); `fn` keeps ebx, esi, edi
// and ebp, as the original's callee does. Everything below c.esp is the
// callee's to write (detail::scribble).
inline uint32_t call(rc::Cpu& c, rc::HostFn fn, std::initializer_list<uint32_t> args = {}) {
	const uint32_t esp = c.esp;
	detail::scribble(c, esp);
	detail::push_call(c, args);
	fn(c);
	detail::check_pops(c, esp, args.size());
	c.esp = esp;
	detail::scribble(c, esp);
	return c.eax;
}

// Calls the guest function at `target` as the original's `call eax` or
// `call [mem]` would, through rc::call_indirect, which reaches recompiled and
// hand-written functions, the HLE's imports and, in the tester, its stubs and
// callbacks. Otherwise like civ3::call.
inline uint32_t call_indirect(rc::Cpu& c, uint32_t target, std::initializer_list<uint32_t> args = {}) {
	const uint32_t esp = c.esp;
	detail::scribble(c, esp);
	detail::call_indirect_unguarded(c, target, args);
	detail::scribble(c, esp);
	return c.eax;
}

// civ3::call and civ3::call_indirect from `depth` bytes below the entry esp:
// below the locals whose addresses a function passes on, which are where the
// original's frame has them, or where later code reads the callee's frame
// (docs/ARCHITECTURE.md, "What a hand-written function keeps").
inline uint32_t call_at(rc::Cpu& c, uint32_t depth, rc::HostFn fn, std::initializer_list<uint32_t> args = {}) {
	c.esp -= depth;
	call(c, fn, args);
	c.esp += depth;
	return c.eax;
}
inline uint32_t call_indirect_at(rc::Cpu& c, uint32_t depth, uint32_t target,
                                 std::initializer_list<uint32_t> args = {}) {
	c.esp -= depth;
	call_indirect(c, target, args);
	c.esp += depth;
	return c.eax;
}

// The same for a thiscall target: `self` in ecx.
inline uint32_t call_thiscall(rc::Cpu& c, uint32_t target, uint32_t self, std::initializer_list<uint32_t> args = {}) {
	c.ecx = self;
	return call_indirect(c, target, args);
}

// The thiscall method `fn` of `self`.
inline uint32_t call_method(rc::Cpu& c, rc::HostFn fn, uint32_t self, std::initializer_list<uint32_t> args = {}) {
	c.ecx = self;
	return call(c, fn, args);
}

// A virtual call: the thiscall method at byte offset `slot` of the vtable that
// `self` starts with.
inline uint32_t call_virtual(rc::Cpu& c, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return call_thiscall(c, rc::rd32(c.mem, rc::rd32(c.mem, self) + slot), self, args);
}

// Calls an import as the original's `call [import]` does, through its IAT
// slot (civ3::imports::<name>).
inline uint32_t call_import(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return call_indirect(c, rc::rd32(c.mem, slot), args);
}

// Platform calls run on the host stack. In a differential test the platform
// may run a guest import stub, which must go below the caller's live locals.
template <auto Fn, class... Args>
decltype(auto) platform_at(rc::Cpu& c, [[maybe_unused]] uint32_t depth, Args&&... args) {
#ifdef CIV3_TESTER
	struct Restore {
		rc::Cpu& cpu;
		uint32_t esp;
		~Restore() { cpu.esp = esp; }
	} restore{c, c.esp};
	c.esp -= depth;
#endif
	return Fn(c, std::forward<Args>(args)...);
}

#ifdef CIV3_TESTER
// The same for the tester's platform layer (tools/tester/platform), which
// stands in for host code: in the game the platform's functions run nothing
// on the guest stack, so the stubs these reach are none of the hand-written
// caller's callees, and take no call guard.
inline uint32_t platform_import(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	detail::call_indirect_unguarded(c, rc::rd32(c.mem, slot), args);
	return c.eax;
}
#endif

// The same from `depth` bytes below the entry esp (civ3::call_at): the
// thiscall method `fn` of `self`, the method at byte offset `slot` of the
// vtable of `self`, and an import through its IAT slot.
inline uint32_t method_at(rc::Cpu& c, uint32_t depth, rc::HostFn fn, uint32_t self,
                          std::initializer_list<uint32_t> args = {}) {
	c.ecx = self;
	return call_at(c, depth, fn, args);
}
inline uint32_t virtual_at(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t slot,
                           std::initializer_list<uint32_t> args = {}) {
	c.ecx = self;
	return call_indirect_at(c, depth, rc::rd32(c.mem, rc::rd32(c.mem, self) + slot), args);
}
inline uint32_t import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return call_indirect_at(c, depth, rc::rd32(c.mem, slot), args);
}

// Says that the dword at `at` is left holding a pointer that may be into a
// frame that is gone once the call returns, at a place that nothing reads
// before it is written again (its caller says why): the shadow check takes
// such a pointer there for a known difference while it still holds it.
inline void frame_pointer_left([[maybe_unused]] const ::rc::Cpu& c, [[maybe_unused]] uint32_t at) {
#ifdef CIV3_SHADOW
	::rc::shadow_frame_place(c.mem, at);
#endif
}
} // namespace civ3

#define A(i) ::civ3::arg(c, (i))

#define CIV3_CAT2(a, b) a##b
#define CIV3_CAT(a, b) CIV3_CAT2(a, b)

// What the definitions below start with: nothing, but the tester builds civ3/
// with weak definitions, so that the stub of a function that ends the
// process (exit, tools/tester/README.md, `overrides`) takes its place
// for the code that calls it, and the self-check's hand-written functions
// with planted bugs take the others'.
#ifndef CIV3_DEFINE
#define CIV3_DEFINE
#endif

// The tester (CIV3_TESTER) also gives each function an entry of its own,
// `civ3_tested_<name>`, through which the function's own tests reach it where
// a stub takes the place of `civ3_<name>`.
#ifdef CIV3_TESTER
#define CIV3_TESTER_ENTRY(prefix, name) \
	CIV3_DEFINE void CIV3_CAT(CIV3_CAT(prefix, tested_), name)(::rc::Cpu & c) { CIV3_CAT(wrap_, name)(c); }
#else
#define CIV3_TESTER_ENTRY(prefix, name)
#endif

// The coverage build (CIV3_COVERAGE, rc/coverage.h) counts the calls of
// `<prefix><name>` in the counter of its entry in its module's function table.
#ifdef CIV3_COVERAGE
#define CIV3_COVERAGE_HIT(prefix, name)                                                           \
	static uint64_t& coverage_ = ::rc::coverage::counter(CIV3_CAT(prefix, name));                  \
	::rc::coverage::hit(coverage_);
#else
#define CIV3_COVERAGE_HIT(prefix, name)
#endif

// The shadow build (CIV3_SHADOW, civ3/state/shadow.cpp) runs `<prefix><name>`
// through the shadow check, which runs the original beside it where
// CIV3R_SHADOW names it.
#ifdef CIV3_SHADOW
#include "civ3/guest/shadow_run.h"
#define CIV3_SHADOW_RUN(prefix, name, c)                                                           \
	do {                                                                                           \
		static ::civ3::shadow::Site site_;                                                         \
		::civ3::shadow::run(c, site_, #name, CIV3_CAT(wrap_, name));                                \
	} while (0)
#else
#define CIV3_SHADOW_RUN(prefix, name, c) CIV3_CAT(wrap_, name)(c)
#endif

namespace civ3 {
// Says that the `size` bytes at `at` were just written where the original
// copies stack that nothing set (an empty class's allocator, a record's
// padding, a date's text past its end: docs/re/stack.md, "What the reads
// change"), with what earlier calls left there, or a value of the rewrite's
// own: the shadow check does not hold them against a run that calls at
// other depths.
inline void dead_stack_copied([[maybe_unused]] const ::rc::Cpu& c, [[maybe_unused]] uint32_t at,
                              [[maybe_unused]] uint32_t size) {
#ifdef CIV3_SHADOW
	::rc::shadow_dead_copy(c.mem, at, size);
#endif
}
} // namespace civ3

// `<prefix><name>`, which runs the body that follows (the wrapper of a macro
// below).
#define CIV3_ENTRY_IN(prefix, name)                                                                \
	static void CIV3_CAT(wrap_, name)(::rc::Cpu & c);                                               \
	CIV3_DEFINE void CIV3_CAT(prefix, name)(::rc::Cpu & c) {                                        \
		CIV3_COVERAGE_HIT(prefix, name)                                                             \
		CIV3_SHADOW_RUN(prefix, name, c);                                                           \
	}                                                                                               \
	CIV3_TESTER_ENTRY(prefix, name)                                                                 \
	static void CIV3_CAT(wrap_, name)(::rc::Cpu & c)

// Declares a function of the module by its name, recompiled or hand-written,
// for civ3::call.
#define CIV3_DECLARE_IN(prefix, name) void CIV3_CAT(prefix, name)(::rc::Cpu & c)

// cdecl, result in eax: the caller pops the arguments.
#define CIV3_CDECL_IN(prefix, name)                               \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c);         \
	CIV3_ENTRY_IN(prefix, name) {                                 \
		const uint32_t r_ = CIV3_CAT(impl_, name)(c);             \
		c.eax = r_;                                               \
		c.esp += 4;                                               \
	}                                                             \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c)

// thiscall, result in eax: `this` in ecx, and the wrapper pops `nargs` stack
// dwords (`ret 4 * nargs`).
#define CIV3_THISCALL_IN(prefix, name, nargs)                     \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c);         \
	CIV3_ENTRY_IN(prefix, name) {                                 \
		const uint32_t r_ = CIV3_CAT(impl_, name)(c);             \
		c.eax = r_;                                               \
		c.esp += 4 + 4 * (nargs);                                 \
	}                                                             \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c)

// stdcall, result in eax: the wrapper pops `nargs` stack dwords (`ret 4 *
// nargs`).
#define CIV3_STDCALL_IN(prefix, name, nargs)                      \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c);         \
	CIV3_ENTRY_IN(prefix, name) {                                 \
		const uint32_t r_ = CIV3_CAT(impl_, name)(c);             \
		c.eax = r_;                                               \
		c.esp += 4 + 4 * (nargs);                                 \
	}                                                             \
	static uint32_t CIV3_CAT(impl_, name)(::rc::Cpu & c)

// Arguments and results in registers: the body reads and sets c's registers
// itself, and the wrapper pops only the return address.
#define CIV3_REGISTERS_IN(prefix, name)                           \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c);             \
	CIV3_ENTRY_IN(prefix, name) {                                 \
		CIV3_CAT(impl_, name)(c);                                 \
		c.esp += 4;                                               \
	}                                                             \
	static void CIV3_CAT(impl_, name)(::rc::Cpu & c)
