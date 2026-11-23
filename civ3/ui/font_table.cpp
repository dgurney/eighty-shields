// The interface's table of fonts (globals::font_table, which fonts_init
// makes and font_get looks fonts up in): the static constructor of the
// object, and the destructor it gives atexit, which releases the fonts.

#include "civ3/engine/drawing.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(font_table_construct);
CIV3_HAND_WRITTEN(font_table_release);

CIV3_CDECL(font_table_static_initialize) {
	civ3::call_method(c, civ3_font_table_construct, civ3::globals::font_table);
	return civ3::call(c, civ3_atexit, {civ3::entries::font_table_static_destroy});
}

CIV3_CDECL(font_table_static_destroy) {
	civ3::DrawingFontTable(c, civ3::globals::font_table).vtable() = civ3::globals::font_table_vtable;
	return civ3::call_method(c, civ3_font_table_release, civ3::globals::font_table);
}
