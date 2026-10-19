// The C runtime's character classification in the C locale, for the
// functions of civ3/crt/ that classify or fold characters (docs/re/crt.md).
//
// The CRT has two paths in each of them: the C locale's, which folds ASCII
// and reads the ctype table, and one for other locales, which takes the
// CRT's locks and calls __crtLCMapStringA or _isctype. The second runs only
// when the LC_CTYPE locale handle (__lc_handle[LC_CTYPE]) is not 0 or
// __mb_cur_max is above 1, and nothing in either exe writes them: setlocale
// is not linked, and _setmbcp, which sets up the code page at startup, fills
// only the multibyte tables (civ3/crt/mbctype.cpp). So only the C locale's
// path is here.
// _isctype's call of __crtGetStringTypeA for ints outside -1 to 255 is not
// that path, which the game's own calls can take, so it is kept (ctype.cpp).
//
// The table stays in guest memory, read through its pointer (_pctype) as
// the original reads it, rather than the host's <cctype>, whose results
// would depend on the host's locale.
#pragma once

#include "civ3/override.h"

namespace civ3::crt {

// The ctype table's bits.
inline constexpr uint16_t upper = 0x1, lower = 0x2, digit = 0x4, space = 0x8, punct = 0x10, blank = 0x40,
                          hex = 0x80, alpha = 0x100;

// The table's entry for `ch` as the originals index it, `_pctype[ch]` for any
// int: EOF (-1) is the entry before the first, and other values outside 0 to
// 255 read whatever is there, as in the original. ctype_byte is the entry's
// low byte, for the classes whose bits are all in it, which the originals
// read alone.
inline uint16_t ctype(const rc::Cpu& c, uint32_t ch) {
	return rc::rd16(c.mem, rc::rd32(c.mem, globals::_pctype) + 2 * ch);
}
inline uint8_t ctype_byte(const rc::Cpu& c, uint32_t ch) {
	return rc::rd8(c.mem, rc::rd32(c.mem, globals::_pctype) + 2 * ch);
}

// toupper and tolower in the C locale: ASCII letters only, and any other
// int, negative ones and EOF included, unchanged.
inline uint32_t to_upper(uint32_t ch) {
	const int32_t v = static_cast<int32_t>(ch);
	return v >= 'a' && v <= 'z' ? ch - 0x20 : ch;
}
inline uint32_t to_lower(uint32_t ch) {
	const int32_t v = static_cast<int32_t>(ch);
	return v >= 'A' && v <= 'Z' ? ch + 0x20 : ch;
}

} // namespace civ3::crt
