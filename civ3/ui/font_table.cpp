// The interface's table of fonts (globals::font_table, which fonts_init
// makes and font_get looks fonts up in): the static constructor of the
// object, and the destructor it gives atexit, which releases the fonts.

#include "platform/lifetime.h"
#include "civ3/ui/native/font_table.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/crt/host.h"
#include "civ3/ui/front_end.h"
#include "civ3/guest/override.h"


uint32_t civ3::ui::font_table_static_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::font_table_construct>(c, font_table(c));
	return platform::lifetime::on_exit(&font_table_static_destroy);
}
CIV3_ADAPTER(font_table_static_initialize, civ3::ui::font_table_static_initialize);

void civ3::ui::font_table_static_destroy(rc::Cpu& c) {
	font_table(c).vtable() = CIV3_VTABLE(font_table_vtable);
	direct<engine::font_table_release>(c, font_table(c));
}
CIV3_ADAPTER(font_table_static_destroy, civ3::ui::font_table_static_destroy);
