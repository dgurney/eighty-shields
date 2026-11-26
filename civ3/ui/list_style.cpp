// The list part's three text styles.
#include "civ3/ui/list_box.h"
#include "civ3/engine/drawing.h"

namespace civ3::ui {

namespace {
CIV3_GLOBAL(default_fonts, list_font_defaults, gaddr<DrawingFont>[3]);
CIV3_GLOBAL(default_style_values, list_color_defaults, int32_t[13]);
}

uint32_t list_part_set_fonts(rc::Cpu&, ListBoxBase self, DrawingFont main, DrawingFont selected, DrawingFont alternate) {
	if (!main) return 3;
	if (main.jgl_font()) self.fonts()[0] = main;
	self.fonts()[1] = selected;
	self.fonts()[2] = alternate;
	return 0;
}

void list_set_normal_text_style(rc::Cpu&, ListBoxBase self, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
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

uint32_t control_set_default_fonts(rc::Cpu& c, DrawingFont main, gaddr<DrawingFont> selected, gaddr<DrawingFont> alternate) {
	if (!main) return 3;
	if (main.jgl_font()) default_fonts(c)[0] = main;
	default_fonts(c)[1] = selected;
	default_fonts(c)[2] = alternate;
	return 0;
}

void list_set_default_text_style(rc::Cpu& c, int32_t color, int32_t shadow, int32_t dx, int32_t dy, int32_t style) {
	if (style < 0 || style > 3) style = 0;
	// Index three deliberately crosses each three-entry style array. The
	// original accepts it, and its last store changes the following default.
	const uint32_t index = static_cast<uint32_t>(style);
	const Array<Field<int32_t>, 13> values = default_style_values(c);
	values[index] = color;
	values[3 + index] = shadow;
	values[6 + index] = dx;
	values[9 + index] = dy;
}

} // namespace civ3::ui


CIV3_ADAPTER(list_part_set_fonts, civ3::ui::list_part_set_fonts);
CIV3_ADAPTER(list_set_normal_text_style, civ3::ui::list_set_normal_text_style);
CIV3_ADAPTER(list_set_selected_text_style, civ3::ui::list_set_selected_text_style);
CIV3_ADAPTER(list_set_alternate_text_style, civ3::ui::list_set_alternate_text_style);
CIV3_ADAPTER(control_set_default_fonts, civ3::ui::control_set_default_fonts);
CIV3_ADAPTER(list_set_default_text_style, civ3::ui::list_set_default_text_style);
