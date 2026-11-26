// The science advisor's own slots (civ3/include/civ3/ui/advisor_science.h).

#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/ui/advisor_science.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/ui/controls.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/code.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"


namespace civ3::ui {

namespace {

using S = ScienceAdvisor;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The arrows, as the page they show from: the one before unless it is the
// first, the next while players follow its eight.
void show_arrows(rc::Cpu& c, S self) {
	const auto show = [&](Window arrow, bool shown) {
		if (shown)
			arrow.open(c, 0);
		else
			arrow.close(c);
	};
	show(self.back_arrow().as<Window>(), self.first() != 0);
	show(self.next_arrow().as<Window>(), self.first() + 8 < self.count());
	self.form().window().refresh(c);
}

} // namespace

void science_advisor_click(rc::Cpu& c, Advisor self, int32_t x, int32_t y) { direct<advisor_click>(c, self, x, y); }

int32_t science_advisor_key(rc::Cpu& c, S self, int32_t, int32_t key) {
	const bool back = key == 0x25 || key == 0x64;
	if (!back && key != 0x27 && key != 0x66) return 0;
	if (!civ3::direct<civ3::engine::window_shown>(c,
		(back ? self.back_arrow() : self.next_arrow()).as<civ3::Window>())) return 1;
	self.first() = static_cast<int16_t>(self.first() + (back ? -1 : 1));
	show_arrows(c, self);
	return 1;
}

void science_advisor_button(rc::Cpu& c, S self, int32_t id) {
	if (id != 0 && id != 1) return;
	self.first() = static_cast<int16_t>(self.first() + (id ? -1 : 1));
	show_arrows(c, self);
}

void science_advisor_reset(rc::Cpu& c, S self) {
	const Advisor base = self.as<Advisor>();
	const auto font = [&](uint32_t size, uint32_t style) { return civ3::ui::font_get_at(c, 0, size, style, 0); };
	base.said_at() = 0;
	base.faded_at() = 0;
	base.fade() = 0;
	base.fading() = 0;
	self.font() = font(8, 0);
	self.bold_font() = font(0xc, 1);
	self.small_font() = font(8, 4);
	// RGB555's: the original asks jgl's IsRGB565 (slot 0xb4) for each, which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	self.colors()[0] = 0x800024a5u;
	self.colors()[1] = 0x80000010u;
	self.colors()[2] = 0x8000001fu;
	self.colors()[3] = 0x80007c00u;
	self.colors()[4] = 0x800024a5u;
	self.colors()[5] = 0x80000000u;
	const Form form = self.form();
	self.arrow_places()[0] = form_width(c, form) - 0x19;
	self.arrow_places()[1] = form_height(c, form) - 0x1e;
	self.arrow_places()[2] = 0xa;
	self.arrow_places()[3] = form_height(c, form) - 0x1e;
	for (uint32_t k = 0; k < 2; ++k) {
		const Button arrow = self.arrows()[k];
		const gaddr<char> text = self.arrow_texts()[2 * k].ptr();
		direct<button_create>(c, arrow, gaddr<const char>(text), static_cast<int32_t>(k), self.arrow_places()[2 * k].get(),
		                      self.arrow_places()[2 * k + 1].get(), 0xf, 0x14, self.ptr(), 0u);
		civ3::direct<civ3::engine::surface_set_font>(c, arrow.control().form().surface(),
			civ3::DrawingFont(c, self.font().get()), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c),
			civ3::DrawingFont::none(c));
		arrow.control().form().window().refresh(c);
		direct<button_set_tooltip>(c, arrow, self.arrow_texts()[2 * k + 1].ptr().as<const char>());
	}
}

// The advisors' base, its two arrows (0x1800) and its vtables; its lines
// of text empty (0x5b8, 14 of 0x104 bytes), the dwords at 0x25b4 none (6)
// and at 0x25cc clear (4), the words at 0x25dc clear and the 16 dwords at
// 0x25e0 none.
ScienceAdvisor science_advisor_construct(rc::Cpu& c, ScienceAdvisor self) {
	construct_advisor_base(c, self.as<Advisor>());
	direct<crt::eh_vector_constructor_iterator>(c, self.arrows().ptr(), Button::size, 2, code_of<&button_construct>(),
	                                            code_of<&button_destruct>());
	set_form_vtables(self.form(), CIV3_VTABLE(science_advisor_vtable), CIV3_VTABLE(science_advisor_part_vtable));
	for (uint32_t k = 0; k < self.player_texts().count; ++k) self.player_texts()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < self.colors().count; ++k) self.colors()[k] = 0xffffffffu;
	for (uint32_t k = 0; k < self.arrow_places().count; ++k) self.arrow_places()[k] = 0;
	self.first() = 0;
	self.count() = 0;
	for (uint32_t k = 0; k < self.players().count; ++k) self.players()[k] = -1;
	return self;
}
void science_advisor_destruct(rc::Cpu& c, ScienceAdvisor self) {
	direct<crt::eh_vector_destructor_iterator>(c, self.arrows().ptr(), Button::size, 2, code_of<&button_destruct>());
	destruct_advisor_base(c, self.as<Advisor>());
}

S science_advisor_delete(rc::Cpu& c, S self, uint32_t flags) {
	direct<science_advisor_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

S science_advisor_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<science_advisor_delete>(c, Form::from_surface(surface).as<S>(), flags);
}

void science_advisor_draw(rc::Cpu& c, S self) {
	const Form form = self.form();
	const Surface surface = form.surface();
	const engine::WindowSurface jgl_surface = civ3::cast<engine::WindowSurface>(c, form.surface().jgl_surface().get());
	direct<engine::form_clear>(c, form, jgl_surface ? jgl_surface.clear_colour(c) : 0xffu);
	const int32_t width = (form_width(c, form) - 0x14) / 8;
	// Asked and not used.
	if (form.surface().jgl_surface()) ::civ3::JglSurface(c, form.surface().jgl_surface()).height(c);
	int32_t x = width + 9;
	for (int32_t column = 0; column < 7; ++column, x += width)
		for (int32_t twice = 0; twice < 2; ++twice) {
			const int32_t bottom = form_height(c, form) - 1;
			civ3::direct<civ3::engine::surface_vline>(c, surface, u32(x), 0, u32(bottom),
				self.colors()[0].get());
		}
	direct<advisor_draw>(c, self.as<Advisor>());
}

} // namespace civ3::ui

CIV3_ADAPTER(science_advisor_click, civ3::ui::science_advisor_click);
CIV3_ADAPTER(science_advisor_key, civ3::ui::science_advisor_key);
CIV3_ADAPTER(science_advisor_button, civ3::ui::science_advisor_button);
CIV3_ADAPTER(science_advisor_reset, civ3::ui::science_advisor_reset);
CIV3_ADAPTER(science_advisor_construct, civ3::ui::science_advisor_construct);
CIV3_ADAPTER(science_advisor_destruct, civ3::ui::science_advisor_destruct);
CIV3_ADAPTER(science_advisor_delete, civ3::ui::science_advisor_delete);
CIV3_ADAPTER(science_advisor_surface_delete, civ3::ui::science_advisor_surface_delete);
CIV3_ADAPTER(science_advisor_draw, civ3::ui::science_advisor_draw);
