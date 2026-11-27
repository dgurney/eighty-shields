// MSVC 6 C-locale character classification and number conversions.
#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

#include <charconv>
#include <cctype>
#include <cstdlib>
#include <string>
#ifdef _WIN32
#include <cstring>
#else
#include <strings.h>
#endif

namespace civ3::crt {

constexpr bool is_space(int32_t ch) { return ch == ' ' || (ch >= '\t' && ch <= '\r'); }
constexpr bool is_decimal_digit(int32_t ch) { return ch >= '0' && ch <= '9'; }
constexpr uint8_t lower_ascii(uint8_t ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<uint8_t>(ch + 0x20) : ch; }

// MSVC 6 _ctype table (0x0073a95a). Callers pass signed chars to isdigit (0x0064ba04)
// and isprint (0x0064ba81), so bytes >= 0x80 read static data before _ctype (0x0073a85a..0x0073a957);
// negative_byte_class below reproduces those exact bit masks.
CIV3_LITERAL(_ctype, uint16_t[257], {
	0x0000, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0028, 0x0028, 0x0028, 0x0028, 0x0028, 0x0020,
	0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020,
	0x0020, 0x0048, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010,
	0x0010, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010,
	0x0010, 0x0010, 0x0081, 0x0081, 0x0081, 0x0081, 0x0081, 0x0081, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001,
	0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0010, 0x0010, 0x0010, 0x0010,
	0x0010, 0x0010, 0x0082, 0x0082, 0x0082, 0x0082, 0x0082, 0x0082, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002,
	0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0010, 0x0010, 0x0010, 0x0010,
	0x0020, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000
});
CIV3_GLOBAL_INIT(character_types, _pctype, gaddr<const uint16_t>, _ctype.ptr().plus(1));
// For signed text bytes -128 through -1, bit i is the predicate on the
// little-endian word at 0x0073a85a + 2*i (the reaching reads above).
constexpr bool negative_byte_class(int8_t ch, uint64_t first, uint64_t second) {
	const unsigned index = static_cast<unsigned>(ch + 128);
	return ((index < 64 ? first : second) >> (index % 64)) & 1;
}

constexpr bool is_digit(int8_t ch) {
	return ch < 0 ? negative_byte_class(ch, 0x5aad0c417d6fb420ULL, 0x001809ba907e2005ULL) : is_decimal_digit(ch);
}

constexpr bool is_print(int8_t ch) {
	return ch < 0 ? negative_byte_class(ch, 0xfefffffbff7fbefbULL, 0x783809ff987ea06fULL) : ch >= ' ' && ch <= '~';
}

// _stricmp in the C locale (0x0064ccc0); avoids host locale folding bytes >= 0x80.
inline int32_t compare_ignoring_case(gaddr<char> a, gaddr<char> b) {
	const Bytes first(a), second(b);
	for (uint32_t k = 0;; ++k) {
		const uint8_t x = lower_ascii(first.at<uint8_t>(k)), y = lower_ascii(second.at<uint8_t>(k));
		if (x != y) return x < y ? -1 : 1;
		if (!x) return 0;
	}
}

// _strnicmp(a, b, n) == 0 in the C locale (0x0064cfc0).
inline bool starts_ignoring_case(gaddr<const char> a, gaddr<const char> b, uint32_t n) {
	const Bytes first(a), second(b);
	for (uint32_t k = 0; k < n; ++k) {
		const uint8_t x = first.at<uint8_t>(k), y = second.at<uint8_t>(k);
		if (lower_ascii(x) != lower_ascii(y)) return false;
		if (!x) return true;
	}
	return true;
}

inline uint32_t to_upper(uint32_t ch) {
	const auto v = static_cast<int32_t>(ch);
	return ch <= 255 ? static_cast<uint32_t>(std::toupper(v)) : ch;
}
inline uint32_t to_lower(uint32_t ch) {
	const auto v = static_cast<int32_t>(ch);
	return ch <= 255 ? static_cast<uint32_t>(std::tolower(v)) : ch;
}

inline bool same_ignoring_case(gaddr<char> a, gaddr<char> b) {
#ifdef _WIN32
	return _stricmp(Bytes(a).str().data(), Bytes(b).str().data()) == 0;
#else
	return strcasecmp(Bytes(a).str().data(), Bytes(b).str().data()) == 0;
#endif
}

inline void upper_case(gaddr<char> s) {
	const Bytes text(s);
	for (uint32_t k = 0;; ++k) {
		const uint8_t byte = text.at<uint8_t>(k);
		if (!byte) break;
		text.at<uint8_t>(k) = static_cast<uint8_t>(to_upper(byte));
	}
}

inline void write_decimal(gaddr<char> dst, int32_t value) {
	char digits[12];
	*std::to_chars(digits, digits + 11, value).ptr = 0;
	Bytes(dst).strcpy(digits);
}

// MSVC atoi: wraps on 32-bit overflow rather than saturating.
inline int32_t read_decimal(gaddr<const char> s) {
	const Bytes text(s);
	uint32_t offset = 0;
	uint8_t byte = text.at<uint8_t>(offset);
	while (is_space(byte)) byte = text.at<uint8_t>(++offset);
	const uint8_t sign = byte;
	if (sign == '-' || sign == '+') byte = text.at<uint8_t>(++offset);
	uint32_t total = 0;
	for (; is_decimal_digit(byte); byte = text.at<uint8_t>(++offset))
		total = total * 10 + static_cast<uint32_t>(byte - '0');
	return static_cast<int32_t>(sign == '-' ? 0 - total : total);
}

inline gaddr<char> write_unsigned_decimal(gaddr<char> dst, uint32_t value) {
	char digits[11];
	*std::to_chars(digits, digits + 10, value).ptr = 0;
	Bytes(dst).strcpy(digits);
	return dst;
}

// MSVC strtoul base 10 (strtoxl, 0x0064c702): saturates at 32-bit ULONG_MAX regardless of sign.
inline uint32_t read_unsigned_decimal(gaddr<int8_t> s) {
	const Bytes text(s);
	uint32_t offset = 0;
	uint8_t byte = text.at<uint8_t>(offset);
	while (is_space(byte)) byte = text.at<uint8_t>(++offset);
	const uint8_t sign = byte;
	if (sign == '-' || sign == '+') byte = text.at<uint8_t>(++offset);
	uint32_t total = 0;
	bool overflow = false;
	for (; is_decimal_digit(byte); byte = text.at<uint8_t>(++offset)) {
		const auto digit = static_cast<uint32_t>(byte - '0');
		if (total < 0xffffffffu / 10 || (total == 0xffffffffu / 10 && digit <= 0xffffffffu % 10))
			total = total * 10 + digit;
		else
			overflow = true;
	}
	if (overflow) return 0xffffffffu;
	return sign == '-' ? 0 - total : total;
}

// MSVC atof (0x0064ad85): decimal/exponent syntax only (supports d/D exponents, rejects inf/nan/hex).
inline double read_float(const char* p) {
	while (is_space(static_cast<uint8_t>(*p))) ++p;
	std::string text;
	if (*p == '+' || *p == '-') text += *p++;
	bool digits = false;
	for (; is_decimal_digit(*p); ++p, digits = true) text += *p;
	if (*p == '.') {
		text += *p++;
		for (; is_decimal_digit(*p); ++p, digits = true) text += *p;
	}
	if (!digits) return 0.0;
	if (*p == 'e' || *p == 'E' || *p == 'd' || *p == 'D') {
		const char* q = p + 1;
		std::string exponent = "e";
		if (*q == '+' || *q == '-') exponent += *q++;
		if (is_decimal_digit(*q)) {
			for (; is_decimal_digit(*q); ++q) exponent += *q;
			text += exponent;
		}
	}
	return std::strtod(text.c_str(), nullptr);
}

} // namespace civ3::crt
