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

char* copy_string(const char* text) {
	const std::string_view source = cstr::view(text);
	void* const block = crt::malloc(static_cast<uint32_t>(source.size()) + 1);
	if (block) cstr::copy((static_cast<char*>(block)), source);
	return static_cast<char*>(block);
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
	civ3::ui::control_construct(self);
	new (self) civ3::Button;
	self->unknown_630 = 1000;
	self->unknown_578 = 0;
	self->unknown_574 = 0;
	self->alpha = 0;
	self->unknown_664 = 0;
	self->unknown_634 = -1;
	self->sound = reinterpret_cast<int8_t*>(const_cast<char*>(::civ3::source_literals::str_mouseoverleft.ptr()));
	for (uint32_t k = 0; k < 3; ++k) {
		self->state_fills[k] = button_art().state_fills[k];
		self->unknown_63c[k] = -1;
		for (uint32_t kind = 0; kind < 9; ++kind) self->piece_sprites[kind][k] = button_art().piece_sprites[kind][k];
		self->images[k] = 0;
	}
	return self;
}

} // namespace civ3::ui

int32_t civ3::Button::create_button(const char* text, int32_t id, int32_t x, int32_t y, int32_t width, int32_t height, void* parent, uint32_t toggle) {
	Button* self = this;
	self->reset();
	if (!parent) return Button::no_parent;
	Control* control = self;
	if (text) {
		control->text = reinterpret_cast<int8_t*>(ui::copy_string(text));
		if (!control->text) return Button::out_of_memory;
	}
	const uint32_t style = (toggle ? Button::toggle_style : 0) | Button::style | Button::made_style;
	if (const uint32_t error = engine::window_create(control, x, y, width, height, static_cast<const char*>(nullptr), style, static_cast<Window*>(parent), nullptr, nullptr))
		return static_cast<int32_t>(error);
	control->id = id;
	Surface* surface = control;
	ui::set_text_styles(surface);
	const auto fonts = ui::button_fonts();
	engine::surface_set_font(surface, fonts[0], fonts[1], fonts[2], nullptr);
	self->open(0);
	return Button::ok;
}

int32_t civ3::Button::set_tooltip(const char* text) {
	Button* self = this;
	Control* control = self;
	if (control->tooltip) {
		crt::free(static_cast<void*>(control->tooltip));
		control->tooltip = nullptr;
	}
	if (text) {
		control->tooltip = reinterpret_cast<int8_t*>(ui::copy_string(text));
		if (!control->tooltip) return Button::out_of_memory;
	}
	return Button::ok;
}

namespace civ3::ui {

void button_destruct(Button* self) {
	new (self) civ3::Button;
	engine::button_destruct_members(self);
	static_cast<civ3::Button*>(self)->base_destruct();
}

} // namespace civ3::ui

void civ3::Button::delete_instance(uint32_t flags) {
	Button* self = this;
	ui::button_destruct(self);
	if (flags & 1) crt::operator_delete(self);
}
void civ3::Button::delete_owned(uint32_t flags) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<Button*>(Form::from_surface(surface))->Button::delete_instance(flags);
}
