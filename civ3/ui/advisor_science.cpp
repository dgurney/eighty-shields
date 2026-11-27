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
void show_arrows(S self) {
	const auto show = [&](Window arrow, bool shown) {
		if (shown)
			arrow.open(0);
		else
			arrow.close();
	};
	show(self.back_arrow().as<Window>(), self.first() != 0);
	show(self.next_arrow().as<Window>(), self.first() + 8 < self.count());
	self.form().window().refresh();
}

} // namespace

void science_advisor_click(Advisor self, int32_t x, int32_t y) { advisor_click(self, x, y); }

int32_t science_advisor_key(S self, int32_t, int32_t key) {
	const bool back = key == 0x25 || key == 0x64;
	if (!back && key != 0x27 && key != 0x66) return 0;
	if (!civ3::engine::window_shown((back ? self.back_arrow() : self.next_arrow()).as<civ3::Window>())) return 1;
	self.first() = static_cast<int16_t>(self.first() + (back ? -1 : 1));
	show_arrows(self);
	return 1;
}

void science_advisor_button(S self, int32_t id) {
	if (id != 0 && id != 1) return;
	self.first() = static_cast<int16_t>(self.first() + (id ? -1 : 1));
	show_arrows(self);
}

void science_advisor_reset(S self) {
	const Advisor base = self.as<Advisor>();
	const auto font = [&](uint32_t size, uint32_t style) { return civ3::ui::font_get(size, style); };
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
	self.arrow_places()[0] = form_width(form) - 0x19;
	self.arrow_places()[1] = form_height(form) - 0x1e;
	self.arrow_places()[2] = 0xa;
	self.arrow_places()[3] = form_height(form) - 0x1e;
	for (uint32_t k = 0; k < 2; ++k) {
		const Button arrow = self.arrows()[k];
		const gaddr<char> text = self.arrow_texts()[2 * k].ptr();
		button_create(arrow, gaddr<const char>(text), static_cast<int32_t>(k), self.arrow_places()[2 * k].get(), self.arrow_places()[2 * k + 1].get(), 0xf, 0x14, self.ptr(), 0u);
		civ3::engine::surface_set_font(arrow.control().form().surface(), civ3::DrawingFont(self.font().get()), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
		arrow.control().form().window().refresh();
		button_set_tooltip(arrow, self.arrow_texts()[2 * k + 1].ptr().as<const char>());
	}
}

// The advisors' base, its two arrows (0x1800) and its vtables; its lines
// of text empty (0x5b8, 14 of 0x104 bytes), the dwords at 0x25b4 none (6)
// and at 0x25cc clear (4), the words at 0x25dc clear and the 16 dwords at
// 0x25e0 none.
ScienceAdvisor science_advisor_construct(ScienceAdvisor self) {
	construct_advisor_base(self.as<Advisor>());
	crt::eh_vector_constructor_iterator(self.arrows().ptr(), Button::size, 2, code_of<&button_construct>(), code_of<&button_destruct>());
	set_form_vtables(self.form(), CIV3_VTABLE(science_advisor_vtable), CIV3_VTABLE(science_advisor_part_vtable));
	for (uint32_t k = 0; k < self.player_texts().count; ++k) self.player_texts()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < self.colors().count; ++k) self.colors()[k] = 0xffffffffu;
	for (uint32_t k = 0; k < self.arrow_places().count; ++k) self.arrow_places()[k] = 0;
	self.first() = 0;
	self.count() = 0;
	for (uint32_t k = 0; k < self.players().count; ++k) self.players()[k] = -1;
	return self;
}
void science_advisor_destruct(ScienceAdvisor self) {
	crt::eh_vector_destructor_iterator(self.arrows().ptr(), Button::size, 2, code_of<&button_destruct>());
	destruct_advisor_base(self.as<Advisor>());
}

S science_advisor_delete(S self, uint32_t flags) {
	science_advisor_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

S science_advisor_surface_delete(Surface surface, uint32_t flags) {
	return science_advisor_delete(Form::from_surface(surface).as<S>(), flags);
}

void science_advisor_draw(S self) {
	const Form form = self.form();
	const Surface surface = form.surface();
	const engine::WindowSurface jgl_surface = civ3::cast<engine::WindowSurface>(form.surface().jgl_surface().get());
	engine::form_clear(form, jgl_surface ? jgl_surface.clear_colour() : 0xffu);
	const int32_t width = (form_width(form) - 0x14) / 8;
	// Asked and not used.
	if (form.surface().jgl_surface()) ::civ3::JglSurface(form.surface().jgl_surface()).height();
	int32_t x = width + 9;
	for (int32_t column = 0; column < 7; ++column, x += width)
		for (int32_t twice = 0; twice < 2; ++twice) {
			const int32_t bottom = form_height(form) - 1;
			civ3::engine::surface_vline(surface, u32(x), 0, u32(bottom), self.colors()[0].get());
		}
	advisor_draw(self.as<Advisor>());
}

} // namespace civ3::ui

