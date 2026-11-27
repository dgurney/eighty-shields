// The interface's table of fonts (globals::font_table, which fonts_init
// makes and font_get looks fonts up in): the static constructor of the
// object, and the destructor it gives atexit, which releases the fonts.

#include "platform/lifetime.h"
#include "civ3/ui/native/font_table.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/crt/host.h"
#include "civ3/ui/front_end.h"
#include "civ3/guest/override.h"

uint32_t civ3::ui::font_table_static_initialize() {
	civ3::engine::font_table_construct(font_table());
	return platform::lifetime::on_exit(&font_table_static_destroy);
}
void civ3::ui::font_table_static_destroy() {
	font_table().vtable() = CIV3_VTABLE(font_table_vtable);
	engine::font_table_release(font_table());
}
