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
	static std::unordered_map<NativeSlot*, uint32_t> ids;
	return ids;
}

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

[[noreturn]] inline void trap_at_return(const char* reason) { platform::fatal("%s", reason); }
[[noreturn]] inline void trap_at_address(uint32_t location, const char* reason) {
	platform::fatal("%s at %#x", reason, location);
}
[[noreturn]] inline void divide_error(const char* function) {
	platform::fatal("divide error in %s", function);
}

} // namespace civ3

#define CIV3_CAT2(a, b) a##b
#define CIV3_CAT(a, b) CIV3_CAT2(a, b)
