// A pixel's colour bytes: its red's and its green's top five bits, as bytes.
// The minimap and the interface's styles read them. The originals ask jgl's
// IsRGB565 (slot 0xb4) for the screen's format, which answers 0: RGB555
// (jgl/include/jgl/surface.h, SurfaceFormat).

#include "civ3/engine/native/drawing_helpers.h"

// color_red_byte(pixel): its red.
namespace civ3::engine {

uint32_t color_red_byte(rc::Cpu&, int32_t pixel) {
	return static_cast<uint32_t>(pixel >> 7) & 0xf8;
}

// color_green_byte(pixel): its green.
uint32_t color_green_byte(rc::Cpu&, int32_t pixel) {
	return static_cast<uint32_t>(pixel >> 2) & 0xf8;
}

} // namespace civ3::engine

CIV3_ADAPTER(color_red_byte, civ3::engine::color_red_byte);
CIV3_ADAPTER(color_green_byte, civ3::engine::color_green_byte);
