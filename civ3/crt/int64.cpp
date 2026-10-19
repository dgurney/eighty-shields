// The C runtime's 64-bit arithmetic helpers (MSVC 6), which the compiler
// calls for `__int64` operations: operands on the stack, popped by the
// helper, or for shifts in edx:eax and cl; results in edx:eax.

#include "civ3/override.h"

namespace {

uint64_t magnitude(uint64_t v) { return static_cast<int64_t>(v) < 0 ? 0 - v : v; }

uint64_t regs64(const rc::Cpu& c) { return c.eax | uint64_t{c.edx} << 32; }

void set_regs64(rc::Cpu& c, uint64_t v) {
	c.eax = static_cast<uint32_t>(v);
	c.edx = static_cast<uint32_t>(v >> 32);
}

// The quotient the division helpers first estimate for a divisor with a high
// dword: both shifted right until the divisor fits a dword, then divided,
// which can be one too large. The shift leaves it below 2^32.
uint32_t estimate(uint64_t dividend, uint64_t divisor) {
	do {
		divisor >>= 1;
		dividend >>= 1;
	} while (divisor >> 32);
	return static_cast<uint32_t>(dividend / divisor);
}

// What the division helpers leave in ecx: the divisor's low dword where its
// high one is zero, else the low dword of the high one times the estimate.
uint32_t divisor_ecx(uint64_t dividend, uint64_t divisor) {
	const uint32_t hi = static_cast<uint32_t>(divisor >> 32);
	return hi ? estimate(dividend, divisor) * hi : static_cast<uint32_t>(divisor);
}

// What the shifts leave in ecx: from 32 on, they shift a dword by cl & 31,
// which they leave in cl.
uint32_t shift_ecx(uint32_t ecx) {
	const uint8_t n = static_cast<uint8_t>(ecx);
	return n >= 32 && n < 64 ? (ecx & ~0xFFu) | (n & 31) : ecx;
}

} // namespace

// The original leaves the multiplier's low dword in ecx and, when either high
// dword is not zero, ebx pushed in its frame, for hand-written callers that
// keep the registers and frames their callees leave (override.h, civ3::push).
CIV3_STDCALL64(_allmul, 4) {
	c.ecx = A(2);
	if (A(1) | A(3)) {
		civ3::push(c, c.ebx);
		civ3::pop(c);
	}
	return A64(0) * A64(2);
}

// Divides the magnitudes and negates the quotient if the signs differ, so
// INT64_MIN / -1 is INT64_MIN, without a trap. As the original, for
// hand-written callers that keep the frames and registers their callees
// leave: edi, esi and ebx pushed in its frame, the magnitudes of negative
// operands written over them (`ret 16` pops them, but they stay there), and
// ecx as _aulldiv leaves it, of the magnitudes.
CIV3_STDCALL64(_alldiv, 4) {
	const uint64_t a = A64(0), b = A64(2);
	civ3::push(c, c.edi);
	civ3::push(c, c.esi);
	civ3::push(c, c.ebx);
	c.esp += 12;
	const uint64_t ma = magnitude(a), mb = magnitude(b);
	if (ma != a) {
		rc::wr32(c.mem, c.esp + 4, static_cast<uint32_t>(ma));
		rc::wr32(c.mem, c.esp + 8, static_cast<uint32_t>(ma >> 32));
	}
	if (mb != b) {
		rc::wr32(c.mem, c.esp + 12, static_cast<uint32_t>(mb));
		rc::wr32(c.mem, c.esp + 16, static_cast<uint32_t>(mb >> 32));
	}
	if (mb == 0) civ3::divide_error(c, "_alldiv");
	c.ecx = divisor_ecx(ma, mb);
	const uint64_t q = ma / mb;
	return static_cast<int64_t>(a ^ b) < 0 ? 0 - q : q;
}

// The original's two ways, for hand-written callers that keep the registers
// and frames their callees leave (GOG's clock): ebx and esi pushed in its
// frame, and in ecx the divisor's low dword where its high one is zero,
// else the low dword of the high one times the quotient it first estimates
// (from both shifted right until the divisor fits a dword), one too large
// at most. A zero divisor traps in the first `div`.
CIV3_STDCALL64(_aulldiv, 4) {
	const uint32_t lo = A(0), hi = A(1), dlo = A(2), dhi = A(3);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esp += 8;
	if (!dhi) {
		if (!dlo) civ3::divide_error(c, "_aulldiv");
		c.ecx = dlo;
		const uint32_t q_hi = hi / dlo;
		const uint64_t rest = uint64_t{hi % dlo} << 32 | lo;
		return uint64_t{q_hi} << 32 | static_cast<uint32_t>(rest / dlo);
	}
	uint32_t q = estimate(A64(0), A64(2));
	c.ecx = q * dhi;
	const uint64_t low = uint64_t{dlo} * q;
	const uint32_t low_hi = static_cast<uint32_t>(low >> 32);
	const uint32_t product_hi = low_hi + c.ecx;
	const bool carry = product_hi < low_hi;
	const uint32_t product_lo = static_cast<uint32_t>(low);
	if (carry || product_hi > hi || (product_hi == hi && product_lo > lo)) --q;
	return q;
}

// As the original: ebx pushed in its frame, and ecx as _aulldiv leaves it.
CIV3_STDCALL64(_aullrem, 4) {
	rc::wr32(c.mem, c.esp - 4, c.ebx);
	if (A64(2) == 0) civ3::divide_error(c, "_aullrem");
	c.ecx = divisor_ecx(A64(0), A64(2));
	return A64(0) % A64(2);
}

// The count is cl; from 64 on the result is 0, where the hardware's shift
// instructions would mask the count.
CIV3_REGISTERS(_allshl) {
	const uint8_t n = static_cast<uint8_t>(c.ecx);
	set_regs64(c, n < 64 ? regs64(c) << n : 0);
	c.ecx = shift_ecx(c.ecx);
}

CIV3_REGISTERS(_aullshr) {
	const uint8_t n = static_cast<uint8_t>(c.ecx);
	set_regs64(c, n < 64 ? regs64(c) >> n : 0);
	c.ecx = shift_ecx(c.ecx);
}
