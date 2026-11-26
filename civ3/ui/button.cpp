// The button (civ3/include/civ3/ui/controls.h): its constructor, the making
// of its window with its text, and its tooltip. The original inlines the
// engine's wrappers of strlen and strcat and its heap's, the making of the
// window and the setters of the surface's text styles.

#include "civ3/source_literals.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/button_reset.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/controls.h"

namespace civ3::ui {

namespace {

// A copy of the guest string `text` in a new block of the heap, or 0 if the
// heap has none.
gaddr<char> copy_string(rc::Cpu& c, gaddr<const char> text) {
	const Bytes source(c, text);
	const gaddr<void> block = direct<crt::malloc>(c, static_cast<uint32_t>(source.str().size()) + 1);
	if (block) Bytes(c, block).strcpy(source);
	return block.as<char>();
}

// The surface's text styles 0 to 2 from the buttons' defaults: their
// colours, shadows' colours and shadows' offsets.
void set_text_styles(const Surface& s, const rc::Cpu& c) {
	for (uint32_t k = 0; k < 3; ++k) {
		s.text_colors()[k] = button_text_colors(c)[k].get();
		s.shadow_colors()[k] = button_shadow_colors(c)[k].get();
		s.shadow_dx()[k] = button_shadow_dx(c)[k].get();
		s.shadow_dy()[k] = button_shadow_dy(c)[k].get();
	}
}

} // namespace

Button button_construct(rc::Cpu& c, Button self) {
	civ3::direct<civ3::ui::control_construct>(c, self.control());
	self.control().form().window().vtable() = CIV3_VTABLE(button_vtable);
	self.control().form().surface().vtable() = CIV3_VTABLE(button_part_vtable);
	self.unknown_630() = 1000;
	self.control().unknown_578() = 0;
	self.control().unknown_574() = 0;
	self.alpha() = 0;
	self.unknown_664() = 0;
	self.unknown_634() = -1;
	self.sound().set(::civ3::source_literals::str_mouseoverleft.ptr().as<int8_t>());
	for (uint32_t k = 0; k < 3; ++k) {
		self.state_fills()[k] = button_art(c)[0][k].get().as<SurfaceFrame>();
		self.unknown_63c()[k] = -1;
		for (uint32_t kind = 0; kind < 9; ++kind) self.piece_sprites()[kind][k] = button_art(c)[kind + 1][k].get().as<Sprite>();
		self.images()[k] = 0;
	}
	return self;
}

int32_t button_create(rc::Cpu& c, Button self, gaddr<const char> text, int32_t id, int32_t x, int32_t y,
                      int32_t width, int32_t height, gaddr<void> parent, uint32_t toggle) {
	self.control().form().window().reset(c);
	if (!parent) return Button::no_parent;
	const Control control = self.control();
	if (text) {
		control.text().set(copy_string(c, text).as<int8_t>());
		if (!control.text()) return Button::out_of_memory;
	}
	const uint32_t style = (toggle ? Button::toggle_style : 0) | Button::style | Button::made_style;
	if (const uint32_t error = direct<engine::window_create>(
	        c, control.form(), x, y, width, height, gaddr<const char>(nullptr), style, Window(c, parent.as<Window>()),
	        Window::none(c), engine::WindowFrameMetrics::none(c)))
		return static_cast<int32_t>(error);
	control.id() = id;
	const Surface surface = control.form().surface();
	set_text_styles(surface, c);
	const auto fonts = button_fonts(c);
	direct<engine::surface_set_font>(c, surface, *fonts[0], *fonts[1], *fonts[2], DrawingFont::none(c));
	self.control().form().window().open(c, 0);
	return Button::ok;
}

int32_t button_set_tooltip(rc::Cpu& c, Button self, gaddr<const char> text) {
	const Control control = self.control();
	if (control.tooltip()) {
		direct<crt::free>(c, gaddr<void>(control.tooltip().get()));
		control.tooltip().set(nullptr);
	}
	if (text) {
		control.tooltip().set(copy_string(c, text).as<int8_t>());
		if (!control.tooltip()) return Button::out_of_memory;
	}
	return Button::ok;
}

void button_destruct(rc::Cpu& c, Button self) {
	self.control().form().window().vtable() = CIV3_VTABLE(button_vtable);
	self.control().form().surface().vtable() = CIV3_VTABLE(button_part_vtable);
	direct<engine::button_destruct_members>(c, self);
	civ3::direct<civ3::ui::button_base_destruct>(c, self.control());
}

} // namespace civ3::ui

// The scalar deleting destructor (slot 0), and its surface part's thunk
// (slot 3 of the part's vtable, 0x274 into the button).
civ3::Button civ3::ui::button_delete(rc::Cpu& c, Button self, uint32_t flags) {
	direct<button_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}
CIV3_ADAPTER(button_delete, civ3::ui::button_delete);

civ3::Button civ3::ui::button_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<button_delete>(c, Form::from_surface(surface).as<Button>(), flags);
}
CIV3_ADAPTER(button_surface_delete, civ3::ui::button_surface_delete);

CIV3_ADAPTER(button_destruct, civ3::ui::button_destruct);
CIV3_ADAPTER(button_construct, civ3::ui::button_construct);
CIV3_ADAPTER(button_create, civ3::ui::button_create);
CIV3_ADAPTER(button_set_tooltip, civ3::ui::button_set_tooltip);
