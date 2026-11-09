// The screens' start-up (civ3/include/civ3/ui/screens_start_up.h).

#include "civ3/ui/screens_start_up.h"

#include <cstring>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/text_field.h"

CIV3_RECOMPILED(font_get);
CIV3_RECOMPILED(scroll_bar_defaults_small);
CIV3_RECOMPILED(map_renderer_set_map);
CIV3_RECOMPILED(aerial_view_release);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_set_host);
CIV3_HAND_WRITTEN(window_show);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(popup_set_owner);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(text_field_create);
CIV3_HAND_WRITTEN(text_field_set_limit);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The screen's size, as the scenario's run set it (1024 by 768 and up);
// the original reads the globals afresh at each use.
int32_t the_screen_width(rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_width)); }
int32_t the_screen_height(rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_height)); }

// Where a screen of 1024 by 768 starts on the screen, as the original
// halves the margin (toward zero).
int32_t left_margin(rc::Cpu& c) { return (the_screen_width(c) - 0x400) / 2; }
int32_t top_margin(rc::Cpu& c) { return (the_screen_height(c) - 0x300) / 2; }

// jgl's colours: whether they are RGB565 (else RGB555), which the original
// asks before each colour it picks.
bool rgb565(rc::Cpu& c) { return call_virtual(c, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565) == 1; }
uint32_t by_format(rc::Cpu& c, uint32_t c565, uint32_t c555) { return rgb565(c) ? c565 : c555; }

// window_create's flags of a window drawn in its parent [guess], and of the
// main screen's child form.
constexpr uint32_t child_flags = 0x1000020, main_child_flags = 0x1000022;
// The jgl surface's slot that gives the colour a form is cleared with
// [what: not known], and the one cleared with where it has none.
constexpr uint32_t jgl_clear_color = 0xc0, no_clear_color = 0xff;

} // namespace

void main_screen_init(rc::Cpu& c, MainScreen self) {
	self.scroll_speed() = direct<prefs::read_int>(c, gaddr<const char>(globals::str_scroll_speed), 1, 0);
	call_method(c, civ3_window_create, self.addr, {0, 0, u32(the_screen_width(c)), u32(the_screen_height(c)), 0, 0, 0, 0, 0});
	call(c, civ3_window_set_host, {self.addr});
	call(c, civ3_window_show, {self.addr});
	rc::wr32(c.mem, globals::popup_parent, self.addr);
	call(c, civ3_popup_set_owner, {self.addr, 0, 0, u32(the_screen_width(c)), u32(the_screen_height(c))});
	call_virtual(c, self.addr, Window::open, {Window::no_paint});
	call_method(c, civ3_opengl_init, globals::opengl_renderer, {self.addr + Form::surface_at});
	const Form child = self.child_form();
	call_method(c, civ3_window_create, child.addr,
	            {0, 0, u32(the_screen_width(c)), u32(the_screen_height(c)), 0, main_child_flags, self.addr, 0, 0});
	const uint32_t jgl_surface = child.surface().jgl_surface();
	call_method(c, civ3_form_clear, child.addr, {jgl_surface ? call_virtual(c, jgl_surface, jgl_clear_color) : no_clear_color});
	call_virtual(c, child.addr, Window::open, {0});
	// The original asks jgl twice, the first answer unused.
	rgb565(c);
	call_method(c, civ3_surface_set_style0, child.surface().addr, {by_format(c, 0x8000ffff, 0x80007fff), 0x80000000, 2, 2});
	direct<animator_init>(c, Animator(c, self.addr + MainScreen::animator_at));
}

void animator_init(rc::Cpu& c, Animator self) {
	call_import(c, imports::QueryPerformanceFrequency, {self.frequency().addr});
}

void advisors_init(rc::Cpu& c, AdvisorsForm self) {
	call_method(c, civ3_window_create, self.addr,
	            {u32(left_margin(c)), u32(top_margin(c)), 0x400, 0x300, 0, 0x20, globals::main_screen, 0, 0});
	self.tip().bytes()[0] = 0;
	self.hovered() = -1;
	self.plain_font() = call(c, civ3_font_get, {10, 0, 0});
	self.bold_font() = call(c, civ3_font_get, {10, 1, 0});
	self.area_left() = left_margin(c);
	self.area_top() = top_margin(c);
	self.area_right() = self.area_left() + 0x400;
	self.area_bottom() = self.area_top() + 0x300;
	// Its six screens (the constructor leaves the last two places empty)
	// take its place, as children of the form.
	for (uint32_t k = 0; k < 8; ++k) {
		const uint32_t screen = self.screens()[k];
		if (!screen) continue;
		call_method(c, civ3_window_set_rect, screen, {self.area_left().addr, 0, 0x1000000, self.addr, 0, 0});
		call_virtual(c, screen, AdvisorsForm::screen_made);
	}
	self.mood() = 0;
}

void palace_view_init(rc::Cpu& c, PalaceView self) {
	for (uint32_t k = 0; k < 5; ++k) {
		self.unknown_3140()[k] = 0;
		self.unknown_3428()[k] = 0;
		self.unknown_3414()[k] = 0;
	}
	self.unknown_340c() = 0;
	// Each palace as palace_reset (0x0057cd70) resets it.
	for (uint32_t p = 0; p < Palace::count; ++p) {
		const Palace palace = the_palaces(c)[p];
		palace.unknown_1c() = 0;
		for (uint32_t k = 0; k < 32; ++k) palace.parts()[k] = -1;
		palace.unknown_a4() = 0;
		palace.unknown_ac() = 0;
		palace.unknown_a8() = 0;
	}
	self.unknown_343c() = 0;
	self.unknown_3410() = -1;
	self.unknown_3440() = -1;
}

bool demographics_init(rc::Cpu&, Demographics self) {
	for (uint32_t k = 0; k < 25; ++k) self.labels()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 5; ++k) self.best_cities()[k] = -1;
	// -1.0, as the original stores its bits.
	for (uint32_t k = 0; k < Demographics::statistic_count; ++k) {
		rc::wr32(self.mem, self.values()[k].addr, 0xbf800000);
		self.ranks()[k] = -1;
	}
	self.background() = 0;
	return true;
}

void aerial_view_init(rc::Cpu& c, AerialView self) {
	const int32_t box[4] = {0x3cc, 0xf, 0x3f0, 0x35};
	for (uint32_t k = 0; k < 4; ++k) self.box()[k] = box[k];
	for (uint32_t k = 0; k < 0xf; ++k) self.sprites_17c8()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) self.sprites_1804()[k] = 0;
	for (uint32_t k = 0; k < 6; ++k) {
		self.unknown_1d48()[k] = 0;
		self.unknown_1d70()[k] = 0;
		if (k < 4) {
			self.unknown_1d60()[k] = 0;
			self.unknown_1d88()[k] = 0;
		}
	}
	for (uint32_t k = 0; k < 8; ++k) {
		self.unknown_1d98()[k] = 0;
		self.unknown_1db8()[k] = 0;
	}
	// The first half of each array of 0x9e sprites, which the release below
	// deletes whole.
	for (uint32_t k = 0; k < 0x4f; ++k) {
		self.sprites_1278()[k] = 0;
		self.sprites_14f0()[k] = 0;
		self.unknown_f60()[k] = 0;
		self.unknown_1000()[k] = -6;
	}
	for (uint32_t k = 0; k < 0xc; ++k) {
		self.sprites_1768()[k] = 0;
		self.sprites_1798()[k] = 0;
	}
	for (uint32_t k = 0; k < 0xe; ++k) self.sprites_1810()[k] = 0;
	self.unknown_294c() = 4;
	self.unknown_2548() = 0;
	self.unknown_254c() = 0;
	self.unknown_2550() = -1;
	call_method(c, civ3_aerial_view_release, self.addr);
	for (uint32_t k = 0; k < 0xdd; ++k) self.unknown_1dd8()[k] = -8;
	for (uint32_t k = 0; k < 0xff; ++k) self.unknown_214c()[k] = -1;
}

void city_form_init(rc::Cpu& c, CityForm self) {
	// The background's surface, where the original's frame has it; the
	// calls go below it.
	constexpr uint32_t depth = 0x2d4;
	const Surface surface(c, c.esp - 0x2c4);
	method_at(c, depth, civ3_surface_construct, surface.addr);
	const int32_t left = left_margin(c), top = top_margin(c);
	method_at(c, depth, civ3_window_create, self.addr,
	          {0, 0, u32(the_screen_width(c)), u32(the_screen_height(c)), 0, child_flags, globals::main_screen, 0, 0});
	virtual_at(c, depth, self.addr, Window::close);
	self.hover_row() = -1;
	self.cursor_set() = 0;
	call_at(c, depth, civ3_scroll_bar_defaults_small);
	const ScrollBar units = self.units_scroll_bar();
	method_at(c, depth, civ3_scroll_bar_create, units.addr, {u32(left + 0x176), u32(top + 0x2ce), 0x184, 10, self.addr, 0, 0});
	// Its 0x5dc, which the scroll bar's layout counts among its colours.
	units.colors()[1] = globals::list_bar_sprite;
	virtual_at(c, depth, units.addr, Window::close);
	self.unknown_96ac() = 0;
	self.unknown_19d4()[2] = -1;
	self.unknown_19d4()[3] = -1;
	self.unknown_19d4()[0] = -1;
	self.unknown_19d4()[1] = -1;
	method_at(c, depth, civ3_surface_init, surface.addr, {u32(the_screen_width(c)), u32(the_screen_height(c)), 0, 1, 0, 0});
	const gaddr<char> path =
		direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(globals::str_art_city_background), true);
	const uint32_t kept = self.paths()[1].addr;
	// The background read anew where its path differs from the one kept,
	// whose copy is the original's inlined strcpy.
	if (!crt::same_ignoring_case(c, path.addr, kept)) {
		std::memmove(ptr(c, kept), ptr(c, path.addr), std::strlen(ptr(c, path.addr)) + 1);
		method_at(c, depth, civ3_pcx_read, surface.addr, {path.addr, 0, 0, 0x100, 2});
		// Its size, none without a jgl surface; the original reads the jgl
		// surface again before the width.
		uint32_t width = 0, height = 0;
		if (surface.jgl_surface()) {
			height = call_virtual(c, surface.jgl_surface(), jgl_surface::height);
			if (surface.jgl_surface()) width = call_virtual(c, surface.jgl_surface(), jgl_surface::width);
		}
		method_at(c, depth, civ3_sprite_from_surface, self.background().addr, {surface.addr, 0, 0, width, height, 1, 1});
	}
	// The boxes, placed from where the background's top left is on the
	// screen with the background in its middle.
	const Sprite bg = self.background();
	const auto origin = [&] {
		return std::pair{(the_screen_width(c) - bg.width()) / 2, (the_screen_height(c) - bg.height()) / 2};
	};
	const auto box = [](auto b, int32_t l, int32_t t, int32_t r, int32_t bottom) {
		b[0] = l;
		b[1] = t;
		b[2] = r;
		b[3] = bottom;
	};
	const auto [x, y] = origin();
	const auto boxes_681c = self.boxes_681c();
	box(boxes_681c[9], x, y + 0x5c, x + 0x3ff, y + 0x1fc);
	method_at(c, depth, civ3_surface_release, surface.addr);
	// The citizens' row, as wide as the city's size up to 15 and one more:
	// 1 with no city, which its constructor leaves (0x00416691) and
	// the start-up has.
	{
		const auto [cx, cy] = origin();
		int32_t places = 1;
		if (const City city{c, self.city()}) {
			const int32_t size = city.population().size();
			places = (size > 0xf ? 0xf : size) + 1;
		}
		const int32_t left_end = cx - places * 0x19 + 0x200;
		box(self.citizens_box(), left_end, cy + 0x1b1, left_end + (places * 5 + 10) * 10, cy + 0x1e3);
	}
	box(boxes_681c[6], x, y + 0x1e8, x + 0x400, y + 0x1fc);
	box(boxes_681c[7], x, y + 0x5c, x + 0x400, y + 0x74);
	box(boxes_681c[0], x + 2, y + 0x200, x + 0x98, y + 0x304);
	box(boxes_681c[1], x + 0x9b, y + 0x20a, x + 0x114, y + 1);
	box(boxes_681c[2], x + 0x2c6, y + 1, x + 0x346, y + 0x58);
	const auto boxes_66cc = self.boxes_66cc();
	box(boxes_66cc[0], x + 0x11a, y + 0x1fe, x + 0x341, y + 0x23a);
	box(boxes_66cc[1], x + 0x11a, y + 0x168, x + 0x37f, y + 0x168);
	box(self.surplus_box(), x + 0x217, y + 0x23a, x + 0x303, y + 0x24e);
	box(self.eaten_box(), x + 0x120, y + 0x23a, x + 0x1f8, y + 0x24e);
	const auto boxes_670c = self.boxes_670c();
	box(boxes_670c[0], x + 0x11a, y + 0x25e, x + 0x2be, y + 0x300);
	box(boxes_670c[1], x + 0x1e4, y + 0x26d, x + 0x2a2, y + 0x281);
	box(boxes_670c[2], x + 0x1e4, y + 0x28c, x + 0x2a2, y + 0x2a0);
	box(boxes_670c[3], x + 0x1e4, y + 0x2ad, x + 0x2a2, y + 0x2c1);
	box(boxes_670c[4], x + 0x12a, y + 0x28d, x + 0x1be, y + 0x2a9);
	box(boxes_670c[5], x + 0x303, y + 0x243, x + 0x384, y + 0x2f8);
	box(boxes_670c[6], x + 0x387, y + 0x26d, x + 0x400, y + 0x300);
	box(boxes_681c[3], x + 0x127, y + 0x2cb, x + 0x300, y + 0x300);
	box(boxes_681c[4], x + 0x8e, y + 0x2d6, x + 0x118, y + 0x300);
	box(boxes_681c[5], x, y + 0x1fc, x + 0x400, y + 0x300);
	box(boxes_681c[8], x + 0x32e, y + 0x80, x + 0x3f9, y + 0x1e8);
	const Form queue = self.queue_window();
	method_at(c, depth, civ3_window_set_rect, queue.addr, {boxes_681c[8].addr, 0, 0xa0, self.addr, 0, 0});
	// The original passes the window's surface after a test of the window's
	// address for null, which the global screen's never is.
	method_at(c, depth, civ3_sprite_draw, self.unknown_64f0().addr, {queue.addr + Form::surface_at, u32(x), u32(y), 0});
	self.unknown_19c4() = 1;
	method_at(c, depth, civ3_surface_destruct, surface.addr);
}

void diplomacy_form_init(rc::Cpu& c, DiplomacyForm self) {
	call_method(c, civ3_window_create, self.addr,
	            {0, 0, u32(the_screen_width(c)), u32(the_screen_height(c)), 0, child_flags, globals::main_screen, 0, 0});
	const RegionMap boxes = self.boxes();
	direct<region_map_reset>(c, boxes, 16u);
	// The boxes by id: x, y, width and height.
	static constexpr int32_t at[16][4] = {
		{0x16e, 0x2d1, 0x61, 0x18}, {0x1cf, 0x2d1, 0x61, 0x18}, {0x230, 0x2d1, 0x61, 0x18}, {0x2e7, 0x236, 0x1a, 0x18},
		{0x2e7, 0x24e, 0x1a, 0x18}, {0x105, 0x236, 0x1a, 0x18}, {0x105, 0x24e, 0x1a, 0x18}, {0x13c, 0x1cc, 0x192, 0x50},
		{0x119, 0x1dc, 0x1a, 0x18}, {0x119, 0x1f4, 0x1a, 0x18}, {0x2d6, 0x1dc, 0x1a, 0x18}, {0x2d6, 0x1f4, 0x1a, 0x18},
		{0x352, 0, 0xb6, 0x6b},     {0x32f, 0x6c, 0xc1, 0x5c},  {0x220, 0x294, 0x55, 0x18}, {0x27a, 0x294, 0x55, 0x18},
	};
	for (int32_t k = 0; k < 16; ++k) {
		const int32_t* p = at[k];
		direct<region_map_add>(c, boxes, k, 0, p[0], p[1], p[2], p[3], gaddr<const char>(0));
	}
	call_method(c, civ3_surface_init, self.leader_surface().addr, {0xc8, 0xf0, 0, 1, 0, 0});
	const TextField chat(c, self.addr + DiplomacyForm::chat_at);
	call_method(c, civ3_text_field_create, chat.addr, {0x130, 0x188, 0x1a8, 0x18, self.addr, 0});
	direct<text_field_set_text>(c, chat, gaddr<int8_t>(globals::str_none));
	call_method(c, civ3_text_field_set_limit, chat.addr, {0x104});
	const uint32_t chat_surface = chat.addr + TextField::surface_at;
	chat.background() = static_cast<int32_t>(by_format(c, 0x8000ffbb, 0x80007fdb));
	rgb565(c);
	call_method(c, civ3_surface_set_style0, chat_surface, {0x80000000, 0xffffffff, 2, 2});
	chat.frame_dark() = static_cast<int32_t>(by_format(c, 0x8000ad72, 0x800056b2));
	chat.frame_light() = static_cast<int32_t>(by_format(c, 0x8000ad72, 0x800056b2));
	rgb565(c);
	chat.selected_text() = static_cast<int32_t>(0x80000000);
	chat.selected_background() = static_cast<int32_t>(by_format(c, 0x8000b676, 0x80005b36));
	call_virtual(c, chat.addr, Window::set_focus, {1});
	chat.padding() = 4;
	call_method(c, civ3_surface_set_font, chat_surface, {call(c, civ3_font_get, {0x10, 0, 0}), 0, 0, 0});
	// The tables of the cities' and the units' items, made anew; the
	// original deletes the old ones, which its start-up never has.
	const auto table = [&](auto at, uint32_t size) {
		if (at.get()) direct<crt::operator_delete>(c, gaddr<void>(at.get()));
		at.set(direct<crt::operator_new>(c, size).addr);
		for (uint32_t k = 0; k < size; k += 0xc) rc::wr32(c.mem, at.get() + k, 0xffffffff);
	};
	table(self.items()[DiplomacyForm::cities], 0x1800);
	table(self.items()[DiplomacyForm::units], 0x18000);
}

void advisor_words_init(rc::Cpu&, AdvisorWords self) {
	self.diplomacy_words().bytes()[0] = 0;
	self.kind() = 0;
	for (uint32_t k = 0; k < 6; ++k) {
		self.words()[k].bytes()[0] = 0;
		self.said()[k] = 0;
	}
}

void map_renderer_init(rc::Cpu& c, MapRenderer self, int32_t left, int32_t top, int32_t width, int32_t height, Map map) {
	call_method(c, civ3_surface_init, self.addr, {u32(width), u32(height), 0x10, 1, 0, 0});
	self.area_left() = left;
	self.area_top() = top;
	self.area_right() = left + width;
	self.area_bottom() = top + height;
	call_method(c, civ3_map_renderer_set_map, self.addr, {map.addr});
	self.unknown_3e94() = 0;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_init, civ3::ui::main_screen_init);
CIV3_ADAPTER(animator_init, civ3::ui::animator_init);
CIV3_ADAPTER(advisors_init, civ3::ui::advisors_init);
CIV3_ADAPTER(palace_view_init, civ3::ui::palace_view_init);
CIV3_ADAPTER(demographics_init, civ3::ui::demographics_init);
CIV3_ADAPTER(aerial_view_init, civ3::ui::aerial_view_init);
CIV3_ADAPTER(city_form_init, civ3::ui::city_form_init);
CIV3_ADAPTER(diplomacy_form_init, civ3::ui::diplomacy_form_init);
CIV3_ADAPTER(advisor_words_init, civ3::ui::advisor_words_init);
CIV3_ADAPTER(map_renderer_init, civ3::ui::map_renderer_init);
