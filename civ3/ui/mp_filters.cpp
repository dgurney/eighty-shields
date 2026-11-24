// The lobby's filters (civ3/include/civ3/ui/mp_filters.h).

#include "civ3/ui/mp_filters.h"

#include <array>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/name_list.h"

CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(picker_construct);
CIV3_HAND_WRITTEN(picker_destruct);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(gamespy_peer_think);
CIV3_HAND_WRITTEN(atexit);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

uint32_t length(const rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }

// The game's temporary string emptied and a label appended to it, as the
// originals copy one there.
uint32_t set_temp(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	rc::wr8(c.mem, globals::temp_str, 0);
	const uint32_t text = label(c, depth, offset);
	copy_str(c, globals::temp_str + length(c, globals::temp_str), text);
	return globals::temp_str;
}

// A box: its label, and its place among `boxes`, which the set-up stores
// out of the boxes' order (0x0047b8ba to 0x0047b9a5). The box of
// TypeFilters' first bit, "Turnless", has none: it is never drawn, and its
// place, between the second and the fourth box, takes the pointer and the
// click without a change (0x0047ced3, 0x0047d2d7).
struct BoxRow {
	uint32_t label;
	uint32_t rect;
};
constexpr uint32_t turnless = 2;
constexpr std::array<BoxRow, MpFilters::boxes_count> rows = {{
    {0xf4, 0},  // "Non-Empty Games"
    {0xf8, 1},  // "Non-Full Games"
    {0xfc, 4},  // "Turnless", not drawn
    {0x100, 3}, // "Simultaneous"
    {0x1ec, 2}, // "Turn Based"
    {0x18c, 5}, // "Open"
    {0xe0, 6},  // "Locked"
    {0xe4, 7},  // "Passworded"
    {0x194, 8}, // "Classic"
    {0x1a8, 9}, // "Elimination"
    {0x1ac, 10}, // "Regicide"
    {0x1b0, 11}, // "Mass Regicide"
    {0x1b4, 12}, // "Victory Point Scoring"
    {0x1b8, 13}, // "Capture the Princess"
    {0x19c, 14}, // "Scenario"
}};

UiRect box_rect(MpFilters self, uint32_t box) { return self.boxes()[rows[box].rect]; }

// The box under (x, y), the right and bottom edges in, or -1.
int32_t box_at(MpFilters self, int32_t x, int32_t y) {
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) {
		const UiRect r = box_rect(self, k);
		if (x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top()) return static_cast<int32_t>(k);
	}
	return -1;
}

// The bits of the boxes from `first`, `count` of them, as the ini key's and
// the global's.
uint32_t bits(MpFilters self, uint32_t first, uint32_t count) {
	uint32_t v = 0;
	for (uint32_t k = 0; k < count; ++k)
		if (self.checked()[first + k]) v |= 1u << k;
	return v;
}

void end(rc::Cpu& c, MpFilters self) {
	call_virtual(c, self.addr, Window::close_slot);
	call_virtual(c, self.addr, Window::end_modal_slot);
}

} // namespace

MpFilters mp_filters_construct(rc::Cpu& c, MpFilters self) {
	call_method(c, civ3_form_construct, self.addr);
	call_method(c, civ3_sprite_construct, self.background().addr);
	direct<button_construct>(c, self.ok_button());
	direct<button_construct>(c, self.cancel_button());
	const Picker picker = self.ping_picker();
	call_method(c, civ3_picker_construct, picker.addr);
	picker.vtable() = globals::mp_filters_picker_vtable;
	self.ping_picker_unknown() = 0;
	self.form().window().vtable() = globals::mp_filters_vtable;
	self.form().surface().vtable() = globals::mp_filters_surface_vtable;
	return self;
}

void mp_filters_destruct(rc::Cpu& c, MpFilters self) {
	self.form().window().vtable() = globals::mp_filters_vtable;
	self.form().surface().vtable() = globals::mp_filters_surface_vtable;
	const Picker picker = self.ping_picker();
	picker.vtable() = globals::mp_filters_picker_vtable;
	self.ping_picker_unknown() = 0;
	call_method(c, civ3_picker_destruct, picker.addr);
	destruct_popup_button<Inline::once>(c, 0, self.cancel_button());
	destruct_popup_button<Inline::once>(c, 0, self.ok_button());
	// The sprite's destructor, inlined: its vtable, then its release.
	self.background().vtable() = globals::sprite_vtable;
	call_method(c, civ3_sprite_release, self.background().addr);
	call_method(c, civ3_form_destruct, self.addr);
}

void mp_filters_load_background(rc::Cpu& c, MpFilters self) {
	// The surface the picture is read into, where the original's frame has
	// it; the calls go below it.
	constexpr uint32_t depth = 0x2cc;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const gaddr<char> path = direct_at<paths::scenario_resolve>(
	    c, depth, the_scenario(c), gaddr<const char>(globals::str_filters_background), true);
	method_at(c, depth, civ3_pcx_read, surface, {path.addr, 0, 0, 0x100, 2});
	// The whole surface: its jgl surface's height (slot 0xdc) and width
	// (0xd8), none without one.
	const uint32_t jgl = Surface(c, surface).jgl_surface();
	uint32_t height = 0, width = 0;
	if (jgl) {
		height = virtual_at(c, depth, jgl, jgl_surface::height);
		const uint32_t again = Surface(c, surface).jgl_surface();
		width = again ? virtual_at(c, depth, again, jgl_surface::width) : 0;
	}
	method_at(c, depth, civ3_sprite_from_surface, self.background().addr, {surface, 0, 0, width, height, 1, 1});
	method_at(c, depth, civ3_surface_release, surface);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void mp_filters_setup(rc::Cpu& c, MpFilters self) {
	const int32_t sw = Field<int32_t>(c.mem, globals::screen_width), sh = Field<int32_t>(c.mem, globals::screen_height);
	call_method(c, civ3_window_create, self.addr,
	            {u32((sw - 0x400) / 2), u32((sh - 0x300) / 2), 0x400, 0x300, 0, 0x20, globals::main_screen, 0, 0});
	// The boxes' places, by `boxes`' index: x 0xf8 to 0x1de, and 0xe pixels
	// high from each top.
	static constexpr std::array<int32_t, MpFilters::boxes_count> tops = {
	    0xb5, 0xcc, 0x13c, 0x124, 0x10c, 0x181, 0x198, 0x1af, 0x1f9, 0x211, 0x229, 0x240, 0x257, 0x26e, 0x285};
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) {
		const UiRect r = self.boxes()[k];
		r.left() = 0xf8;
		r.top() = tops[k];
		r.right() = 0x1de;
		r.bottom() = tops[k] + 0xe;
	}
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) self.checked()[k] = 0;
	self.hovered() = -1;
	const auto from = [&](uint32_t global, uint32_t first, uint32_t count) {
		const uint32_t v = rc::rd32(c.mem, global);
		for (uint32_t k = 0; k < count; ++k)
			if (v & (1u << k)) self.checked()[first + k] = 1;
	};
	from(globals::mp_filter_players, MpFilters::players_first, 2);
	from(globals::mp_filter_types, MpFilters::types_first, 3);
	from(globals::mp_filter_states, MpFilters::states_first, 3);
	from(globals::mp_filter_rules, MpFilters::rules_first, 7);
	self.ping() = Field<int32_t>(c.mem, globals::mp_filter_ping);
	// The picker's drop list emptied, its selection, top row and lines
	// none; then its choices, "< 200", "< 400" and "All".
	const Picker picker = self.ping_picker();
	const ListBox drop(c, picker.addr + Picker::drop_list_at);
	direct<name_list_clear>(c, drop.base().rows());
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	static constexpr std::array<uint32_t, 3> pings = {0xe8, 0xec, 0xf0};
	for (uint32_t k = 0; k < pings.size(); ++k)
		call_method(c, civ3_picker_add, picker.addr, {set_temp(c, 0, pings[k]), k});
	call_method(c, civ3_picker_create, picker.addr, {0xfb, 0x6f, 0x55, 0x56, self.addr, 0});
	self.ping_picker_unknown() = 0;
	call_method(c, civ3_picker_reset, picker.addr);
	// The buttons, OK (0) and Cancel (1), each of its sprites' size, with
	// its tooltip.
	const auto button = [&](Button b, int32_t id, int32_t x, uint32_t sprites, uint32_t tip, uint32_t text) {
		const Sprite first(c, sprites);
		direct<button_create>(c, b, gaddr<const char>(0), id, x, 0x2da, first.width().get(), first.height().get(),
		                      gaddr<void>(self.addr), 0u);
		for (uint32_t k = 0; k < 3; ++k) b.images()[k] = sprites + Sprite::size * k;
		rc::wr8(c.mem, tip, 0);
		copy_str(c, tip + length(c, tip), label(c, 0, text));
		direct<button_set_tooltip>(c, b, gaddr<const char>(tip));
		call_virtual(c, b.addr, Window::open_slot, {0});
		call_virtual(c, b.addr, Window::refresh_slot);
	};
	button(self.ok_button(), 0, 0x3c0, globals::ok_button_sprites, self.ok_tip().addr, labels::ok);
	button(self.cancel_button(), 1, 0x3de, globals::close_button_sprites, self.cancel_tip().addr, labels::cancel);
}

void mp_filters_run(rc::Cpu& c, MpFilters self) {
	direct<mp_filters_load_background>(c, self);
	direct<mp_filters_setup>(c, self);
	call_virtual(c, self.addr, Window::open_slot, {0});
	call_method(c, civ3_picker_select, self.ping_picker().addr, {u32(self.ping())});
	call(c, civ3_close_popups, {0});
	call_virtual(c, self.addr, Window::run_slot, {0, 0, 0});
	call_method(c, civ3_sprite_release, self.background().addr);
}

void mp_filters_apply(rc::Cpu& c, MpFilters self) {
	const uint32_t types = bits(self, MpFilters::types_first, 3);
	const uint32_t players = bits(self, MpFilters::players_first, 2);
	const uint32_t rules = bits(self, MpFilters::rules_first, 7);
	const uint32_t states = bits(self, MpFilters::states_first, 3);
	const int32_t ping = self.ping();
	direct<prefs::write_int>(c, gaddr<const char>(globals::str_type_filters), types, 1);
	direct<prefs::write_int>(c, gaddr<const char>(globals::str_player_filters), players, 1);
	direct<prefs::write_int>(c, gaddr<const char>(globals::str_rules_filters), rules, 1);
	direct<prefs::write_int>(c, gaddr<const char>(globals::str_state_filters), states, 1);
	direct<prefs::write_int>(c, gaddr<const char>(globals::str_ping_filters), u32(ping), 0);
	rc::wr32(c.mem, globals::mp_filter_players, players);
	rc::wr32(c.mem, globals::mp_filter_types, types);
	rc::wr32(c.mem, globals::mp_filter_rules, rules);
	rc::wr32(c.mem, globals::mp_filter_states, states);
	rc::wr32(c.mem, globals::mp_filter_ping, u32(ping));
}

void mp_filters_draw(rc::Cpu& c, MpFilters self) {
	call_method(c, civ3_sprite_draw, self.background().addr, {self.addr + Form::surface_at, 0, 0, 0});
	direct<mp_filters_draw_headings>(c, self);
	direct<mp_filters_draw_boxes>(c, self);
}

void mp_filters_draw_headings(rc::Cpu& c, MpFilters self) {
	const uint32_t surface = self.addr + Form::surface_at;
	call_method(c, civ3_surface_set_style0, surface, {0x80000000, u32(-1), 2, 2});
	call_method(c, civ3_surface_set_font, surface, {call(c, civ3_font_get, {0x18, 0, 0}), 0, 0, 0});
	call_virtual(c, self.ok_button().addr, Window::refresh_slot);
	call_virtual(c, self.cancel_button().addr, Window::refresh_slot);
	// "FILTERS", spread out and centred across the top.
	const uint32_t temp = set_temp(c, 0, 0xd8);
	call(c, civ3_text_spread, {temp, 0x104, 0x20, 2});
	call_method(c, civ3_surface_draw_text_centered, surface, {temp, 0, 0x1a, 0x400, length(c, temp)});
	// The headings: "HOST PERFORMANCE", "PLAYERS", "TYPE", "STATE" and
	// "MODE".
	static constexpr std::array<std::pair<uint32_t, int32_t>, 5> headings = {
	    {{0xdc, 0x55}, {0x12c, 0x9d}, {0x120, 0xf7}, {0x128, 0x16c}, {0x124, 0x1e3}}};
	for (const auto& [text, y] : headings) {
		set_temp(c, 0, text);
		call_method(c, civ3_surface_draw_text, surface, {temp, 100, u32(y), length(c, temp)});
	}
}

void mp_filters_draw_boxes(rc::Cpu& c, MpFilters self) {
	const uint32_t surface = self.addr + Form::surface_at;
	call_method(c, civ3_surface_set_font, surface, {call(c, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
	// The labels' colour by the display's format, which jgl's IsRGB565 says
	// is never 565 (civ3/engine/pcx.h, jgl_object): RGB555's.
	call_method(c, civ3_surface_set_style0, surface, {0x80007ff9u, u32(-1), 2, 2});
	for (uint32_t k = 0; k < MpFilters::boxes_count; ++k) {
		if (k == turnless) continue;
		const uint32_t temp = set_temp(c, 0, rows[k].label);
		// The box's sprite: under the pointer, checked or not.
		const uint32_t sprite = self.hovered() == static_cast<int32_t>(k) ? globals::check_box_sprites + Sprite::size
		                        : self.checked()[k]                     ? globals::check_box_sprites + 2 * Sprite::size
		                                                                : globals::check_box_sprites;
		const UiRect r = box_rect(self, k);
		call_method(c, civ3_sprite_draw, sprite, {surface, u32(r.left()), u32(r.top()), 0});
		call_method(c, civ3_surface_draw_text, surface, {temp, u32(r.left() + 0x16), u32(r.top()), length(c, temp)});
	}
}

void mp_filters_on_mouse_move(rc::Cpu& c, MpFilters self, int32_t x, int32_t y) {
	const int32_t box = box_at(self, x, y);
	if (box == static_cast<int32_t>(turnless)) return;
	if (self.hovered() == box) return;
	self.hovered() = box;
	if (box != -1 && call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {globals::str_mouseoverleft});
	call_virtual(c, self.addr, Window::refresh_slot);
}

void mp_filters_on_left_click(rc::Cpu& c, MpFilters self, int32_t x, int32_t y) {
	const int32_t box = box_at(self, x, y);
	if (box == -1) return;
	if (box != static_cast<int32_t>(turnless)) {
		Field<uint8_t> checked = self.checked()[u32(box)];
		checked = checked.get() == 0;
	}
	call(c, civ3_play_sound_effect, {0xd});
	call_virtual(c, self.addr, Window::refresh_slot);
}

int32_t mp_filters_on_key(rc::Cpu& c, MpFilters self, int32_t unused, int32_t key) {
	(void)unused;
	if (key == 0x1b || key == 0xd) {
		if (key == 0xd) direct<mp_filters_apply>(c, self);
		end(c, self);
	}
	return 1;
}

void mp_filters_on_button(rc::Cpu& c, MpFilters self, int32_t id) {
	if (id != 0 && id != 1) return;
	if (id == 0) direct<mp_filters_apply>(c, self);
	call_virtual(c, self.addr, Window::close_slot);
	call(c, civ3_play_sound_effect, {u32(id)});
	call_virtual(c, self.addr, Window::end_modal_slot);
}

int32_t mp_filters_ping_chosen(rc::Cpu& c, Picker self) {
	(void)self;
	call(c, civ3_play_sound_effect, {0x1b});
	const MpFilters filters(c, globals::mp_filters);
	const int32_t chosen = filters.ping_picker().chosen();
	if (chosen != filters.ping()) filters.ping() = chosen;
	return chosen;
}

int32_t mp_filters_poll(rc::Cpu& c, MpFilters self) {
	(void)self;
	if (const uint32_t peer = rc::rd32(c.mem, globals::gamespy_peer)) call(c, civ3_gamespy_peer_think, {peer});
	return 1;
}

uint32_t mp_filters_delete(rc::Cpu& c, MpFilters self, int32_t flags) {
	direct<mp_filters_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t mp_filters_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<mp_filters_delete>(c, MpFilters(c, surface - Form::surface_at), flags);
}

int32_t mp_filters_static_initialize(rc::Cpu& c) {
	direct<mp_filters_construct>(c, MpFilters(c, globals::mp_filters));
	return static_cast<int32_t>(call(c, civ3_atexit, {entries::mp_filters_static_destroy}));
}

void mp_filters_static_destroy(rc::Cpu& c) { direct<mp_filters_destruct>(c, MpFilters(c, globals::mp_filters)); }

} // namespace civ3::ui

CIV3_ADAPTER(mp_filters_construct, civ3::ui::mp_filters_construct);
CIV3_ADAPTER(mp_filters_destruct, civ3::ui::mp_filters_destruct);
CIV3_ADAPTER(mp_filters_load_background, civ3::ui::mp_filters_load_background);
CIV3_ADAPTER(mp_filters_setup, civ3::ui::mp_filters_setup);
CIV3_ADAPTER(mp_filters_run, civ3::ui::mp_filters_run);
CIV3_ADAPTER(mp_filters_apply, civ3::ui::mp_filters_apply);
CIV3_ADAPTER(mp_filters_draw, civ3::ui::mp_filters_draw);
CIV3_ADAPTER(mp_filters_draw_headings, civ3::ui::mp_filters_draw_headings);
CIV3_ADAPTER(mp_filters_draw_boxes, civ3::ui::mp_filters_draw_boxes);
CIV3_ADAPTER(mp_filters_on_mouse_move, civ3::ui::mp_filters_on_mouse_move);
CIV3_ADAPTER(mp_filters_on_left_click, civ3::ui::mp_filters_on_left_click);
CIV3_ADAPTER(mp_filters_on_key, civ3::ui::mp_filters_on_key);
CIV3_ADAPTER(mp_filters_on_button, civ3::ui::mp_filters_on_button);
CIV3_ADAPTER(mp_filters_poll, civ3::ui::mp_filters_poll);
CIV3_ADAPTER(mp_filters_ping_chosen, civ3::ui::mp_filters_ping_chosen);
CIV3_ADAPTER(mp_filters_delete, civ3::ui::mp_filters_delete);
CIV3_ADAPTER(mp_filters_delete_from_surface, civ3::ui::mp_filters_delete_from_surface);
CIV3_ADAPTER(mp_filters_static_initialize, civ3::ui::mp_filters_static_initialize);
CIV3_ADAPTER(mp_filters_static_destroy, civ3::ui::mp_filters_static_destroy);

