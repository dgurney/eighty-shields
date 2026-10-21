// The C runtime's 64-bit arithmetic helpers (MSVC 6), which the compiler
// calls for `__int64` operations: operands on the stack, popped by the
// helper, or for shifts in edx:eax and cl; results in edx:eax. Later code
// reads nothing else they leave (tools/recomp/data/kept.json).

#include "civ3/override.h"

namespace {

uint64_t magnitude(uint64_t v) { return static_cast<int64_t>(v) < 0 ? 0 - v : v; }

uint64_t regs64(const rc::Cpu& c) { return c.eax | uint64_t{c.edx} << 32; }

void set_regs64(rc::Cpu& c, uint64_t v) {
	c.eax = static_cast<uint32_t>(v);
	c.edx = static_cast<uint32_t>(v >> 32);
}

} // namespace

CIV3_STDCALL64(_allmul, 4) { return A64(0) * A64(2); }

// Divides the magnitudes and negates the quotient if the signs differ, so
// INT64_MIN / -1 is INT64_MIN, without a trap. A zero divisor traps in the
// original's first `div`.
CIV3_STDCALL64(_alldiv, 4) {
	const uint64_t a = A64(0), b = A64(2);
	if (b == 0) civ3::divide_error(c, "_alldiv");
	const uint64_t q = magnitude(a) / magnitude(b);
	return static_cast<int64_t>(a ^ b) < 0 ? 0 - q : q;
}

// The original estimates the quotient from both operands shifted right until
// the divisor fits a dword and corrects it by one, which gives the exact one.
CIV3_STDCALL64(_aulldiv, 4) {
	if (A64(2) == 0) civ3::divide_error(c, "_aulldiv");
	return A64(0) / A64(2);
}

CIV3_STDCALL64(_aullrem, 4) {
	if (A64(2) == 0) civ3::divide_error(c, "_aullrem");
	return A64(0) % A64(2);
}

// The count is cl; from 64 on the result is 0, where the hardware's shift
// instructions would mask the count.
CIV3_REGISTERS(_allshl) {
	const uint8_t n = static_cast<uint8_t>(c.ecx);
	set_regs64(c, n < 64 ? regs64(c) << n : 0);
}

CIV3_REGISTERS(_aullshr) {
	const uint8_t n = static_cast<uint8_t>(c.ecx);
	set_regs64(c, n < 64 ? regs64(c) >> n : 0);
}
