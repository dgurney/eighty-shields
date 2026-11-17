// jgl.dll's palette object (jgl/include/jgl/palette.h).

#include "jgl/override.h"
#include "jgl/palette.h"

namespace {

using jgl::Palette;
using jgl::PaletteEntry;

} // namespace

// Rebuilds the tables of 16-bit pixels from the entries, unless they were
// built for the palette's serial number already: the top five bits of red,
// green and blue (the top six of green for RGB565).
JGL_THISCALL(palette_update_tables, 0) {
	const Palette palette(c, c.ecx);
	const uint32_t serial = palette.serial();
	if (palette.tables_serial() == serial) return 0;
	palette.tables_serial() = serial;
	for (uint32_t i = 0; i < 256; ++i) {
		const PaletteEntry e = palette.entries()[i];
		const uint32_t red = e.red(), green = e.green(), blue = e.blue();
		palette.rgb555()[i] = static_cast<uint16_t>((red >> 3) << 10 | (green >> 3) << 5 | blue >> 3);
		palette.rgb565()[i] = static_cast<uint16_t>((red >> 3) << 11 | (green >> 2) << 5 | blue >> 3);
	}
	return 0;
}
