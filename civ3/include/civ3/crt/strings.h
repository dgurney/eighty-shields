// The C runtime's character and number conversions that hand-written code
// needs, as host code that gives the originals' results in the C locale, the
// only one the game runs: the exe has no setlocale, and nothing writes
// __lc_handle (0x00ccf494), _pctype (0x0073a950), __mb_cur_max (0x0073ab5c)
// or the decimal point (0x0073ab60), or takes their addresses. The
// originals are not in the hand-written build (tools/tester/data/areas.toml,
// crt), as nothing else of it calls them.
//
// Where a quirk of MSVC 6's reaches game state, a file or a choice of the
// game, the helper says so and does what the original does; elsewhere it is
// the host's function, whose result for these arguments is the original's.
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

// isspace's set in the C locale (the image's _ctype, 0x0073a95a): space,
// tab, LF, VT, FF and CR. The host's in the C locale is the same (the host
// process never calls setlocale either), but spelled out it does not depend
// on that.
constexpr bool is_space(int32_t ch) { return ch == ' ' || (ch >= '\t' && ch <= '\r'); }
constexpr bool is_decimal_digit(int32_t ch) { return ch >= '0' && ch <= '9'; }
// ASCII folding, the C locale's tolower.
constexpr uint8_t lower_ascii(uint8_t ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<uint8_t>(ch + 0x20) : ch; }

// The bits of the C runtime's character classes of `ch` (_pctype[ch]), as
// isdigit (0x0064ba04, _DIGIT 4) and isprint (0x0064ba81, 0x157) read them:
// in the C locale, from 0 to 255 only the ASCII classes, and none for EOF
// (-1). The game passes them chars that are signed (improvement_art_load,
// 0x0054bef0; popup_read_script, 0x00610df0; the Civilopedia's tech and
// terrain pages, 0x004d1700 and 0x004d2db0), so a byte of a text file from
// 0x80 up is a negative index, whose read lands in the image's data before
// the table (0x0073a85a to 0x0073a957), and its bits decide: whether a line
// starts with a number, whether a page's text is printable. The host's
// classes have no such values.
//
// What those bytes hold: to 0x0073a8e3 PKWARE's copyright and version text;
// __NLG_Destination (0x0073a8e4: 0x19930520, then 0, 0, 0); 0x9875 and
// 0x9873 (0x0073a8f4, 0x0073a8f8), which no instruction refers to; function
// pointers (0x0073a8fc: 0x00649e6e, 0x0073a900 and 0x0073a904: 0x00649e85,
// 0x0073a928: 0x00650544, 0x0073a940: 0x0064a11f); type_info's own RTTI
// descriptor (0x0073a910: its vtable 0x00672d88, a null name, then
// ".?AVtype_info@@"); the default control word 0x173f (0x0073a930);
// __app_type 2 (0x0073a944); _pctype and the pointer after it (0x0073a950,
// 0x0073a954: both 0x0073a95a), which no instruction refers to; zeros
// elsewhere. Of all the exe's instructions only
// __NLG_Notify (0x00649e4d, 0x00649e56) writes there, through the one
// address taken in the range (mov ebx, 0x0073a8e4 at 0x00649e4f and
// 0x00649e58), and it runs only as an exception unwinds (its callers
// __local_unwind2, 0x00649dc2, and _except_handler3, 0x0064d2a4), which
// never happens in a game (docs/ARCHITECTURE.md, "Exceptions"). The rest are
// reads: 0x0064a0e1 of 0x0073a8fc, 0x0064bf15 of 0x0073a930, 0x0064cb14 of
// 0x0073a940, 0x006522e3, 0x00652366, 0x0065356b and 0x006535dc of
// 0x0073a944, and _pctype's readers. The only data that points into it is
// the RTTI's references to the descriptor (0x00673570, 0x006735ac), which
// only exception matching reads, and type_info's destructor (0x0064a9c2),
// which writes the same vtable back, runs on no static descriptor. So in the
// original's run, once WinMain runs, every byte is the image's, and the
// hand-written build, which starts natively (src/game_start.cpp) and has no
// code that writes the range, holds the same.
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

// _stricmp in the C locale (0x0064ccc0, its path where __lc_handle's LC_CTYPE
// is 0): the first bytes that differ after ASCII folding, compared unsigned,
// as -1 or 1, or 0 for strings that are the same. The advisors sort cities'
// names by it, whose bytes from 0x80 up the host's locale could fold.
inline int32_t compare_ignoring_case(const rc::Cpu& c, gaddr<char> a, gaddr<char> b) {
	const Bytes first(c, a), second(c, b);
	for (uint32_t k = 0;; ++k) {
		const uint8_t x = lower_ascii(first.at<uint8_t>(k)), y = lower_ascii(second.at<uint8_t>(k));
		if (x != y) return x < y ? -1 : 1;
		if (!x) return 0;
	}
}

// _strnicmp(a, b, n) == 0 in the C locale (0x0064cfc0): the first n bytes
// the same but for ASCII case, or both strings ending before them alike.
inline bool starts_ignoring_case(const rc::Cpu& c, gaddr<const char> a, gaddr<const char> b, uint32_t n) {
	const Bytes first(c, a), second(c, b);
	for (uint32_t k = 0; k < n; ++k) {
		const uint8_t x = first.at<uint8_t>(k), y = second.at<uint8_t>(k);
		if (lower_ascii(x) != lower_ascii(y)) return false;
		if (!x) return true;
	}
	return true;
}

// toupper and tolower: ASCII letters only, and any other int, negative ones
// and EOF included, unchanged.
inline uint32_t to_upper(uint32_t ch) {
	const auto v = static_cast<int32_t>(ch);
	return ch <= 255 ? static_cast<uint32_t>(std::toupper(v)) : ch;
}
inline uint32_t to_lower(uint32_t ch) {
	const auto v = static_cast<int32_t>(ch);
	return ch <= 255 ? static_cast<uint32_t>(std::tolower(v)) : ch;
}

// _stricmp(a, b) == 0: the same strings but for the case of ASCII letters.
inline bool same_ignoring_case(const rc::Cpu& c, gaddr<char> a, gaddr<char> b) {
#ifdef _WIN32
	return _stricmp(Bytes(c, a).str().data(), Bytes(c, b).str().data()) == 0;
#else
	return strcasecmp(Bytes(c, a).str().data(), Bytes(c, b).str().data()) == 0;
#endif
}

// _strupr(s) in the C locale: its ASCII letters raised in place.
inline void upper_case(const rc::Cpu& c, gaddr<char> s) {
	const Bytes text(c, s);
	for (uint32_t k = 0;; ++k) {
		const uint8_t byte = text.at<uint8_t>(k);
		if (!byte) break;
		text.at<uint8_t>(k) = static_cast<uint8_t>(to_upper(byte));
	}
}

// _itoa(value, dst, 10): the value in decimal, a minus sign first if it is
// negative, and a terminator.
inline void write_decimal(const rc::Cpu& c, gaddr<char> dst, int32_t value) {
	char digits[12];
	*std::to_chars(digits, digits + 11, value).ptr = 0;
	Bytes(c, dst).strcpy(digits);
}

// atoi: white space, one sign and decimal digits, the value wrapping as it
// overflows (it does not saturate like strtol). text_run's %d replacement
// (civ3/engine/text_run.cpp) and popup_script read file text with no digit
// limit, so overflow is reachable; host atoi/strtol do not specify this
// result for strings outside their result type's range.
inline int32_t read_decimal(const rc::Cpu& c, gaddr<const char> s) {
	const Bytes text(c, s);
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

// _ultoa(value, dst, 10): the value's decimal digits and a terminator; dst.
inline gaddr<char> write_unsigned_decimal(const rc::Cpu& c, gaddr<char> dst, uint32_t value) {
	char digits[11];
	*std::to_chars(digits, digits + 10, value).ptr = 0;
	Bytes(c, dst).strcpy(digits);
	return dst;
}

// strtoul(s, nullptr, 10) as MSVC 6's (strtoxl, 0x0064c702): white space, one
// sign and decimal digits; a value past 32 bits is 0xffffffff, whatever the
// sign (the host's unsigned long can be 64 bits wide, where it is not), and
// a minus sign negates the value otherwise. The world's seed is the text
// field's (world_setup_run, 0x005dcd50), whose ten characters reach past 32
// bits.
inline uint32_t read_unsigned_decimal(const rc::Cpu& c, gaddr<int8_t> s) {
	const Bytes text(c, s);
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

// atof as MSVC 6's (0x0064ad85, through __strgtold12 at 0x0065484a): the
// syntax it takes is white space, a sign, decimal digits with one '.', then
// an exponent of 'e', 'E', 'd' or 'D', a sign and digits; nothing else, so
// none of the host's "inf", "nan" and hex forms. That text is the host's to
// convert, correctly rounded. MSVC 6 converts it in 80-bit arithmetic from
// its first 25 significant digits, which can be off by a unit in the last
// place for long inputs; its one caller in the game, the unit art's timing
// (unit_type_art_read_ini, 0x00404ab0, through ini_file_read_float), writes
// the result to a local of its frame that it never reads (at 0x5dc below its
// entry), so no state depends on that.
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
