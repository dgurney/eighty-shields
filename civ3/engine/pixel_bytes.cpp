// A pixel's colour bytes of the screen's format (RGB565 or RGB555, jgl's
// is_rgb565): its red's and its green's top bits, as bytes. The minimap and
// the interface's styles read them.

#include "civ3/engine/pcx.h"
#include "civ3/override.h"

namespace {

bool rgb565(rc::Cpu& c) {
	return civ3::call_virtual(c, rc::rd32(c.mem, civ3::globals::jgl), civ3::jgl_object::is_rgb565) == 1;
}

} // namespace

// color_red_byte(pixel): its red, the top five bits of a byte.
CIV3_CDECL(color_red_byte) {
	const bool five_six_five = rgb565(c);
	const auto v = static_cast<int32_t>(A(0));
	return static_cast<uint32_t>(five_six_five ? v >> 8 : v >> 7) & 0xf8;
}

// color_green_byte(pixel): its green, the top six bits (565) or five (555)
// of a byte.
CIV3_CDECL(color_green_byte) {
	const bool five_six_five = rgb565(c);
	const auto v = static_cast<int32_t>(A(0));
	return five_six_five ? static_cast<uint32_t>(v >> 3) & 0xfc : static_cast<uint32_t>(v >> 2) & 0xf8;
}
