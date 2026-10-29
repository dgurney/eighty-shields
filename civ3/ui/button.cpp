// The button (civ3/include/civ3/ui/controls.h, docs/re/interface.md, "The
// button"): its constructor, the making of its window with its text, and
// its tooltip. The same code in both releases but for the compilers':
// Steam's is compiled without optimisation and copies strings with the
// engine's wrappers of strlen and strcat and its heap's, and makes the
// window through a wrapper of its own; GOG's inlines them, and the setters
// of the surface's text styles.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"

#include <cstring>

CIV3_RECOMPILED(control_construct);
CIV3_RECOMPILED(window_create);
CIV3_RECOMPILED(surface_set_font);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A copy of the guest string `text` in a new block of the heap, or 0 if the
// heap has none.
uint32_t copy_string(rc::Cpu& c, gaddr<const char> text) {
	const uint32_t block = direct<crt::malloc>(c, static_cast<uint32_t>(std::strlen(ptr(c, text.addr))) + 1).addr;
	if (block) copy_str(c, block, text.addr);
	return block;
}

// The surface's text styles 0 to 2 from the buttons' defaults: their
// colours, shadows' colours and shadows' offsets.
void set_text_styles(const Surface& s, const rc::Cpu& c) {
	const auto at = [&](uint32_t table, uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, table + 4 * k)); };
	for (uint32_t k = 0; k < 3; ++k) {
		s.text_colors()[k] = at(globals::button_text_colors, k);
		s.shadow_colors()[k] = at(globals::button_shadow_colors, k);
		s.shadow_dx()[k] = at(globals::button_shadow_dx, k);
		s.shadow_dy()[k] = at(globals::button_shadow_dy, k);
	}
}

} // namespace

Button button_construct(rc::Cpu& c, Button self) {
	call_method(c, civ3_control_construct, self.addr);
	self.control().form().window().vtable() = globals::button_vtable;
	self.control().form().surface().vtable() = globals::button_part_vtable;
	self.unknown_630() = 1000;
	self.control().unknown_578() = 0;
	self.control().unknown_574() = 0;
	self.unknown_660() = 0;
	self.unknown_664() = 0;
	self.unknown_634() = -1;
	self.sound().set(globals::str_mouseoverleft);
	const auto color = [&](uint32_t kind, uint32_t k) {
		return static_cast<int32_t>(rc::rd32(c.mem, globals::button_colors + 12 * kind + 4 * k));
	};
	for (uint32_t k = 0; k < 3; ++k) {
		self.colors0()[k] = color(0, k);
		self.unknown_63c()[k] = -1;
		for (uint32_t kind = 0; kind < 9; ++kind) self.colors()[kind][k] = color(kind + 1, k);
		self.unknown_654()[k] = 0;
	}
	return self;
}

int32_t button_create(rc::Cpu& c, Button self, gaddr<const char> text, int32_t id, int32_t x, int32_t y,
                      int32_t width, int32_t height, gaddr<void> parent, uint32_t toggle) {
	call_virtual(c, self.addr, Window::reset);
	if (!parent.addr) return Button::no_parent;
	const Control control = self.control();
	if (text.addr) {
		control.text().set(copy_string(c, text));
		if (!control.text()) return Button::out_of_memory;
	}
	const uint32_t style = (toggle ? Button::toggle_style : 0) | Button::style | Button::made_style;
	if (const uint32_t error = call_method(c, civ3_window_create, self.addr,
	                                       {u32(x), u32(y), u32(width), u32(height), 0, style, parent.addr, 0, 0}))
		return static_cast<int32_t>(error);
	control.id() = id;
	const Surface surface = control.form().surface();
	set_text_styles(surface, c);
	call_method(c, civ3_surface_set_font, surface.addr,
	            {rc::rd32(c.mem, globals::button_fonts), rc::rd32(c.mem, globals::button_fonts + 4),
	             rc::rd32(c.mem, globals::button_fonts + 8), 0});
	call_virtual(c, self.addr, Window::draw, {0});
	return Button::ok;
}

int32_t button_set_tooltip(rc::Cpu& c, Button self, gaddr<const char> text) {
	const Control control = self.control();
	if (control.tooltip()) {
		direct<crt::free>(c, gaddr<void>(control.tooltip().get()));
		control.tooltip().set(0);
	}
	if (text.addr) {
		control.tooltip().set(copy_string(c, text));
		if (!control.tooltip()) return Button::out_of_memory;
	}
	return Button::ok;
}

} // namespace civ3::ui

CIV3_ADAPTER(button_construct, civ3::ui::button_construct);
CIV3_ADAPTER(button_create, civ3::ui::button_create);
CIV3_ADAPTER(button_set_tooltip, civ3::ui::button_set_tooltip);
