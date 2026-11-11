// The C runtime's character and number conversions that hand-written code
// needs, as host code that gives the originals' results in the C locale, the
// only one the game runs. The originals stay
// recompiled for the recompiled code that calls them.
#pragma once

#include "civ3/override.h"

#include <charconv>

namespace civ3::crt {

// toupper and tolower: ASCII letters only, and any other int, negative ones
// and EOF included, unchanged.
inline uint32_t to_upper(uint32_t ch) {
	const auto v = static_cast<int32_t>(ch);
	return v >= 'a' && v <= 'z' ? ch - 0x20 : ch;
}
inline uint32_t to_lower(uint32_t ch) {
	const auto v = static_cast<int32_t>(ch);
	return v >= 'A' && v <= 'Z' ? ch + 0x20 : ch;
}

// _stricmp(a, b) == 0: the same strings but for the case of ASCII letters.
inline bool same_ignoring_case(const rc::Cpu& c, uint32_t a, uint32_t b) {
	const auto* x = ptr<uint8_t>(c, a);
	const auto* y = ptr<uint8_t>(c, b);
	for (uint32_t k = 0;; ++k) {
		if (to_lower(x[k]) != to_lower(y[k])) return false;
		if (!x[k]) return true;
	}
}

// _strupr(s) in the C locale: its ASCII letters raised in place.
inline void upper_case(const rc::Cpu& c, uint32_t s) {
	for (auto* p = ptr<uint8_t>(c, s); *p; ++p) *p = static_cast<uint8_t>(to_upper(*p));
}

// _itoa(value, dst, 10): the value in decimal, a minus sign first if it is
// negative, and a terminator.
inline void write_decimal(const rc::Cpu& c, uint32_t dst, int32_t value) {
	char* p = ptr(c, dst);
	*std::to_chars(p, p + 11, value).ptr = 0;
}

// atoi: white space, one sign and decimal digits, the value wrapping as it
// overflows (it does not saturate like strtol).
inline int32_t read_decimal(const rc::Cpu& c, uint32_t s) {
	const char* p = ptr(c, s);
	while (*p == ' ' || (*p >= '\t' && *p <= '\r')) ++p;
	const char sign = *p;
	if (sign == '-' || sign == '+') ++p;
	uint32_t total = 0;
	for (; *p >= '0' && *p <= '9'; ++p) total = total * 10 + static_cast<uint32_t>(*p - '0');
	return static_cast<int32_t>(sign == '-' ? 0 - total : total);
}

} // namespace civ3::crt
