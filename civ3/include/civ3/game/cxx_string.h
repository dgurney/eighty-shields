// MSVC 6's std::string (basic_string<char>), which the vectors' range
// errors build their messages in (civ3/game/cxx_string.cpp): its
// allocator, an empty class that takes a byte, and its text, length and
// capacity. The text's block starts a byte before it, with the count of
// the strings that share it besides the first (0xff: never shared again).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct CxxStringLayout {
	uint8_t allocator;                 // 0x00
	uint8_t pad0[3];
	gaddr<char> text;                  // 0x04, null for none
	uint32_t size;                     // 0x08
	uint32_t capacity;                 // 0x0c
};
static_assert(offsetof(CxxStringLayout, text) == 0x04);
static_assert(offsetof(CxxStringLayout, size) == 0x08);
static_assert(offsetof(CxxStringLayout, capacity) == 0x0c);
static_assert(sizeof(CxxStringLayout) == 0x10);

struct CxxString : View<CxxString, CxxStringLayout> {
	using View::View;
	CIV3_FIELDS(allocator, text, size, capacity)
};

namespace cxx_string {
uint32_t assign(rc::Cpu& c, CxxString s, CxxString from, uint32_t at, uint32_t size);
uint32_t tidy(rc::Cpu& c, CxxString s, uint32_t built);
uint32_t grow(rc::Cpu& c, CxxString s, uint32_t size, uint32_t trim);
}

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::cxx_string::assign, string_assign);
CIV3_NATIVE(thiscall, civ3::cxx_string::tidy, string_tidy);
CIV3_NATIVE(thiscall, civ3::cxx_string::grow, string_grow);
