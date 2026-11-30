// The science advisor's own slots (civ3/include/civ3/ui/advisor_science.h).

#include "civ3/engine/window_graphics.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"

namespace civ3::ui {

namespace {

using S = ScienceAdvisor;

// The arrows, as the page they show from: the one before unless it is the
// first, the next while players follow its eight.
void show_arrows(S* self) {
	const auto show = [&](Window* arrow, bool shown) {
		if (shown)
			arrow->open(0);
		else
			arrow->close();
	};
	show(static_cast<Window*>(self->back_arrow()), self->first != 0);
	show(static_cast<Window*>(self->next_arrow()), self->first + 8 < self->count);
	self->form()->refresh();
}

} // namespace
} // namespace civ3::ui

void civ3::ScienceAdvisor::click(int32_t x, int32_t y) { word_box_click(x, y); }

uint32_t civ3::ScienceAdvisor::key_down(uint32_t, int32_t key) {
	ScienceAdvisor* self = this;
	const bool back = key == 0x25 || key == 0x64;
	if (!back && key != 0x27 && key != 0x66) return 0;
	if (!civ3::engine::window_shown(static_cast<civ3::Window*>((back ? self->back_arrow() : self->next_arrow())))) return 1;
	self->first = static_cast<int16_t>(self->first + (back ? -1 : 1));
	ui::show_arrows(self);
	return 1;
}

void civ3::ScienceAdvisor::button(int32_t id) {
	ScienceAdvisor* self = this;
	if (id != 0 && id != 1) return;
	self->first = static_cast<int16_t>(self->first + (id ? -1 : 1));
	ui::show_arrows(self);
}

void civ3::ScienceAdvisor::advisor_screen_made() {
	ScienceAdvisor* self = this;
	Advisor* base = static_cast<Advisor*>(self);
	const auto font = [&](uint32_t size, uint32_t style) { return civ3::ui::font_get(size, style); };
	base->said_at = 0;
	base->faded_at = 0;
	base->fade = 0;
	base->fading = 0;
	self->font = font(8, 0);
	self->bold_font = font(0xc, 1);
	self->small_font = font(8, 4);
	// RGB555's: the original asks jgl's IsRGB565 (slot 0xb4) for each, which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	self->colors[0] = 0x800024a5u;
	self->colors[1] = 0x80000010u;
	self->colors[2] = 0x8000001fu;
	self->colors[3] = 0x80007c00u;
	self->colors[4] = 0x800024a5u;
	self->colors[5] = 0x80000000u;
	Form* form = self->form();
	self->arrow_places[0] = ui::form_width(form) - 0x19;
	self->arrow_places[1] = ui::form_height(form) - 0x1e;
	self->arrow_places[2] = 0xa;
	self->arrow_places[3] = ui::form_height(form) - 0x1e;
	for (uint32_t k = 0; k < 2; ++k) {
		Button* arrow = &self->arrows[k];
		char* const text = self->arrow_texts[static_cast<int32_t>(2 * k)].ptr();
		arrow->create_button(static_cast<const char*>(text), static_cast<int32_t>(k), self->arrow_places[static_cast<int32_t>(2 * k)], self->arrow_places[static_cast<int32_t>(2 * k + 1)], 0xf, 0x14, self, 0u);
		civ3::engine::surface_set_font(arrow, static_cast<civ3::DrawingFont*>(self->font), nullptr, nullptr, nullptr);
		arrow->refresh();
		arrow->set_tooltip(static_cast<const char*>(self->arrow_texts[static_cast<int32_t>(2 * k + 1)].ptr()));
	}
}

namespace civ3::ui {

// The advisors' base, its two arrows (0x1800) and its vtables; its lines
// of text empty (0x5b8, 14 of 0x104 bytes), the dwords at 0x25b4 none (6)
// and at 0x25cc clear (4), the words at 0x25dc clear and the 16 dwords at
// 0x25e0 none.
ScienceAdvisor* science_advisor_construct(ScienceAdvisor* self) {
	construct_advisor_base(static_cast<Advisor*>(self));
	crt::eh_vector_constructor_iterator(&self->arrows, Button::size, 2, &button_construct, &button_destruct);
	new (self->form()) civ3::ScienceAdvisor;
	for (uint32_t k = 0; k < std::size(self->player_texts); ++k) self->player_texts[k][0] = 0;
	for (uint32_t k = 0; k < std::size(self->colors); ++k) self->colors[k] = 0xffffffffu;
	for (uint32_t k = 0; k < std::size(self->arrow_places); ++k) self->arrow_places[k] = 0;
	self->first = 0;
	self->count = 0;
	for (uint32_t k = 0; k < std::size(self->players); ++k) self->players[k] = -1;
	return self;
}

} // namespace civ3::ui

void civ3::ScienceAdvisor::destruct() {
	ScienceAdvisor* self = this;
	crt::eh_vector_destructor_iterator(&self->arrows, Button::size, 2, &ui::button_destruct);
	ui::destruct_advisor_base(static_cast<Advisor*>(self));
}

void civ3::ScienceAdvisor::delete_instance(uint32_t a0) {
	ScienceAdvisor* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::ScienceAdvisor::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	reinterpret_cast<ScienceAdvisor*>(Form::from_surface(surface))->ScienceAdvisor::delete_instance(a0);
}

void civ3::ScienceAdvisor::paint() {
	ScienceAdvisor* self = this;
	Form* form = self->form();
	Surface* surface = form;
	engine::WindowSurface* jgl_surface = static_cast<engine::WindowSurface*>(form->jgl_surface);
	engine::form_clear(form, jgl_surface ? jgl_surface->get_clear_colour() : 0xffu);
	const int32_t width = (ui::form_width(form) - 0x14) / 8;
	// Asked and not used.
	if (form->jgl_surface) static_cast<::civ3::JglSurface*>(form->jgl_surface)->get_height();
	int32_t x = width + 9;
	for (int32_t column = 0; column < 7; ++column, x += width)
		for (int32_t twice = 0; twice < 2; ++twice) {
			const int32_t bottom = ui::form_height(form) - 1;
			civ3::engine::surface_vline(surface, static_cast<uint32_t>(x), 0, static_cast<uint32_t>(bottom), self->colors[0]);
		}
	static_cast<Advisor*>(self)->Advisor::paint();
}

