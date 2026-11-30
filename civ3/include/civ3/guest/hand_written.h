// Calls shared by the game and JGL native class tables.
#pragma once

#include "platform/log.h"
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <unordered_map>
#include <utility>

namespace civ3 {

// Flat class tables can contain overrides with different C++ receiver types.
// Each slot invokes its definition with its declared parameter types.
using NativeSlot = uintptr_t(std::span<const uintptr_t>);

// The value hash identifies a callback by its original source entry, even
// when two processes load their native functions at different addresses.
inline auto& function_identities() {
	static std::unordered_map<const void*, uint32_t> ids;
	return ids;
}
template <class R, class... A> uint32_t function_identity(R (*f)(A...)) {
	return function_identities().at(reinterpret_cast<const void*>(f));
}

// MSVC 6 _ftol: truncate double toward zero to 64 bits and return low 32 bits
// (0 for NaN or out-of-range, matching x87 integer indefinite across x86-64/ARM64).
inline int32_t ftol(double v) {
	const double r = std::trunc(v);
	constexpr double lo = static_cast<double>(std::numeric_limits<int64_t>::min());
	if (!(r >= lo && r < -lo)) return 0; // low 32 bits of INT64_MIN
	return static_cast<int32_t>(static_cast<int64_t>(r));
}

[[noreturn]] inline void trap_at_return(const char* reason) { platform::fatal("%s", reason); }
[[noreturn]] inline void trap_at_address(uint32_t location, const char* reason) {
	platform::fatal("%s at %#x", reason, location);
}
[[noreturn]] inline void divide_error(const char* function) {
	platform::fatal("divide error in %s", function);
}

// x86 idiv/imod trap on division by zero or INT32_MIN / -1.
inline int32_t checked_div(int32_t a, int32_t b, const char* function) {
	if (b == 0 || (a == std::numeric_limits<int32_t>::min() && b == -1)) divide_error(function);
	return a / b;
}
inline int32_t checked_rem(int32_t a, int32_t b, const char* function) {
	if (b == 0 || (a == std::numeric_limits<int32_t>::min() && b == -1)) divide_error(function);
	return a % b;
}

// The C runtime's signed 64-bit division (__alldiv, 0x0064b920): the
// quotient of the magnitudes, negated where the signs differ, wrapping as
// it does for the least value by -1, and its divide error for 0.
inline int64_t alldiv(int64_t a, int64_t b) {
	if (b == 0) divide_error("__alldiv");
	const uint64_t ua = a < 0 ? 0 - static_cast<uint64_t>(a) : static_cast<uint64_t>(a);
	const uint64_t ub = b < 0 ? 0 - static_cast<uint64_t>(b) : static_cast<uint64_t>(b);
	const uint64_t q = ua / ub;
	return static_cast<int64_t>((a < 0) != (b < 0) ? 0 - q : q);
}

// x86 shift-masked single-bit mask (avoids UB on negative or >= 32 shifts).
inline constexpr uint32_t bit(int32_t i) { return 1u << (static_cast<uint32_t>(i) & 31u); }

// Matches x86 cdq/xor/sub abs, which leaves INT32_MIN unchanged.
inline constexpr int32_t wrapping_abs(int32_t v) {
	return v < 0 ? static_cast<int32_t>(0u - static_cast<uint32_t>(v)) : v;
}

} // namespace civ3

#define CIV3_CAT2(a, b) a##b
#define CIV3_CAT(a, b) CIV3_CAT2(a, b)
