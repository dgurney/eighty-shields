// A pixel's colour bytes: its red's and its green's top five bits, as bytes.
// The minimap and the interface's styles read them. The originals ask jgl's
// IsRGB565 (slot 0xb4) for the screen's format, which answers 0: RGB555
// (jgl/include/jgl/surface.h, SurfaceFormat).

#include "civ3/guest/override.h"

// color_red_byte(pixel): its red.
CIV3_CDECL(color_red_byte) {
	return static_cast<uint32_t>(static_cast<int32_t>(A(0)) >> 7) & 0xf8;
}

// color_green_byte(pixel): its green.
CIV3_CDECL(color_green_byte) {
	return static_cast<uint32_t>(static_cast<int32_t>(A(0)) >> 2) & 0xf8;
}
