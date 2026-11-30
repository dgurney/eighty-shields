#include "civ3/source_literals.h"
#include "civ3/engine/state.h"
#include "civ3/ui/controls.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/window.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/state.h"
#include "civ3/text.h"

namespace civ3::ui {

namespace {

gaddr<char> copy_string(gaddr<const char> text) {
	const std::string_view source = cstr::view(chars(text));
	const gaddr<void> block = crt::malloc(static_cast<uint32_t>(source.size()) + 1);
	if (block) cstr::copy(chars(block.as<char>()), source);
	return block.as<char>();
}

void set_text_styles(Surface* s) {
	for (uint32_t k = 0; k < 3; ++k) {
		s->text_colors[k] = button_text_colors()[k];
		s->shadow_colors[k] = button_shadow_colors()[k];
		s->shadow_dx[k] = button_shadow_dx()[k];
		s->shadow_dy[k] = button_shadow_dy()[k];
	}
}

} // namespace

Button* button_construct(Button* self) {
	civ3::ui::control_construct(&self->control);
	self->control.form.window.vtable = CIV3_VTABLE(button_vtable);
	self->control.form.surface.vtable = CIV3_VTABLE(button_part_vtable);
	self->unknown_630 = 1000;
	self->control.unknown_578 = 0;
	self->control.unknown_574 = 0;
	self->alpha = 0;
	self->unknown_664 = 0;
	self->unknown_634 = -1;
	self->sound = ::civ3::source_literals::str_mouseoverleft.ptr().as<int8_t>();
	for (uint32_t k = 0; k < 3; ++k) {
		self->state_fills[k] = button_art().state_fills[k];
		self->unknown_63c[k] = -1;
		for (uint32_t kind = 0; kind < 9; ++kind) self->piece_sprites[kind][k] = button_art().piece_sprites[kind][k];
		self->images[k] = 0;
	}
	return self;
}

int32_t button_create(Button* self, gaddr<const char> text, int32_t id, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<void> parent, uint32_t toggle) {
	self->control.form.window.reset();
	if (!parent) return Button::no_parent;
	Control* control = &self->control;
	if (text) {
		control->text = copy_string(text).as<int8_t>();
		if (!control->text) return Button::out_of_memory;
	}
	const uint32_t style = (toggle ? Button::toggle_style : 0) | Button::style | Button::made_style;
	if (const uint32_t error = engine::window_create(&control->form, x, y, width, height, gaddr<const char>(nullptr), style, civ3::cast<Window*>(parent), nullptr, nullptr))
		return static_cast<int32_t>(error);
	control->id = id;
	Surface* surface = &control->form.surface;
	set_text_styles(surface);
	const auto fonts = button_fonts();
	engine::surface_set_font(surface, &*fonts[0], &*fonts[1], &*fonts[2], nullptr);
	self->control.form.window.open(0);
	return Button::ok;
}

int32_t button_set_tooltip(Button* self, gaddr<const char> text) {
	Control* control = &self->control;
	if (control->tooltip) {
		crt::free(gaddr<void>(control->tooltip));
		control->tooltip = nullptr;
	}
	if (text) {
		control->tooltip = copy_string(text).as<int8_t>();
		if (!control->tooltip) return Button::out_of_memory;
	}
	return Button::ok;
}

void button_destruct(Button* self) {
	self->control.form.window.vtable = CIV3_VTABLE(button_vtable);
	self->control.form.surface.vtable = CIV3_VTABLE(button_part_vtable);
	engine::button_destruct_members(self);
	civ3::ui::button_base_destruct(&self->control);
}

} // namespace civ3::ui

civ3::Button* civ3::ui::button_delete(Button* self, uint32_t flags) {
	button_destruct(self);
	if (flags & 1) crt::operator_delete(self);
	return self;
}
civ3::Button* civ3::ui::button_surface_delete(Surface* surface, uint32_t flags) {
	return button_delete(civ3::cast<Button*>(Form::from_surface(surface)), flags);
}
