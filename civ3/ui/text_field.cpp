// The text field, a window's list of controls and the surface's markup
// switch (civ3/include/civ3/ui/text_field.h). The original inlines all but
// the text's setter, and the engine's string wrappers.

#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/ui/text_field.h"
#include "civ3/ui/control_node.h"

namespace civ3::ui {

namespace {

// The caret at the end of the field's text, and the field redrawn.
void caret_to_end(rc::Cpu& c, TextField self, uint32_t depth = 0) {
	self.selection() = 0;
	self.caret() = static_cast<int32_t>(Bytes(self.text()).str().size());
	self.redraw_field_at(c, depth);
}

} // namespace

void text_field_set_text(rc::Cpu& c, TextField self, gaddr<int8_t> text) {
	if (!self.text()) return;
	self.first_shown() = 0;
	const Bytes buffer(self.text());
	buffer.at<uint8_t>(0) = 0;
	if (const Bytes s(c, text); s) {
		// The caller's string loses its last character until it fits.
		for (size_t n = s.str().size(); n && n > self.length(); n = s.str().size())
			s.at<uint8_t>(static_cast<uint32_t>(n) - 1) = 0;
		buffer.strcpy(s);
	}
	caret_to_end(c, self);
}

void text_field_caret_to_end(rc::Cpu& c, TextField self, uint32_t depth) { caret_to_end(c, self, depth); }

gaddr<int8_t> text_field_text(rc::Cpu&, TextField self) { return gaddr<int8_t>(self.text().get()); }

gaddr<Window> control_list_current(rc::Cpu&, ControlList self) {
	return self.first() ? self.cursor()->control().get() : nullptr;
}

int32_t control_list_has(rc::Cpu& c, ControlList self, TextField control) {
	if (!self.first()) return 0;
	self.index() = 0;
	self.cursor() = self.first().get();
	for (int32_t k = 0; k < self.count(); ++k) {
		if (ControlNode(c, self.cursor()).control() == control.as<Window>().ptr()) return 1;
		self.index() += 1;
		self.cursor() = ControlNode(c, self.cursor()).next().get();
	}
	return 0;
}

void surface_set_markup(rc::Cpu&, Surface self, uint32_t markup) { self.markup() = markup; }

} // namespace civ3::ui

CIV3_ADAPTER(text_field_set_text, civ3::ui::text_field_set_text);
