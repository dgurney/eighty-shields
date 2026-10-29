// The text field, a window's list of controls and the surface's markup
// switch (civ3/include/civ3/ui/text_field.h, docs/re/interface.md, "The text
// field"). Steam's are compiled without optimisation and copy the text with
// the engine's string wrappers; GOG's inlines them and all but the text's
// setter.

#include "civ3/override.h"
#include "civ3/ui/text_field.h"

#include <cstring>

namespace civ3::ui {

namespace {

// The caret at the end of the field's text, and the field redrawn.
void caret_to_end(rc::Cpu& c, TextField self) {
	self.selection() = 0;
	self.caret() = static_cast<int32_t>(std::strlen(ptr(c, self.text().get())));
	call_virtual(c, self.addr, TextField::redraw);
}

} // namespace

void text_field_set_text(rc::Cpu& c, TextField self, gaddr<int8_t> text) {
	if (!self.text()) return;
	self.unknown_1940() = 0;
	const uint32_t buffer = self.text().get();
	rc::wr8(c.mem, buffer, 0);
	if (text.addr) {
		// The caller's string loses its last character until it fits.
		for (size_t n = std::strlen(ptr(c, text.addr)); n && n > self.length(); n = std::strlen(ptr(c, text.addr)))
			rc::wr8(c.mem, text.addr + static_cast<uint32_t>(n) - 1, 0);
		copy_str(c, buffer, text.addr);
	}
	caret_to_end(c, self);
}

void text_field_caret_to_end(rc::Cpu& c, TextField self) { caret_to_end(c, self); }

gaddr<int8_t> text_field_text(rc::Cpu&, TextField self) { return gaddr<int8_t>(self.text().get()); }

uint32_t control_list_current(rc::Cpu& c, ControlList self) {
	return self.first() ? rc::rd32(c.mem, self.cursor() + ControlList::node_control) : 0;
}

int32_t control_list_has(rc::Cpu& c, ControlList self, uint32_t control) {
	if (!self.first()) return 0;
	self.index() = 0;
	self.cursor() = self.first().get();
	for (int32_t k = 0; k < self.count(); ++k) {
		if (rc::rd32(c.mem, self.cursor() + ControlList::node_control) == control) return 1;
		self.index() += 1;
		self.cursor() = rc::rd32(c.mem, self.cursor() + ControlList::node_next);
	}
	return 0;
}

void surface_set_markup(rc::Cpu&, Surface self, uint32_t markup) { self.markup() = markup; }

} // namespace civ3::ui

CIV3_ADAPTER(text_field_set_text, civ3::ui::text_field_set_text);
CIV3_ADAPTER(text_field_caret_to_end, civ3::ui::text_field_caret_to_end);
CIV3_ADAPTER(text_field_text, civ3::ui::text_field_text);
CIV3_ADAPTER(control_list_current, civ3::ui::control_list_current);
CIV3_ADAPTER(control_list_has, civ3::ui::control_list_has);
CIV3_ADAPTER(surface_set_markup, civ3::ui::surface_set_markup);
