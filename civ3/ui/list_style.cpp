// The list part's three text styles (docs/re/engine-controls.md).
#include "civ3/ui/list_box.h"
#include "civ3/engine/drawing.h"

namespace civ3::ui {

uint32_t window_set_font(rc::Cpu&, ListBoxBase self, DrawingFont main, uint32_t selected, uint32_t alternate) {
	if (!main) return 3;
	if (main.jgl_font()) self.fonts()[0] = main.addr;
	self.fonts()[1] = selected;
	self.fonts()[2] = alternate;
	return 0;
}

void window_set_text_color(rc::Cpu&, ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	self.text_colors()[0] = color;
	self.shadow_colors()[0] = shadow;
	self.shadow_dx()[0] = dx;
	self.shadow_dy()[0] = dy;
}

void list_set_selected_text_style(rc::Cpu&, ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	self.text_colors()[1] = color;
	self.shadow_colors()[1] = shadow;
	self.shadow_dx()[1] = dx;
	self.shadow_dy()[1] = dy;
}

void list_set_alternate_text_style(rc::Cpu&, ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	self.text_colors()[2] = color;
	self.shadow_colors()[2] = shadow;
	self.shadow_dx()[2] = dx;
	self.shadow_dy()[2] = dy;
}

uint32_t control_set_default_fonts(rc::Cpu& c, DrawingFont main, uint32_t selected, uint32_t alternate) {
	if (!main) return 3;
	if (main.jgl_font()) rc::wr32(c.mem, globals::list_font_defaults, main.addr);
	rc::wr32(c.mem, globals::list_font_defaults + 4, selected);
	rc::wr32(c.mem, globals::list_font_defaults + 8, alternate);
	return 0;
}

void list_set_default_text_style(rc::Cpu& c, int32_t color, int32_t shadow, int32_t dx, int32_t dy, int32_t style) {
	if (style < 0 || style > 3) style = 0;
	// Index three deliberately crosses each three-entry style array. The
	// original accepts it, and its last store changes the following default.
	const uint32_t offset = static_cast<uint32_t>(style) * 4;
	rc::wr32(c.mem, globals::list_color_defaults + offset, color);
	rc::wr32(c.mem, globals::list_color_defaults + offset + 0xc, shadow);
	rc::wr32(c.mem, globals::list_color_defaults + offset + 0x18, dx);
	rc::wr32(c.mem, globals::list_color_defaults + offset + 0x24, dy);
}

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::window_set_font, window_set_font);
CIV3_NATIVE(thiscall, civ3::ui::window_set_text_color, window_set_text_color);
CIV3_NATIVE(thiscall, civ3::ui::list_set_selected_text_style, list_set_selected_text_style);
CIV3_NATIVE(thiscall, civ3::ui::list_set_alternate_text_style, list_set_alternate_text_style);
CIV3_NATIVE(cdecl, civ3::ui::control_set_default_fonts, control_set_default_fonts);
CIV3_NATIVE(cdecl, civ3::ui::list_set_default_text_style, list_set_default_text_style);

CIV3_ADAPTER(window_set_font, civ3::ui::window_set_font);
CIV3_ADAPTER(window_set_text_color, civ3::ui::window_set_text_color);
CIV3_ADAPTER(list_set_selected_text_style, civ3::ui::list_set_selected_text_style);
CIV3_ADAPTER(list_set_alternate_text_style, civ3::ui::list_set_alternate_text_style);
CIV3_ADAPTER(control_set_default_fonts, civ3::ui::control_set_default_fonts);
CIV3_ADAPTER(list_set_default_text_style, civ3::ui::list_set_default_text_style);
