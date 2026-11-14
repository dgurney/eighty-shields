// The science advisor's own slots (civ3/include/civ3/ui/advisor_science.h).

#include "civ3/ui/advisor_science.h"

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/screen_lifetimes.h"

CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_vline);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(window_shown);

namespace civ3::ui {

namespace {

using S = ScienceAdvisor;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The arrows, as the page they show from: the one before unless it is the
// first, the next while players follow its eight.
void show_arrows(rc::Cpu& c, S self) {
	const auto show = [&](uint32_t arrow, bool shown) {
		if (shown)
			call_virtual(c, arrow, Window::open, {0});
		else
			call_virtual(c, arrow, Window::close);
	};
	show(self.addr + S::back_arrow, self.first() != 0);
	show(self.addr + S::next_arrow, self.first() + 8 < self.count());
	call_virtual(c, self.addr, Window::refresh);
}

} // namespace

void science_advisor_click(rc::Cpu& c, Advisor self, int32_t x, int32_t y) { direct<advisor_click>(c, self, x, y); }

int32_t science_advisor_key(rc::Cpu& c, S self, int32_t, int32_t key) {
	const bool back = key == 0x25 || key == 0x64;
	if (!back && key != 0x27 && key != 0x66) return 0;
	if (!call_method(c, civ3_window_shown, self.addr + (back ? S::back_arrow : S::next_arrow))) return 1;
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
	const Advisor base(c, self.addr);
	const auto font = [&](uint32_t size, uint32_t style) { return call(c, civ3_font_get, {size, style, 0}); };
	const auto format = [&] { return call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4); };
	base.said_at() = 0;
	base.faded_at() = 0;
	base.fade() = 0;
	base.fading() = 0;
	self.font() = font(8, 0);
	self.bold_font() = font(0xc, 1);
	self.small_font() = font(8, 4);
	self.colors()[0] = format() == 1 ? 0x80004945u : 0x800024a5u;
	format();
	self.colors()[1] = 0x80000010u;
	format();
	self.colors()[2] = 0x8000001fu;
	self.colors()[3] = format() == 1 ? 0x8000f800u : 0x80007c00u;
	self.colors()[4] = format() == 1 ? 0x80004945u : 0x800024a5u;
	format();
	self.colors()[5] = 0x80000000u;
	const Form form = self.form();
	self.arrow_places()[0] = form_width(c, form) - 0x19;
	self.arrow_places()[1] = form_height(c, form) - 0x1e;
	self.arrow_places()[2] = 0xa;
	self.arrow_places()[3] = form_height(c, form) - 0x1e;
	for (uint32_t k = 0; k < 2; ++k) {
		const Button arrow(c, self.addr + S::next_arrow + k * Button::size);
		const uint32_t text = self.addr + offsetof(ScienceAdvisorLayout, arrow_texts) + k * 2 * 0x104;
		direct<button_create>(c, arrow, gaddr<const char>(text), static_cast<int32_t>(k), self.arrow_places()[2 * k].get(),
		                      self.arrow_places()[2 * k + 1].get(), 0xf, 0x14, gaddr<void>(self.addr), 0u);
		call_method(c, civ3_surface_set_font, arrow.addr + Form::surface_at, {self.font().get(), 0, 0, 0});
		call_virtual(c, arrow.addr, Window::refresh);
		direct<button_set_tooltip>(c, arrow, gaddr<const char>(text + 0x104));
	}
}

// The advisors' base, its two arrows (0x1800) and its vtables; its lines
// of text empty (0x5b8, 14 of 0x104 bytes), the dwords at 0x25b4 none (6)
// and at 0x25cc clear (4), the words at 0x25dc clear and the 16 dwords at
// 0x25e0 none.
ScienceAdvisor science_advisor_construct(rc::Cpu& c, ScienceAdvisor self) {
	const uint32_t a = self.addr;
	construct_advisor_base(c, a);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(a + 0x1800), Button::size, 2, entries::button_construct,
	                                            entries::button_destruct);
	set_form_vtables(c, a, globals::science_advisor_vtable, globals::science_advisor_part_vtable);
	for (uint32_t k = 0; k < 14; ++k) rc::wr8(c.mem, a + 0x5b8 + 0x104 * k, 0);
	for (uint32_t k = 0; k < 6; ++k) rc::wr32(c.mem, a + 0x25b4 + 4 * k, 0xffffffffu);
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, a + 0x25cc + 4 * k, 0);
	rc::wr16(c.mem, a + 0x25dc, 0);
	rc::wr16(c.mem, a + 0x25de, 0);
	for (uint32_t k = 0; k < 16; ++k) rc::wr32(c.mem, a + 0x25e0 + 4 * k, 0xffffffffu);
	return self;
}
void science_advisor_destruct(rc::Cpu& c, ScienceAdvisor self) {
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.addr + 0x1800), Button::size, 2, entries::button_destruct);
	destruct_advisor_base(c, self.addr);
}

S science_advisor_delete(rc::Cpu& c, S self, uint32_t flags) {
	direct<science_advisor_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

S science_advisor_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<science_advisor_delete>(c, S(c, surface - Form::surface_at), flags);
}

void science_advisor_draw(rc::Cpu& c, S self) {
	const Form form = self.form();
	const uint32_t surface = self.addr + Form::surface_at;
	const uint32_t jgl_surface = form.surface().jgl_surface();
	call_method(c, civ3_form_clear, self.addr, {jgl_surface ? call_virtual(c, jgl_surface, 0xc0) : 0xffu});
	const int32_t width = (form_width(c, form) - 0x14) / 8;
	// Asked and not used.
	if (form.surface().jgl_surface()) call_virtual(c, form.surface().jgl_surface(), 0xdc);
	int32_t x = width + 9;
	for (int32_t column = 0; column < 7; ++column, x += width)
		for (int32_t twice = 0; twice < 2; ++twice) {
			const int32_t bottom = form_height(c, form) - 1;
			call_method(c, civ3_surface_vline, surface, {u32(x), 0, u32(bottom), self.colors()[0].get()});
		}
	direct<advisor_draw>(c, Advisor(c, self.addr));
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
