// The military advisor's input, its menus and its making
// (civ3/include/civ3/ui/advisor_military.h).

#include "platform/input.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_military_text.h"
#include "civ3/ui/advisors_form.h"

CIV3_HAND_WRITTEN(advisor_click);
CIV3_HAND_WRITTEN(advisor_mouse_move);
CIV3_HAND_WRITTEN(advisors_hover_tabs);
CIV3_HAND_WRITTEN(city_zoom_to);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(civilopedia_open);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(context_menu_add_item);
CIV3_HAND_WRITTEN(context_menu_chosen);
CIV3_HAND_WRITTEN(context_menu_construct);
CIV3_HAND_WRITTEN(context_menu_destruct);
CIV3_HAND_WRITTEN(context_menu_make_window);
CIV3_HAND_WRITTEN(context_menu_open);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(main_screen_confirm_disband);
CIV3_HAND_WRITTEN(main_screen_production_menu);
CIV3_HAND_WRITTEN(military_advisor_hit);
CIV3_RECOMPILED(mp_send_unit_command);
CIV3_RECOMPILED(mp_unit_wake);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_HAND_WRITTEN(region_map_add);
CIV3_HAND_WRITTEN(region_map_at);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(unit_attack_strength);
CIV3_HAND_WRITTEN(unit_can_perform_command);
CIV3_HAND_WRITTEN(unit_containing_army);
CIV3_HAND_WRITTEN(unit_defence_strength);
CIV3_HAND_WRITTEN(unit_disband);
CIV3_HAND_WRITTEN(unit_has_ability);
CIV3_HAND_WRITTEN(unit_is_leader);
CIV3_HAND_WRITTEN(unit_max_move_points);
CIV3_HAND_WRITTEN(int_vector_construct);
CIV3_HAND_WRITTEN(int_vector_destruct);
CIV3_HAND_WRITTEN(unit_row_make);
CIV3_HAND_WRITTEN(unit_row_reset);
CIV3_HAND_WRITTEN(unit_rows_erase);
CIV3_HAND_WRITTEN(unit_rows_reset);
CIV3_HAND_WRITTEN(unit_rows_resize);
CIV3_HAND_WRITTEN(unit_select);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_HAND_WRITTEN(unit_upgrade);
CIV3_HAND_WRITTEN(unit_upgrade_cost);
CIV3_HAND_WRITTEN(unit_upgrade_type);
CIV3_HAND_WRITTEN(window_close);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);

namespace civ3::ui {

using namespace military;

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t i32(rc::Cpu& c, uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); }

// A menu's chosen item's value, or -1 for no item; `menu` is its frame's
// place.
int32_t chosen_value(rc::Cpu& c, uint32_t depth, uint32_t menu) {
	const int32_t i = static_cast<int32_t>(method_at(c, depth, civ3_context_menu_chosen, menu));
	return i >= 0 && i < 0x100 ? i32(c, menu + 0x580 + 0x1c * u32(i)) : -1;
}

// The two lists' next list starts anew: their rows, as many as the types,
// from a new row, with `make` to make the temporary one (`row`, of the frame).
void reset_table(rc::Cpu& c, uint32_t depth, uint32_t rows, uint32_t row, bool clear_only, uint32_t allocator) {
	rc::wr32(c.mem, rows + 0x14, 0);
	rc::wr32(c.mem, rows + 0x18, ~0u);
	if (clear_only)
		direct_at<unit_rows_clear>(c, depth, rows);
	else
		method_at(c, depth, civ3_unit_rows_erase, rows, {rc::rd32(c.mem, rows + 4), rc::rd32(c.mem, rows + 8)});
	uint32_t made = row;
	if (allocator) {
		method_at(c, depth, civ3_int_vector_construct, row, {allocator});
		method_at(c, depth, civ3_unit_row_reset, row);
	} else {
		made = method_at(c, depth, civ3_unit_row_make, row);
	}
	method_at(c, depth, civ3_unit_rows_resize, rows, {rc::rd32(c.mem, globals::scenario_unit_type_count), made});
	method_at(c, depth, civ3_int_vector_destruct, row);
	rc::wr8(c.mem, rows + 0x10, 0);
}

void close_advisors(rc::Cpu& c, uint32_t depth) {
	const uint32_t form = globals::advisors;
	if (method_at(c, depth, civ3_window_shown, form) && direct_at<advisors_can_close>(c, depth, AdvisorsForm(c, form))) {
		virtual_at(c, depth, form, 0x114);
		method_at(c, depth, civ3_window_close, form);
	}
}

void center_on(rc::Cpu& c, uint32_t depth, uint32_t unit) {
	method_at(c, depth, civ3_main_screen_center_on, globals::main_screen, {rc::rd32(c.mem, unit + 0x24), rc::rd32(c.mem, unit + 0x28), 0, 0, 0});
}

void hide_list_bars(rc::Cpu& c, uint32_t depth, uint32_t self) {
	for (uint32_t k = 0; k < 6; ++k) {
		virtual_at(c, depth, self + 0x150e4 + k * 0x13c0, 8);
		virtual_at(c, depth, self + 0x1c764 + k * 0x13c0, 8);
	}
}

// What a wheel's step does to a value within 0 and its limit: a step up
// lowers it. Whether it changed.
bool wheel_value(rc::Cpu& c, uint32_t self, uint32_t at, uint32_t limit_at, int32_t delta) {
	const int32_t v = i32(c, self + at);
	if (delta > 0) {
		if (v <= 0) return false;
		rc::wr32(c.mem, self + at, u32(v - 1));
		return true;
	}
	if (delta == 0 || v >= i32(c, self + limit_at)) return false;
	rc::wr32(c.mem, self + at, u32(v + 1));
	return true;
}

void reset_row_scrolls(rc::Cpu& c, uint32_t self) {
	for (const uint32_t at : {0x3cd8u, 0x3cf0u, 0x3d08u, 0x3d20u})
		for (uint32_t k = 0; k < 6; ++k) rc::wr32(c.mem, self + at + 4 * k, 0);
}

} // namespace

void military_advisor_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	method_at(c, depth, civ3_tooltip_hide, self);
	const uint32_t key = civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10);
	const auto shown = [&](uint32_t bar) { return method_at(c, depth, civ3_window_shown, self + bar) != 0; };
	const auto refresh = [&] { virtual_at(c, depth, self, Window::refresh); };
	const bool left = x < 0x200;
	// Without shift, the list's page, where its bars show it has one.
	if (!((key >> 8) & 0xff)) {
		const bool paged = left ? shown(0x101e4) || shown(0x12964) : shown(0x115a4) || shown(0x13d24);
		if (paged) {
			if (!left && i32(c, self + 0x35c4) == -1) return;
			const bool cities = rc::rd8(c.mem, self + (left ? 0x35f2 : 0x35f3)) != 0;
			const uint32_t page = left ? (cities ? 0x35d8 : 0x35c8) : (cities ? 0x35dc : 0x35cc);
			const uint32_t limit = left ? (cities ? 0x28ce4 : 0x28cec) : (cities ? 0x28ce8 : 0x28cf0);
			if (wheel_value(c, self, page, limit, delta <= 0 ? -1 : 1)) {
				reset_row_scrolls(c, self);
				refresh();
			}
			return;
		}
	}
	if (!left && i32(c, self + 0x35c4) == -1) return;
	// Else the row under the pointer's scroll, among all eight rectangles.
	const uint32_t rects = self + (left ? 0xfd58 : 0xfe78);
	const uint32_t scrolls = left ? 0x3cd8 : 0x3cf0, limits = left ? 0x28cf4 : 0x28d0c;
	for (uint32_t k = 0; k < 8; ++k) {
		const uint32_t r = rects + 16 * k;
		if (x < i32(c, r) || x > i32(c, r + 8) || y > i32(c, r + 0xc) || y < i32(c, r + 4)) continue;
		const bool cities = rc::rd8(c.mem, self + (left ? 0x35f2 : 0x35f3)) != 0;
		const uint32_t at = scrolls + 4 * k + (cities ? 0 : 0x30);
		if (wheel_value(c, self, at, limits + 4 * k, delta)) refresh();
	}
	// Or a bottom panel's.
	const bool in_y = y <= 0x2bc && y >= 0x28a;
	const int32_t first = left ? 0x86 : 0x24c, middle = left ? 0x13e : 0x304, end = left ? 0x1e6 : 0x3ac;
	const uint32_t page = left ? 0x3d38 : 0x3d40, range = left ? 0x28d24 : 0x28d2c;
	if (x >= first && x <= middle && in_y) {
		if (wheel_value(c, self, page, range, delta)) refresh();
	} else if (x >= middle && x <= end && in_y) {
		if (wheel_value(c, self, page + 4, range + 4, delta)) refresh();
	}
}

void military_advisor_mouse_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// What the region and the hit test leave, where the original's frame has
	// them.
	constexpr uint32_t depth = 0x1c;
	const uint32_t unit_at = c.esp - 0xc, city_at = c.esp - 8, region_at = c.esp - 4;
	Field<int32_t> pointed(c.mem, self + 0x35f4), lit(c.mem, self + 0x35f8), area(c.mem, self + 0x5b4);
	const auto refresh = [&] { virtual_at(c, depth, self, Window::refresh); };
	const auto sound = [&](uint32_t name) {
		if (call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {name});
	};
	const auto pointer_cursor = [&] {
		if ((the_game(c).preferences() & 0x80000) && !rc::rd8(c.mem, self + 0x28d34)) {
			method_at(c, depth, civ3_window_set_cursor_image, self,
			          {globals::city_cursor, rc::rd32(c.mem, globals::city_cursor_x), rc::rd32(c.mem, globals::city_cursor_y)});
			rc::wr8(c.mem, self + 0x28d34, 1);
		}
	};
	const auto tab = [&](uint32_t chooser, bool when, int32_t which) {
		if ((rc::rd8(c.mem, self + chooser) != 0) != when) return;
		pointed = which;
		area = -1;
		if (lit.get() != which) {
			lit = which;
			refresh();
		}
	};
	method_at(c, depth, civ3_advisor_mouse_move, self, {u32(x), u32(y)});
	pointed = -1;
	// The original leaves the unit and the city at 0 before its calls.
	rc::wr32(c.mem, unit_at, 0);
	rc::wr32(c.mem, city_at, 0);
	const bool hit = static_cast<int32_t>(method_at(c, depth, civ3_region_map_at, self + 0x100a8, {u32(x), u32(y), region_at, 0})) != -1;
	// The original reads its local even where the map found no region and
	// left it unset (docs/re/departures.md, "The military advisor's cursor").
	const int32_t region = hit ? i32(c, region_at) : -1;
	if (hit) {
		switch (static_cast<uint32_t>(region)) {
		case 0: tab(0x35f2, false, 0); break;
		case 1: tab(0x35f2, true, 1); break;
		case 2: tab(0x35f3, false, 2); break;
		case 3: tab(0x35f3, true, 3); break;
		case 4: {
			const bool was = rc::rd8(c.mem, self + 0x35f1) == 1;
			rc::wr8(c.mem, self + 0x35f0, 1);
			area = -1;
			if (was) return;
			rc::wr8(c.mem, self + 0x35f1, 1);
			refresh();
			if (rc::rd8(c.mem, self + 0x35f0)) sound(globals::str_mouseoverleft);
			return;
		}
		case 6:
			pointer_cursor();
			if (area.get() == 1) return;
			area = 1;
			sound(globals::str_mouseoverleftright);
			return;
		case 7:
			pointer_cursor();
			if (area.get() == 2) return;
			area = 2;
			sound(globals::str_mouseoverleft);
			return;
		default: break;
		}
	}
	if (pointed.get() != lit.get()) {
		lit = pointed.get();
		refresh();
		if (pointed.get() != -1) sound(globals::str_mouseoverleft);
	}
	const bool over = rc::rd8(c.mem, self + 0x35f1) != 0;
	rc::wr8(c.mem, self + 0x35f0, 0);
	if (over) {
		rc::wr8(c.mem, self + 0x35f1, 0);
		refresh();
		if (rc::rd8(c.mem, self + 0x35f0)) sound(globals::str_mouseoverleft);
	}
	if (region != 6 && region != 7 && rc::rd8(c.mem, self + 0x28d34)) {
		method_at(c, depth, civ3_window_set_cursor, self, {0x7f00});
		rc::wr8(c.mem, self + 0x28d34, 0);
	}
	method_at(c, depth, civ3_military_advisor_hit, self, {u32(x), u32(y), unit_at, city_at});
	const uint32_t unit = rc::rd32(c.mem, unit_at), city = rc::rd32(c.mem, city_at);
	if (rc::rd32(c.mem, self + 0x35b4) != unit || rc::rd32(c.mem, self + 0x35bc) != city) {
		const int32_t who = unit ? i32(c, unit + 0x34) : city ? static_cast<int32_t>(rc::rd8(c.mem, city + 0x28)) : -1;
		if (unit || city) {
			sound(who == me(c) ? globals::str_mouseoverleftright : globals::str_mouseoverright);
			area = -1;
		}
		rc::wr32(c.mem, self + 0x35b4, unit);
		rc::wr32(c.mem, self + 0x35bc, city);
		refresh();
	}
	method_at(c, depth, civ3_advisors_hover_tabs, globals::advisors, {u32(x), u32(y)});
}

void military_advisor_choose_player(rc::Cpu& c, uint32_t self) {
	// The menu, where the original's frame has it.
	constexpr uint32_t depth = 0x21e4;
	const uint32_t menu = c.esp - 0x21c0;
	const int32_t saved = i32(c, self + 0x28d38);
	const int32_t across = (i32(c, globals::screen_width) - 0x400) / 2, down = (i32(c, globals::screen_height) - 0x300) / 2;
	method_at(c, depth, civ3_context_menu_construct, menu);
	rc::wr32(c.mem, self + 0x28d38, 4);
	virtual_at(c, depth, self, Window::refresh);
	method_at(c, depth, civ3_context_menu_make_window, menu, {0});
	int32_t count = 0;
	for (int32_t p = 1; p < 32; ++p) {
		if (!(the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) || p == me(c)) continue;
		if (!(player(c, me(c)).contact()[u32(p)] & 1)) {
			if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) continue;
			Game game = the_game(c);
			if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() &= ~0x0cu;
			if ((game.debug_bits() & 4) != 4) continue;
		}
		text_clear(c);
		text_add(c, self + 0x904);
		text_add(c, globals::str_space);
		text_add(c, globals::str_colon_short);
		text_add(c, globals::str_space);
		text_add(c, method_at(c, depth, civ3_player_civ_formal_name, player(c, p).addr));
		method_at(c, depth, civ3_context_menu_add_item, menu, {u32(p), temp, 0, 0});
		++count;
	}
	if (count) {
		method_at(c, depth, civ3_context_menu_open, menu,
		          {rc::rd32(c.mem, self + 0x10000) + u32(across), rc::rd32(c.mem, self + 0xfffc) + u32(down), 0});
		if (chosen_value(c, depth, menu) >= 0) rc::wr32(c.mem, self + 0x35c4, u32(chosen_value(c, depth, menu)));
	}
	rc::wr32(c.mem, self + 0x28d38, u32(saved));
	method_at(c, depth, civ3_context_menu_destruct, menu);
}

void military_advisor_unit_menu(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, uint32_t unit) {
	// The menu, its place and a row with its allocator's byte, where the
	// original's frame has them.
	constexpr uint32_t depth = 0x224c;
	const uint32_t base = c.esp - depth;
	const uint32_t allocator = base + 0x13, row = base + 0x14, at_y = base + 0x30, at_x = base + 0x34, menu = base + 0x8c;
	rc::wr32(c.mem, at_y, u32(y));
	rc::wr32(c.mem, at_x, u32(x));
	method_at(c, depth, civ3_context_menu_construct, menu);
	method_at(c, depth, civ3_context_menu_make_window, menu, {0});
	if (unit) {
		const Unit u(c, unit);
		const auto can = [&](uint32_t command) { return static_cast<uint8_t>(method_at(c, depth, civ3_unit_can_perform_command, unit, {command})) != 0; };
		const auto type_field = [&](uint32_t o) { return rc::rd32(c.mem, rc::rd32(c.mem, globals::scenario_unit_types) + u32(u.type()) * 0x138 + o); };
		const uint32_t type_name = rc::rd32(c.mem, globals::scenario_unit_types) + u32(u.type()) * 0x138 + 8;
		if (u.owner() == me(c) && !method_at(c, depth, civ3_unit_containing_army, unit)) {
			text_clear(c);
			const uint32_t labels = rc::rd32(c.mem, globals::text_labels);
			text_add(c, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {rc::rd32(c.mem, labels + (i32(c, unit + 0x64) == 1 ? 0x400 : 0x3fc))}));
			text_add(c, globals::str_space);
			text_add(c, rc::rd8(c.mem, unit + 0x74) ? unit + 0x74 : type_name);
			text_add(c, globals::str_space);
			text_add(c, globals::str_space);
			text_add_number(c, static_cast<int32_t>(method_at(c, depth, civ3_unit_attack_strength, unit)));
			if (static_cast<int32_t>(type_field(0x48)) > 0) {
				text_add(c, globals::str_open_paren);
				text_add_number(c, static_cast<int32_t>(type_field(0x48)));
				text_add(c, globals::str_close_paren);
			}
			text_add(c, globals::str_dot);
			text_add_number(c, static_cast<int32_t>(method_at(c, depth, civ3_unit_defence_strength, unit)));
			text_add(c, globals::str_dot);
			const int32_t rate = i32(c, globals::scenario_road_movement_rate), used = i32(c, unit + 0x50);
			const int32_t max = static_cast<int32_t>(method_at(c, depth, civ3_unit_max_move_points, unit));
			const int32_t left = static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {u32(max - used), 0, 0x270f}));
			if (rate == 0) divide_error(c, "military_advisor_unit_menu");
			text_add_number(c, (left + rate - 1) / rate);
			text_add(c, globals::str_slash);
			const int32_t rate2 = i32(c, globals::scenario_road_movement_rate);
			const int32_t most = static_cast<int32_t>(method_at(c, depth, civ3_unit_max_move_points, unit));
			if (rate2 == 0) divide_error(c, "military_advisor_unit_menu");
			text_add_number(c, most / rate2);
			method_at(c, depth, civ3_context_menu_add_item, menu, {0, temp, 0, 0});
			if (can(8)) method_at(c, depth, civ3_context_menu_add_item, menu, {2, self + 0x1638, 0, 0});
			if (i32(c, unit + 0x64) != 1 && can(4)) method_at(c, depth, civ3_context_menu_add_item, menu, {1, self + 0x173c, 0, 0});
			if (can(0x10000100)) {
				text_clear(c);
				text_add(c, self + 0x1840);
				text_add(c, globals::str_space);
				const uint32_t upgrade = method_at(c, depth, civ3_unit_upgrade_type, unit);
				text_add(c, rc::rd32(c.mem, globals::scenario_unit_types) + upgrade * 0x138 + 8);
				text_add(c, globals::str_space);
				text_add(c, self + 0x1944);
				text_add_number(c, static_cast<int32_t>(method_at(c, depth, civ3_unit_upgrade_cost, unit)));
				text_add(c, globals::str_space);
				text_add(c, self + 0x1a48);
				text_add(c, self + 0x1b4c);
				method_at(c, depth, civ3_context_menu_add_item, menu, {3, temp, 0, 0});
			}
		}
		text_clear(c);
		text_add(c, self + 0x2678);
		text_add(c, globals::str_space);
		text_add(c, rc::rd32(c.mem, globals::scenario_unit_types) + u32(u.type()) * 0x138 + 8);
		method_at(c, depth, civ3_context_menu_add_item, menu, {8, temp, 0, 0});
	}
	method_at(c, depth, civ3_window_to_screen, self, {at_x, at_y});
	method_at(c, depth, civ3_context_menu_open, menu, {rc::rd32(c.mem, at_x), rc::rd32(c.mem, at_y), 0});
	const auto reset_lists = [&](bool upgraded, bool clear_second, bool refresh) {
		rc::wr32(c.mem, self + 0x5f4, 0);
		rc::wr32(c.mem, self + 0x5f0, 0);
		const uint32_t with = upgraded ? allocator : 0;
		reset_table(c, depth, self + 0x5b8, row, false, with);
		reset_table(c, depth, self + 0x5d4, row, clear_second, with);
		if (refresh) virtual_at(c, depth, self, Window::refresh);
	};
	const int32_t chosen = static_cast<int32_t>(method_at(c, depth, civ3_context_menu_chosen, menu));
	const int32_t action = chosen >= 0 && chosen < 0x100 ? i32(c, menu + 0x580 + 0x1c * u32(chosen)) : -1;
	const auto mp = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const auto send = [&](uint32_t command) {
		method_at(c, depth, civ3_mp_send_unit_command, globals::mp_object, {rc::rd32(c.mem, unit + 0x20), command});
	};
	switch (action) {
	case 0:
		close_advisors(c, depth);
		if (mp()) {
			method_at(c, depth, civ3_mp_unit_wake, globals::mp_object, {unit});
		} else {
			method_at(c, depth, civ3_unit_select, unit);
			center_on(c, depth, unit);
		}
		break;
	case 1:
		if (mp()) {
			send(4);
		} else {
			method_at(c, depth, civ3_unit_set_state, unit, {1});
			virtual_at(c, depth, self, Window::refresh);
		}
		break;
	case 2:
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_confirm_disband, globals::main_screen, {unit}))) break;
		if (mp()) {
			send(8);
			reset_lists(false, false, false);
		} else {
			method_at(c, depth, civ3_unit_disband, unit);
			reset_lists(false, true, true);
		}
		break;
	case 3:
		if (mp()) {
			send(0x10000100);
			reset_lists(true, false, false);
		} else {
			method_at(c, depth, civ3_unit_upgrade, unit, {0});
			reset_lists(true, false, true);
		}
		break;
	case 8:
		if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_ability, unit, {0x13}))) {
			method_at(c, depth, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_leaders, 1});
		} else {
			const uint32_t link = method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {rc::rd32(c.mem, unit + 0x40), 9});
			method_at(c, depth, civ3_civilopedia_show_entry, globals::civilopedia, {link, 1});
		}
		break;
	default: break;
	}
	method_at(c, depth, civ3_context_menu_destruct, menu);
}

void military_advisor_right_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// The hit's unit and city, where the original's frame has them, and the
	// region in `y`'s slot, which it pops.
	constexpr uint32_t depth = 0x14;
	const uint32_t unit_at = c.esp - 8, city_at = c.esp - 4, region_at = c.esp + 8;
	rc::wr32(c.mem, unit_at, 0);
	rc::wr32(c.mem, city_at, 0);
	method_at(c, depth, civ3_military_advisor_hit, self, {u32(x), u32(y), unit_at, city_at});
	if (static_cast<int32_t>(method_at(c, depth, civ3_region_map_at, self + 0x100a8, {u32(x), u32(y), region_at, 0})) != -1) {
		const int32_t region = i32(c, region_at);
		if (region == 6) {
			const uint32_t link = method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {u32(player(c, me(c)).government()), 4});
			method_at(c, depth, civ3_civilopedia_show_entry, globals::civilopedia, {link, 1});
		} else if (region == 7 && !rc::rd32(c.mem, unit_at)) {
			method_at(c, depth, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_leaders, 1});
		}
	}
	if (const uint32_t unit = rc::rd32(c.mem, unit_at)) {
		direct_at<military_advisor_unit_menu>(c, depth, self, x, y, unit);
	} else if (const uint32_t city = rc::rd32(c.mem, city_at); city && rc::rd8(c.mem, city + 0x28) == me(c)) {
		method_at(c, depth, civ3_main_screen_production_menu, globals::main_screen, {city, u32(x), u32(y)});
	}
}

void military_advisor_left_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// The hit's unit and city and the region, as in the right click.
	constexpr uint32_t depth = 0x18;
	const uint32_t unit_at = c.esp - 8, city_at = c.esp - 4, region_at = c.esp + 8;
	rc::wr32(c.mem, unit_at, 0);
	rc::wr32(c.mem, city_at, 0);
	method_at(c, depth, civ3_advisor_click, self, {u32(x), u32(y)});
	const auto refresh = [&] { virtual_at(c, depth, self, Window::refresh); };
	const auto field = [&](uint32_t at) { return i32(c, self + at); };
	// The leaders' panel: the map centred on each of the player's leaders.
	if (x >= field(0x10018) && x <= field(0x10020) && y <= field(0x10024) && y >= field(0x1001c)) {
		const IdList units = the_unit_list(c);
		for (int32_t id = 0; id <= units.last(); ++id) {
			const uint32_t u = units.object(id);
			if (!u || !static_cast<uint8_t>(method_at(c, depth, civ3_unit_is_leader, u)) || Unit(c, u).owner() != me(c)) continue;
			close_advisors(c, depth);
			center_on(c, depth, u);
		}
		return;
	}
	const auto tab_sound = [&] {
		call_at(c, depth, civ3_play_sound_effect, {0x1a});
		hide_list_bars(c, depth, self);
		refresh();
	};
	const auto reset_lists = [&] {
		rc::wr32(c.mem, self + 0x5f4, 0);
		rc::wr32(c.mem, self + 0x5f0, 0);
		method_at(c, depth, civ3_unit_rows_reset, self + 0x5b8);
		method_at(c, depth, civ3_unit_rows_reset, self + 0x5d4);
	};
	if (static_cast<int32_t>(method_at(c, depth, civ3_region_map_at, self + 0x100a8, {u32(x), u32(y), region_at, 0})) != -1) {
		switch (static_cast<uint32_t>(i32(c, region_at))) {
		case 0:
			if (rc::rd8(c.mem, self + 0x35f2)) return;
			rc::wr8(c.mem, self + 0x35f2, 1);
			tab_sound();
			return;
		case 1:
			if (!rc::rd8(c.mem, self + 0x35f2)) return;
			rc::wr8(c.mem, self + 0x35f2, 0);
			reset_lists();
			tab_sound();
			return;
		case 2:
			if (rc::rd8(c.mem, self + 0x35f3)) return;
			rc::wr8(c.mem, self + 0x35f3, 1);
			reset_lists();
			tab_sound();
			return;
		case 3:
			if (!rc::rd8(c.mem, self + 0x35f3)) return;
			rc::wr8(c.mem, self + 0x35f3, 0);
			tab_sound();
			return;
		case 4:
			direct_at<military_advisor_choose_player>(c, depth, self);
			rc::wr32(c.mem, self + 0x35dc, 0);
			rc::wr32(c.mem, self + 0x35cc, 0);
			for (uint32_t k = 0; k < 6; ++k) {
				virtual_at(c, depth, self + 0x1c764 + k * 0x13c0, 8);
				rc::wr32(c.mem, self + 0x3cf0 + 4 * k, 0);
				rc::wr32(c.mem, self + 0x3d20 + 4 * k, 0);
			}
			hide_list_bars(c, depth, self);
			refresh();
			return;
		default: return;
		}
	}
	method_at(c, depth, civ3_military_advisor_hit, self, {u32(x), u32(y), unit_at, city_at});
	const uint32_t unit = rc::rd32(c.mem, unit_at);
	if (unit) {
		const int32_t owner = i32(c, unit + 0x34);
		if (owner == me(c) || debug_bit(c, depth, 8) || (player(c, me(c)).contact()[u32(owner)] & Player::military_map)) {
			close_advisors(c, depth);
			center_on(c, depth, rc::rd32(c.mem, unit_at));
			return;
		}
	}
	if (const uint32_t city = rc::rd32(c.mem, city_at); city && rc::rd8(c.mem, city + 0x28) == me(c)) {
		virtual_at(c, depth, self, 8);
		method_at(c, depth, civ3_city_zoom_to, rc::rd32(c.mem, city_at), {0x72});
	}
}

void military_advisor_reset(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x14;
	const auto put = [&](uint32_t at, uint32_t v) { rc::wr32(c.mem, self + at, v); };
	const auto field = [&](uint32_t at) { return rc::rd32(c.mem, self + at); };
	put(0x5f4, 0);
	put(0x5f0, 0);
	method_at(c, depth, civ3_unit_rows_reset, self + 0x5b8);
	method_at(c, depth, civ3_unit_rows_reset, self + 0x5d4);
	rc::wr8(c.mem, self + 0x34b0, 0);
	rc::wr8(c.mem, self + 0x28d34, 0);
	rc::wr8(c.mem, self + 0x28d35, 0);
	put(0x5ac, 0);
	put(0x574, 0);
	put(0x578, 0);
	rc::wr8(c.mem, self + 0x57c, 0);
	put(0x35b8, 0);
	put(0x35c0, 0);
	put(0x35f4, ~0u);
	put(0x35f8, ~0u);
	put(0x5b4, ~0u);
	put(0x35e8, u32((i32(c, globals::screen_width) - 0x400) / 2));
	for (const uint32_t at : {0x28ce4u, 0x28ce8u, 0x28cecu, 0x28cf0u, 0x28d24u, 0x28d28u, 0x28d2cu, 0x28d30u}) put(at, 0);
	put(0x35ec, u32((i32(c, globals::screen_height) - 0x300) / 2));
	call_at(c, depth, civ3_scroll_bar_defaults_small);
	for (uint32_t k = 0; k < 6; ++k) {
		put(0x28cf4 + 4 * k, 0);
		put(0x28d0c + 4 * k, 0);
	}
	put(0x35fc, get_font(c, depth, 0xa));
	static constexpr struct { uint32_t at, v[4]; } rects[] = {
	    {0x10068, {0x184, 0x5c, 0x21a, 0x8a}}, {0x10078, {0x184, 0x8e, 0x21a, 0xbc}}, {0x10088, {0x224, 0x6e, 0x320, 0xd0}},
	    {0xffd8, {0x4f, 0xf9, 0x211, 0x121}},  {0xffe8, {0x230, 0xf9, 0x3bb, 0x121}}, {0xff98, {0x9d, 0x141, 0xb5, 0x14d}},
	    {0xffa8, {0xc2, 0x141, 0xda, 0x14d}},  {0xffb8, {0x25a, 0x141, 0x272, 0x14d}}, {0xffc8, {0x27f, 0x141, 0x297, 0x14d}},
	    {0x10008, {0x29a, 0, 0x42a, 0x7d}},    {0x10018, {0x26e, 0x90, 0x322, 0xc5}},  {0x10098, {0x238, 0x104, 0x244, 0x11c}},
	};
	for (const auto& r : rects)
		for (uint32_t k = 0; k < 4; ++k) put(r.at + 4 * k, r.v[k]);
	put(0xfff8, 0x24c);
	put(0xfffc, 0x104);
	put(0x10000, 0x260);
	put(0x10004, 0x118);
	static constexpr struct { uint32_t at, v[4]; } more[] = {
	    {0x10028, {0x9c, 0x2a9, 0x136, 0x2c9}}, {0x10038, {0x154, 0x2a9, 0x1ac, 0x2c9}},
	    {0x10048, {0x262, 0x2a9, 0x2fc, 0x2c9}}, {0x10058, {0x31a, 0x2a9, 0x372, 0x2c9}},
	};
	for (const auto& r : more)
		for (uint32_t k = 0; k < 4; ++k) put(r.at + 4 * k, r.v[k]);
	static constexpr uint32_t regions[8] = {0xff98, 0xffa8, 0xffb8, 0xffc8, 0xffe8, 0x10068, 0x10078, 0x10088};
	for (uint32_t k = 0; k < 8; ++k) {
		const uint32_t at = regions[k];
		method_at(c, depth, civ3_region_map_add, self + 0x100a8,
		          {k, 0, field(at), field(at + 4), field(at + 8) - field(at), field(at + 0xc) - field(at + 4), 0});
	}
	for (uint32_t k = 0; k < 6; ++k) {
		const uint32_t top = 0x165 + 0x2d * k, bottom = top + 0x2d, row = 0xfd58 + 0x10 * k;
		const auto rect = [&](uint32_t at, uint32_t l, uint32_t r) {
			put(row + at, l);
			put(row + at + 4, top);
			put(row + at + 8, r);
			put(row + at + 0xc, bottom);
		};
		rect(0, 0x67, 0x211);
		rect(0x60, 0x67, 0xb7);
		rect(0xc0, 0xb7, 0x211);
		rect(0x120, 0x225, 0x3b0);
		rect(0x180, 0x22c, 0x27c);
		rect(0x1e0, 0x27c, 0x3b0);
	}
	reset_row_scrolls(c, self);
	put(0x35c4, ~0u);
	put(0x35b4, 0);
	put(0x35bc, 0);
	direct_at<military_advisor_lay_out_rows>(c, depth, self);
	for (uint32_t at = 0x35c8; at <= 0x35e4; at += 4) put(at, 0);
	for (uint32_t at = 0x3d38; at <= 0x3d44; at += 4) put(at, 0);
	rc::wr8(c.mem, self + 0x35f2, 1);
	rc::wr8(c.mem, self + 0x35f3, 0);
	put(0x3600, globals::advisor_map_view);
	rc::wr8(c.mem, self + 0x35f0, 0);
	rc::wr8(c.mem, self + 0x35f1, 0);
	const auto bar = [&](uint32_t at, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t id) {
		method_at(c, depth, civ3_scroll_bar_create, self + at, {x, y, w, h, self, id, 0});
	};
	for (uint32_t k = 0; k < 6; ++k) {
		const uint32_t e = 0xb890 + 8 * k, b = 0x150e4 + k * 0x13c0;
		bar(b, field(e), field(e + 4) - 2, field(e - 0x5250) - field(e), 0xa, k + 4);
		put(b + 0x5dc, globals::list_bar_sprite);
		virtual_at(c, depth, self + b, 8);
		const uint32_t o = b + 0x7680;
		bar(o, field(e + 0x2928), field(e + 0x292c) - 2, field(e - 0x2928) - field(e + 0x2928) - 8, 0xa, k + 0xc);
		put(o + 0x5dc, globals::list_bar_sprite);
		virtual_at(c, depth, self + o, 8);
	}
	bar(0x101e4, field(0xef90), field(0xef94), 0xa, 0x11e, 0);
	bar(0x115a4, field(0xfd48), field(0xfd4c), 0xa, 0x11e, 1);
	bar(0x12964, field(0xef90), field(0xef94), 0xa, 0x11e, 2);
	bar(0x13d24, field(0xfd48), field(0xfd4c), 0xa, 0x11e, 3);
	bar(0x23de4, 0x94, 0x2da, 0x9e, 0xa, 0x14);
	put(0x243c0, globals::list_bar_sprite);
	bar(0x251a4, 0x14c, 0x2da, 0x8c, 0xa, 0x15);
	put(0x25780, globals::list_bar_sprite);
	bar(0x26564, 0x25a, 0x2da, 0x9e, 0xa, 0x16);
	put(0x26b40, globals::list_bar_sprite);
	bar(0x27924, 0x312, 0x2da, 0x8c, 0xa, 0x17);
	put(0x27f00, globals::list_bar_sprite);
	const uint32_t button = self + 0x3604;
	method_at(c, depth, civ3_button_create, button, {0, 0x17, 0x3b8, 0x2ce, 0x48, 0x30, self, 0});
	for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, button + 0x654 + 4 * k, globals::advisor_close_sprites + 0x2c * k);
	text_clear(c);
	text_add(c, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + 0x6f0)}));
	method_at(c, depth, civ3_button_set_tooltip, button, {temp});
	virtual_at(c, depth, button, 8);
}

} // namespace civ3::ui

CIV3_ADAPTER(military_advisor_wheel, civ3::ui::military_advisor_wheel);
CIV3_ADAPTER(military_advisor_mouse_move, civ3::ui::military_advisor_mouse_move);
CIV3_ADAPTER(military_advisor_choose_player, civ3::ui::military_advisor_choose_player);
CIV3_ADAPTER(military_advisor_unit_menu, civ3::ui::military_advisor_unit_menu);
CIV3_ADAPTER(military_advisor_right_click, civ3::ui::military_advisor_right_click);
CIV3_ADAPTER(military_advisor_left_click, civ3::ui::military_advisor_left_click);
CIV3_ADAPTER(military_advisor_reset, civ3::ui::military_advisor_reset);
