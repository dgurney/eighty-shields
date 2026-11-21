// The main screen's methods (civ3/include/civ3/ui/main_screen.h).

#include "platform/timer.h"
#include "platform/input.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/game_popup.h"

#include <cstring>
#include "civ3/ui/main_screen.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/victory_status.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(main_gui_show_notice);
CIV3_HAND_WRITTEN(palace_earn_upgrade);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(map_message_show);
CIV3_HAND_WRITTEN(main_screen_production_menu);
CIV3_HAND_WRITTEN(unit_owner_on_military_map_of);
CIV3_HAND_WRITTEN(unit_can_move);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(game_prepare_screens);
CIV3_HAND_WRITTEN(pump_frame);
CIV3_HAND_WRITTEN(animator_wait);
CIV3_RECOMPILED(unit_id_list_append);
CIV3_HAND_WRITTEN(unit_id_list_insert);
CIV3_HAND_WRITTEN(main_screen_mode_reset);
CIV3_HAND_WRITTEN(main_screen_mode_cursor);
CIV3_HAND_WRITTEN(main_screen_tile_from_point);
CIV3_HAND_WRITTEN(main_screen_mode_target);
CIV3_HAND_WRITTEN(main_screen_mode_path);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(tile_has_city);
CIV3_HAND_WRITTEN(window_close);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(tutorial_key_check);
CIV3_HAND_WRITTEN(timer_reset);
CIV3_HAND_WRITTEN(main_menu_pick);
CIV3_HAND_WRITTEN(main_menu_draw);
CIV3_RECOMPILED(mp_key_down);
CIV3_HAND_WRITTEN(context_menu_reset);
CIV3_HAND_WRITTEN(context_menu_draw_item);
CIV3_HAND_WRITTEN(context_menu_set_state);
CIV3_HAND_WRITTEN(context_menu_find);
CIV3_HAND_WRITTEN(main_screen_cancel);
CIV3_HAND_WRITTEN(timer_stop);
CIV3_HAND_WRITTEN(city_zoom_to);
CIV3_RECOMPILED(units_control_toggle);
CIV3_HAND_WRITTEN(advisors_open);
CIV3_HAND_WRITTEN(wonders_screen_show);
CIV3_HAND_WRITTEN(spaceship_screen_update);
CIV3_HAND_WRITTEN(demographics_show);
CIV3_HAND_WRITTEN(main_gui_close);
CIV3_HAND_WRITTEN(main_screen_tile_size);
CIV3_HAND_WRITTEN(main_screen_scroll_to);
CIV3_HAND_WRITTEN(main_screen_move_unit);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(diplomacy_form_do_diplomacy);
CIV3_HAND_WRITTEN(espionage_screen_open);
CIV3_HAND_WRITTEN(main_screen_confirm_revolution);
CIV3_HAND_WRITTEN(message_log_jump);
CIV3_HAND_WRITTEN(load_game_dialog);
CIV3_HAND_WRITTEN(game_prepare_start);
CIV3_HAND_WRITTEN(prefs_read_int);
CIV3_HAND_WRITTEN(prefs_write_int);
CIV3_HAND_WRITTEN(unit_has_ability);
CIV3_HAND_WRITTEN(player_count_wonders_with_small_flag);
CIV3_HAND_WRITTEN(main_screen_cities_popup);
CIV3_HAND_WRITTEN(main_screen_go_to_city_popup);
CIV3_HAND_WRITTEN(arena_list_destruct);
CIV3_HAND_WRITTEN(unit_check_rebase_target);
CIV3_HAND_WRITTEN(unit_rebase);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_HAND_WRITTEN(map_in_bounds);
CIV3_HAND_WRITTEN(map_wrap_x);
CIV3_HAND_WRITTEN(map_wrap_y);
CIV3_HAND_WRITTEN(neighbor_offset);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(name_list_base_construct);
CIV3_HAND_WRITTEN(name_list_add);
CIV3_HAND_WRITTEN(name_list_sort);
CIV3_HAND_WRITTEN(name_list_next);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(name_list_base_destruct);
CIV3_HAND_WRITTEN(popup_add_text);
CIV3_HAND_WRITTEN(popup_set_title);
CIV3_HAND_WRITTEN(game_menu_show);
CIV3_HAND_WRITTEN(main_screen_m_key);
CIV3_HAND_WRITTEN(main_screen_clean_map_popup);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(popup_checked);
CIV3_HAND_WRITTEN(popup_set_checked);
CIV3_HAND_WRITTEN(prefs_write_setup);
CIV3_HAND_WRITTEN(preferences_run);
CIV3_HAND_WRITTEN(player_change_password);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(main_screen_retire);
CIV3_HAND_WRITTEN(save_game_dialog);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(cursor_update);
CIV3_HAND_WRITTEN(main_screen_zoom_key);
CIV3_HAND_WRITTEN(main_screen_bracket_key);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(popup_clear_choices);
CIV3_HAND_WRITTEN(main_screen_choose_player);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(map_neighbor_index);
CIV3_RECOMPILED(mp_send_battle);
CIV3_RECOMPILED(mp_send_goto);
CIV3_RECOMPILED(mp_send_teleport);
CIV3_RECOMPILED(mp_send_unit_target);
CIV3_RECOMPILED(mp_send_bombard);
CIV3_RECOMPILED(mp_send_join);
CIV3_RECOMPILED(mp_send_air_action);
CIV3_RECOMPILED(mp_send_create_unit);
CIV3_RECOMPILED(mp_send_city_rally);
CIV3_RECOMPILED(mp_send_landmass_rally);
CIV3_HAND_WRITTEN(city_set_landmass_rally);
CIV3_HAND_WRITTEN(unit_bombard_tile);
CIV3_HAND_WRITTEN(unit_teleport_by);
CIV3_HAND_WRITTEN(main_screen_unit_target);
CIV3_HAND_WRITTEN(main_screen_unit_action);
CIV3_HAND_WRITTEN(main_screen_create_unit);
CIV3_HAND_WRITTEN(main_screen_join);
CIV3_HAND_WRITTEN(main_screen_join_air);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_in);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(map_food_yield_at);
CIV3_HAND_WRITTEN(map_shield_yield_at);
CIV3_HAND_WRITTEN(map_commerce_yield_at);
CIV3_HAND_WRITTEN(terrain_name);
CIV3_HAND_WRITTEN(terrain_landmark_name);
CIV3_HAND_WRITTEN(tile_resource_visible_to);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(player_sees_tile);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(string_trim);
CIV3_HAND_WRITTEN(game_has_debug_bit);
CIV3_HAND_WRITTEN(tile_first_unit_at);
CIV3_HAND_WRITTEN(main_screen_hides_unit);
CIV3_HAND_WRITTEN(menu_unit_items_erase);
CIV3_HAND_WRITTEN(menu_unit_items_resize);
CIV3_HAND_WRITTEN(menu_unit_item_construct);
CIV3_HAND_WRITTEN(menu_unit_item_before);
CIV3_HAND_WRITTEN(menu_unit_item_write_text);
CIV3_HAND_WRITTEN(context_menu_make_window);
CIV3_HAND_WRITTEN(context_menu_add_item_and_set_color);
CIV3_HAND_WRITTEN(context_menu_disable_item);
CIV3_HAND_WRITTEN(context_menu_split);
CIV3_HAND_WRITTEN(unit_select);
CIV3_HAND_WRITTEN(main_screen_other_unit);
CIV3_RECOMPILED(mp_send_wake_all);
CIV3_RECOMPILED(mp_send_wake_transported);
CIV3_RECOMPILED(mp_send_fortify_all);
CIV3_HAND_WRITTEN(main_screen_wake_all);
CIV3_HAND_WRITTEN(main_screen_wake_transported);
CIV3_HAND_WRITTEN(main_screen_fortify_all);
CIV3_RECOMPILED(mp_send_city_name);
CIV3_HAND_WRITTEN(main_screen_disorder_report);
CIV3_HAND_WRITTEN(city_hurry);
CIV3_HAND_WRITTEN(city_can_draft);
CIV3_HAND_WRITTEN(city_draft);
CIV3_RECOMPILED(mp_send_city_citizens);
CIV3_HAND_WRITTEN(city_can_conduct_espionage);
CIV3_HAND_WRITTEN(city_espionage_menu);
CIV3_HAND_WRITTEN(governor_open);
CIV3_RECOMPILED(mp_send_abandon_city);
CIV3_HAND_WRITTEN(main_screen_abandon_city);
CIV3_HAND_WRITTEN(text_param_int);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
// The debug bit that main_screen_end_human_turn holds while the person's
// turn waits without a unit to move (0x004dfcf3, 0x004dfe11): the screen's
// next unit leaves out its pause for a unit off the screen (0x004dbd70),
// and the interface shows the turn's end (0x00554860, 0x00555f80).
constexpr uint32_t debug_turn_end = 0x02;

// Whether the debug bits show everything, which a network game clears in
// the game first.
bool reveals_all(rc::Cpu& c) {
	const Game game = the_game(c);
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer))) game.debug_bits() &= ~network_cleared;
	return (game.debug_bits() & reveal_all) != 0;
}

// The unit of an id in the unit list, or none.
Unit unit_of(rc::Cpu& c, int32_t id) { return find_unit(the_unit_list(c), id); }

// A node's slot 0, its deleting destructor.
void delete_node(rc::Cpu& c, uint32_t node) { call_virtual(c, node, 0, {1}); }

// 32-bit arithmetic that wraps, as the original's, and its magnitude
// (cdq, xor, sub), which leaves INT32_MIN as it is.
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t magnitude(int32_t v) {
	const uint32_t sign = v < 0 ? 0xffffffffu : 0;
	return static_cast<int32_t>((u32(v) ^ sign) - sign);
}

// The distance the cycle orders units by, from the larger and the smaller
// of the two differences: as map_distance's, with halves rounded toward 0.
int32_t cycle_distance(int32_t dx, int32_t dy) {
	const int32_t big = dx > dy ? dx : dy, small = dx < dy ? dx : dy;
	return minus(big, plus(minus(plus(dx, dy) / 2, small), 1) / 2);
}

biq::UnitType type_of(rc::Cpu& c, Unit u) {
	return Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())];
}
// A unit type's name, its record's at 8.
uint32_t type_name(rc::Cpu& c, int32_t type) {
	return Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(type)].addr + 8;
}

// A popup on the stack (a game popup, popup_at below the entry esp, where
// the originals have it; their calls go below their frames, `depth`).
constexpr uint32_t popup_at = 0x26c0, none = 0xffffffffu;

// Its destructor as each original inlines it: all of its lists' (the
// population unit's), or their arena parts only (the debug key's and the
// abandon popup's), and the buttons' members but for the debug key's OK
// button, whose destructor it calls.
using ui::Inline;
constexpr ui::GamePopupInlines population_unit_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once,
                                                       Inline::once};
constexpr ui::GamePopupInlines debug_key_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::none};
constexpr ui::GamePopupInlines abandon_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};

// The right-click menu's scroll that a click leaves (right_click_menu_scroll):
// its fields cleared, its direction 1 (down) and its 0x18 flag.
void reset_menu_scroll(rc::Cpu& c) {
	for (const uint32_t at : {0x00u, 0x0cu, 0x10u, 0x14u}) rc::wr32(c.mem, globals::right_click_menu_scroll + at, 0);
	rc::wr32(c.mem, globals::right_click_menu_scroll + 0x04, 1);
	rc::wr8(c.mem, globals::right_click_menu_scroll + 0x08, 0);
	rc::wr8(c.mem, globals::right_click_menu_scroll + 0x18, 1);
}

} // namespace

void main_screen_map_message(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, gaddr<const char> key,
                             int32_t flag) {
	call(c, civ3_play_sound_effect, {0x17});
	for (uint32_t k = 0; k < 50; ++k) {
		const MapMessage m = self.map_messages()[k];
		if (m.shown()) {
			// Shown its time: unsigned, as the clock wraps.
			if (platform::timer::milliseconds(c) - m.shown_at() <= m.duration()) continue;
			m.shown() = 0;
		}
		call_method(c, civ3_map_message_show, m.addr, {u32(x), u32(y), key.addr, u32(flag)});
		return;
	}
}

void main_screen_right_click_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy) {
	const City city = direct<map::city_at>(c, x, y);
	const uint32_t unit = call_method(c, civ3_main_screen_unit_at, self.addr, {u32(x), u32(y), 0});
	const bool own_city = city.addr && (city.owner() == self.screen_player() || reveals_all(c));
	bool known_unit = false;
	if (unit) {
		const int32_t p = self.screen_player();
		known_unit = reveals_all(c);
		if (!known_unit) {
			// Seen by the player now on the unit's tile, by tile_at.
			const Unit u(c, unit);
			uint32_t seen = 0;
			for (uint32_t k = 0; k < 3; ++k) seen |= direct<map::tile_at>(c, u.x(), u.y()).visible()[k];
			seen |= direct<map::tile_at>(c, u.x(), u.y()).visible_by_recon();
			const uint32_t bit = 1u << (static_cast<uint32_t>(player(c, u32(p)).id().get()) & 31);
			known_unit = (seen & bit) || static_cast<uint8_t>(call_method(c, civ3_unit_owner_on_military_map_of, unit, {u32(p)}));
		}
	}
	const bool shift = (platform::input::asynchronous_key_state(c, 0x10) >> 8) & 0xff;
	if (shift && own_city)
		call_method(c, civ3_main_screen_production_menu, self.addr, {city.addr, u32(sx), u32(sy)});
	else if (own_city || known_unit)
		direct<main_screen_open_right_click_menu>(c, self, x, y, sx, sy);
	else
		direct<open_tile_info>(c, globals::tile_info, sx, sy, self.screen_player());
	reset_menu_scroll(c);
}

uint32_t main_screen_next_unit(rc::Cpu& c, MainScreen self) {
	self.completed_unit_cycle() = 0;
	const UnitIdList list = self.selectable();
	uint32_t start = self.cycle_cursor();
	uint32_t found = 0;
	for (;;) {
		const uint32_t cursor = self.cycle_cursor();
		if (!cursor) {
			self.cycle_cursor() = list.first().get();
			start = list.last();
		} else if (cursor == list.last()) {
			self.completed_unit_cycle() = 1;
			self.cycle_cursor() = list.first().get();
		} else {
			self.cycle_cursor() = UnitIdNode(c, cursor).next().get();
		}
		if (!self.cycle_cursor()) break;
		const Unit u = unit_of(c, UnitIdNode(c, self.cycle_cursor()).id());
		if (u.addr && u.owner() == self.screen_player() && static_cast<uint8_t>(call_method(c, civ3_unit_can_move, u.addr))) {
			found = u.addr;
			break;
		}
		if (self.cycle_cursor() == start) {
			self.completed_unit_cycle() = 1;
			break;
		}
	}
	const auto multiplayer = [&] { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; };
	if (!multiplayer()) {
		const bool shown = found && static_cast<uint8_t>(call_method(c, civ3_main_screen_tile_on_screen, self.addr,
		                                                             {u32(Unit(c, found).x()), u32(Unit(c, found).y()), 5, 7}));
		if (!shown) {
			// The map's messages that are being drawn [guess] waited out.
			for (uint32_t k = 0; k < 50; ++k)
				while (rc::rd8(c.mem, self.map_messages()[k].addr + 4)) call(c, civ3_pump_frame);
			const Game game = the_game(c);
			if (multiplayer()) game.debug_bits() &= ~network_cleared;
			if (!(game.debug_bits() & debug_turn_end)) {
				Animator(c, self.addr + MainScreen::animator_at).battle_shown() |= 1;
				if (!multiplayer())
					call_method(c, civ3_animator_wait, self.addr + MainScreen::animator_at, {300, 0});
				Animator(c, self.addr + MainScreen::animator_at).battle_shown() &= ~1u;
			}
		}
	}
	if (found && Unit(c, found).group_move()) {
		Unit u(c, found);
		if (direct<units::escortee>(c, u) != -1) {
			do u = unit_of(c, direct<units::escortee>(c, u));
			while (direct<units::escortee>(c, u) != -1);
		}
		found = u.addr;
	}
	return found;
}

void main_screen_assemble_units(rc::Cpu& c, MainScreen self) {
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id)
		if (const Unit u = unit_of(c, id); u.addr) u.unknown_24c() = 0;
	const UnitIdList list = self.selectable();
	for (uint32_t node = list.first(); node;) {
		const uint32_t next = UnitIdNode(c, node).next();
		delete_node(c, node);
		node = next;
	}
	list.first() = 0;
	list.last() = 0;
	list.count() = 0;
	const Map map = the_map(c);
	for (Unit prev(c, 0);;) {
		int32_t px, py;
		if (prev.addr) {
			px = prev.x();
			py = prev.y();
		} else {
			// The middle of the tiles shown, moved onto a tile (x and y of
			// the same parity).
			px = plus(self.screen_tile_right(), self.screen_tile_left()) / 2;
			py = plus(self.screen_tile_bottom(), self.screen_tile_top()) / 2;
			if ((px ^ py) & 1) {
				if (px & 1) --px;
				if (py & 1) ++px;
			}
		}
		Unit best(c, 0);
		bool bombarder = false, other = false;
		int32_t best_distance = 9999;
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u = unit_of(c, id);
			if (!u.addr || u.owner() != self.screen_player() || u.unknown_24c()) continue;
			int32_t d;
			if (type_of(c, u).bombard_strength() > 0) {
				const int32_t dx = magnitude(direct<map::distance_x>(c, map, px, u.x()));
				const int32_t dy = magnitude(direct<map::distance_y>(c, map, py, u.y()));
				d = cycle_distance(dx, dy);
				if (bombarder && d >= best_distance) continue;
				bombarder = true;
			} else {
				if (bombarder) continue;
				int32_t dx = magnitude(minus(px, u.x()));
				if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = minus(map.width(), dx);
				dx = magnitude(dx);
				const int32_t dy = magnitude(direct<map::distance_y>(c, map, py, u.y()));
				d = cycle_distance(dx, dy);
				if (other && d >= best_distance) continue;
				other = true;
			}
			best_distance = d;
			best = u;
		}
		if (!best.addr) break;
		best.unknown_24c() = 1;
		call_method(c, civ3_unit_id_list_append, list.addr, {u32(best.id())});
		prev = best;
	}
	self.cycle_cursor() = 0;
	self.completed_unit_cycle() = 0;
}

void main_screen_select_unit(rc::Cpu& c, MainScreen self, uint32_t unit, uint32_t regroup) {
	if (self.current_unit() == unit) return;
	if (unit && Unit(c, unit).group_move() && static_cast<uint8_t>(call(c, civ3_is_multiplayer))) return;
	if (const uint32_t old = self.current_unit()) Unit(c, old).selected() = 0;
	if (unit) Unit(c, unit).selected() = 1;
	self.current_unit() = unit;
	self.site_unit() = -1;
	if (self.dragging()) {
		self.dragging() = 0;
		rc::wr8(c.mem, globals::keep_cursor, 1);
	}
	for (uint32_t k = 0; k < 4; ++k) self.drag()[k] = -1;
	if (self.mode_5() || self.mode()) {
		// The tile under the mouse, which the callee writes into the
		// argument slot of `unit` and the local below the return address,
		// where the originals have them.
		constexpr uint32_t depth = 4;
		const uint32_t tile_x = c.esp - 4, tile_y = c.esp + 4;
		method_at(c, depth, civ3_main_screen_mode_reset, self.addr);
		if (self.mode())
			method_at(c, depth, civ3_main_screen_mode_cursor, self.addr,
			          {0, rc::rd32(c.mem, globals::cursor_hot_x), rc::rd32(c.mem, globals::cursor_hot_y)});
		self.unknown_4ed4() = -1;
		if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr,
		              {u32(self.mouse_x()), u32(self.mouse_y()), tile_x, tile_y})) {
			method_at(c, depth, civ3_main_screen_mode_target, self.addr,
			          {rc::rd32(c.mem, tile_x), rc::rd32(c.mem, tile_y)});
			if (self.mode() && self.mode() != MainScreen::mode_7f00)
				method_at(c, depth, civ3_main_screen_mode_path, self.addr);
		}
		Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
	}
	if (!self.loading()) call_virtual(c, self.addr + MainScreen::main_gui_at, Window::refresh);
	if (self.unknown_4e94()) self.unknown_4e94() = 0;
	const Unit cur(c, self.current_unit());
	if (!cur.addr) return;
	const int32_t x = cur.x(), y = cur.y();
	if (!static_cast<uint8_t>(call_method(c, civ3_main_screen_tile_on_screen, self.addr, {u32(x), u32(y), 4, 6}))) {
		self.blink() = 0;
		call_method(c, civ3_main_screen_center_on, self.addr, {u32(x), u32(y), 0, 0, 0});
		call(c, civ3_game_prepare_screens);
	}
	const UnitIdList list = self.selectable();
	self.cycle_cursor() = list.first().get();
	if (!(regroup & 0xff)) {
		while (self.cycle_cursor() && UnitIdNode(c, self.cycle_cursor()).id() != cur.id())
			self.cycle_cursor() = UnitIdNode(c, self.cycle_cursor()).next().get();
		return;
	}
	// The unit's id put in at the first unit on its tile, the cursor on
	// the node before that one, and the unit's later node taken out.
	while (self.cycle_cursor()) {
		const UnitIdNode n(c, self.cycle_cursor());
		const Unit u = unit_of(c, n.id());
		if (u.addr && u.x() == cur.x() && u.y() == cur.y()) {
			call_method(c, civ3_unit_id_list_insert, list.addr, {u32(cur.id()), self.cycle_cursor()});
			self.cycle_cursor() = self.cycle_cursor() ? UnitIdNode(c, self.cycle_cursor()).prev().get() : 0;
			break;
		}
		self.cycle_cursor() = n.next().get();
	}
	if (!self.cycle_cursor()) return;
	uint32_t node = UnitIdNode(c, self.cycle_cursor()).next();
	while (node && UnitIdNode(c, node).id() != cur.id()) node = UnitIdNode(c, node).next();
	if (!node) return;
	const UnitIdNode n(c, node);
	const uint32_t prev = n.prev(), next = n.next();
	if (prev) {
		UnitIdNode(c, prev).next() = next;
		if (next) UnitIdNode(c, next).prev() = prev;
		else list.last() = prev;
	} else if (next) {
		UnitIdNode(c, next).prev() = 0;
		list.first() = next;
	} else {
		list.first() = 0;
		list.last() = 0;
	}
	delete_node(c, node);
	list.count() -= 1;
}

// The person's turn on the main screen, until it ends (0x004dfb90). The
// screen player's units skip their turn where its leader sits the turn out,
// as main_screen_player_sits_out and main_screen_skip_units do it, which the
// original inlines (0x004dfba9 to 0x004dfc31), and the units that cycle are
// listed anew. Then, while the turn waits and the game does not quit, a
// round: the next unit selected; where the cycle went round, the units'
// standing orders carried out with none selected, and the unit selected
// again; the next unit selected where none is; a tutorial's lessons outside
// a network game. Without a unit, the moves waited out while the debug bits
// show the turn's end, and the turn ends where the person does not always
// wait at its end and a unit was selected in an earlier round, or where
// turns are still to end so (turns_ended_unmoved, one fewer). With one,
// while it can move, the turn waits and the game does not quit: a frame of
// the message pump, the unit's turn (Unit::take_turn) and the moves waited
// out, until none is selected. A frame of the pump ends the round. At the
// end no unit is selected and, unless the game quits or a load resumes the
// turn, the units' standing orders carried out, then the workers' jobs.
void main_screen_end_human_turn(rc::Cpu& c, MainScreen self) {
	const Game game = the_game(c);
	const Animator animator = the_animator(c);
	const auto quitting = [&] { return Field<int32_t>(c.mem, globals::quit_game) != 0; };
	const auto select_next = [&] { direct<main_screen_select_unit>(c, self, direct<main_screen_next_unit>(c, self), 0u); };
	const auto run_orders = [&](bool first) { direct<players::run_unit_orders>(c, player(c, u32(self.screen_player())), first); };
	Field<int32_t> turns_ended(c.mem, globals::turns_ended_unmoved);
	const int32_t screen = self.screen_player();
	self.turn_waiting() = 1;
	if (main_screen_player_sits_out(c, self, screen)) main_screen_skip_units(c, self, screen);
	direct<main_screen_assemble_units>(c, self);
	bool moved = false;
	while (self.turn_waiting() && !quitting()) {
		select_next();
		if (self.completed_unit_cycle()) {
			const uint32_t current = self.current_unit();
			direct<main_screen_select_unit>(c, self, 0u, 0u);
			run_orders(false);
			direct<main_screen_select_unit>(c, self, current, 0u);
		}
		if (!self.current_unit()) select_next();
		if (!static_cast<uint8_t>(call(c, civ3_is_multiplayer)) && Field<uint8_t>(c.mem, globals::tutorial_on))
			direct<tutorial::unit_lessons>(c, Tutorial(c, globals::tutorial));
		if (!self.current_unit()) {
			game.debug_bits() |= debug_turn_end;
			while (Animator(c, self.addr + MainScreen::animator_at).moving_count() > 0) direct<animator_run>(c, animator);
			if (!(game.preferences() & Game::wait_at_turn_end) && (moved || turns_ended > 0)) {
				self.turn_waiting() = 0;
				if (turns_ended > 0) turns_ended -= 1;
			}
		} else {
			moved = true;
			do {
				if (!direct<units::can_move>(c, Unit(c, self.current_unit())) || !self.turn_waiting() || quitting()) break;
				call(c, civ3_pump_frame);
				if (const uint32_t u = self.current_unit()) call_virtual(c, u, Unit::take_turn);
				while (animator.moving_count() > 0) direct<animator_run>(c, animator);
			} while (self.current_unit());
		}
		call(c, civ3_pump_frame);
	}
	direct<main_screen_select_unit>(c, self, 0u, 0u);
	if (!quitting() && !self.loading()) {
		run_orders(false);
		run_orders(true);
	}
	game.debug_bits() &= ~debug_turn_end;
	self.turn_waiting() = 0;
}

int32_t main_screen_confirm_population_unit(rc::Cpu& c, MainScreen, int32_t type, uint32_t city) {
	constexpr uint32_t depth = 0x26cc;
	const uint32_t popup = c.esp - popup_at;
	ui::construct_game_popup(c, depth, GamePopup(c, popup));
	call_at(c, depth, civ3_text_param_string, {0, City(c, city).name().addr, none, none});
	call_at(c, depth, civ3_text_param_string, {1, type_name(c, type), none, none});
	virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_abandonbase, none, 0, 0, 0});
	const uint32_t chosen = method_at(c, depth, civ3_popup_show, popup, {0, 0});
	ui::destruct_game_popup<population_unit_inlines>(c, depth, GamePopup(c, popup));
	return static_cast<int32_t>(chosen);
}

void main_screen_debug_key(rc::Cpu& c, MainScreen self) {
	// The popup and the frame's locals where the originals have them: the
	// player and the tile's y (0x26cc below the return address) and the
	// tile's x (0x26c4).
	constexpr uint32_t depth = 0x26dc;
	const uint32_t popup = c.esp - popup_at, player_at = c.esp - 0x26cc, tile_x = c.esp - 0x26c4;
	const Popup p(c, popup);
	ui::construct_game_popup(c, depth, GamePopup(c, popup));
	rc::wr32(c.mem, player_at, u32(self.screen_player()));
	// A choice of each name of a table, the one of `chosen` selected.
	const auto choose_from = [&](uint32_t names, uint32_t stride, int32_t count, int32_t chosen) {
		for (int32_t k = 0; k < count; ++k) {
			rc::wr8(c.mem, globals::temp_str, 0);
			copy_str(c, globals::temp_str, names + stride * u32(k));
			direct_at<popup_add_choice>(c, depth, p.choices(), gaddr<const char>(globals::temp_str), k);
			if (k == chosen) p.preset() = k;
		}
	};
	for (;;) {
		rc::wr32(c.mem, globals::popup_player_list, 6);
		direct_at<popup_form_set_text>(c, depth, p, gaddr<const char>(globals::script_path),
		                               gaddr<const char>(globals::str_debug_unit), -1, 0, Popup::cancel, 0);
		const uint32_t types = rc::rd32(c.mem, globals::scenario_unit_types) + 8;
		for (int32_t t = 0; t < static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_unit_type_count)); ++t) {
			rc::wr8(c.mem, globals::temp_str, 0);
			copy_str(c, globals::temp_str, types + 0x138 * u32(t));
			direct_at<popup_add_choice>(c, depth, p.choices(), gaddr<const char>(globals::temp_str), t);
			if (t == static_cast<int32_t>(rc::rd32(c.mem, globals::debug_unit_type))) p.preset() = t;
		}
		const int32_t chosen = direct_at<popup_show>(c, depth, p, 0, 0);
		rc::wr32(c.mem, globals::popup_player_list, 0);
		if (chosen < 0) {
			ui::destroy_game_popup(c, depth, GamePopup(c, popup));
			return;
		}
		rc::wr32(c.mem, globals::debug_unit_type, u32(chosen));
		switch (p.unknown_1fd8()) {
		case 1:
			// All: the toggle of every player's [guess].
			rc::wr32(c.mem, globals::debug_unit_all, rc::rd32(c.mem, globals::debug_unit_all) == 0);
			continue;
		case 2: {
			const int32_t who = static_cast<int32_t>(method_at(c, depth, civ3_main_screen_choose_player, self.addr,
			                                                   {rc::rd32(c.mem, player_at), 0}));
			if (who >= 0) rc::wr32(c.mem, player_at, u32(who));
			continue;
		}
		case 3:
			method_at(c, depth, civ3_popup_clear_choices, popup, {0, 0});
			rc::wr32(c.mem, globals::popup_player_list, 6);
			choose_from(rc::rd32(c.mem, globals::scenario_experience) + 4, 0x2c, 4,
			            static_cast<int32_t>(rc::rd32(c.mem, globals::debug_unit_experience)));
			rc::wr32(c.mem, globals::debug_unit_experience, u32(direct_at<popup_show>(c, depth, p, 0, 0)));
			continue;
		}
		// The unit to create, which the mode's click on a tile makes.
		self.debug_type() = chosen;
		self.debug_player() = static_cast<int32_t>(rc::rd32(c.mem, player_at));
		self.debug_experience() = static_cast<int32_t>(rc::rd32(c.mem, globals::debug_unit_experience));
		constexpr int32_t create_unit = 12;
		if (self.mode() != create_unit) {
			self.mode() = create_unit;
			self.mode_5() = 0;
			method_at(c, depth, civ3_window_set_cursor_image, self.addr,
			          {globals::cursor_images, rc::rd32(c.mem, globals::cursor_images_hot_x),
			           rc::rd32(c.mem, globals::cursor_images_hot_y)});
			call_at(c, depth, civ3_cursor_update);
		}
		self.unknown_4ed4() = -1;
		if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr,
		              {u32(self.mouse_x()), u32(self.mouse_y()), tile_x, player_at})) {
			method_at(c, depth, civ3_main_screen_mode_target, self.addr,
			          {rc::rd32(c.mem, tile_x), rc::rd32(c.mem, player_at)});
			if (self.mode() && self.mode() != MainScreen::mode_7f00) method_at(c, depth, civ3_main_screen_mode_path, self.addr);
		}
		ui::destruct_game_popup<debug_key_inlines>(c, depth, GamePopup(c, popup));
		return;
	}
}

void main_screen_perform_action(rc::Cpu& c, MainScreen self, int32_t mode, int32_t x, int32_t y) {
	const auto multiplayer = [&] { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; };
	const uint32_t mp = globals::mp_object;
	const auto id = [&] { return u32(Unit(c, self.current_unit()).id()); };
	const auto cur = [&] { return Unit(c, self.current_unit()); };
	if (self.current_unit()) {
		bool done = true;
		switch (mode) {
		case 1: {
			const int32_t n = static_cast<int32_t>(method_at(c, 0, civ3_map_neighbor_index, globals::map,
			                                                 {u32(cur().x()), u32(cur().y()), u32(x), u32(y), 9}));
			if (n == -1) {
				if (multiplayer()) {
					method_at(c, 0, civ3_mp_send_goto, mp, {self.current_unit(), u32(x), u32(y)});
				} else {
					const Unit u = cur();
					direct<units::set_state>(c, u, 0x10);
					u.goto_x() = x;
					u.goto_y() = y;
				}
			} else if (multiplayer()) {
				method_at(c, 0, civ3_mp_send_battle, mp, {rc::rd32(c.mem, globals::current_unit), u32(n)});
			} else {
				method_at(c, 0, civ3_main_screen_move_unit, self.addr, {self.current_unit(), u32(n), 0});
			}
			break;
		}
		case 4:
			if (multiplayer()) method_at(c, 0, civ3_mp_send_air_action, mp, {id(), u32(x), u32(y), 0});
			else direct<units::airdrop>(c, cur(), x, y);
			break;
		case 2: case 3: case 14: {
			const uint32_t kind = mode == 2 ? 0x11 : mode == 3 ? 0x12 : 0x13;
			if (multiplayer()) method_at(c, 0, civ3_mp_send_unit_target, mp, {id(), u32(x), u32(y), kind});
			else method_at(c, 0, civ3_main_screen_unit_target, self.addr, {self.current_unit(), u32(x), u32(y), kind});
			break;
		}
		case 6:
			if (multiplayer()) method_at(c, 0, civ3_mp_send_bombard, mp, {id(), u32(x), u32(y), 0});
			else method_at(c, 0, civ3_unit_bombard_tile, self.current_unit(), {u32(x), u32(y)});
			break;
		case 7:
			if (multiplayer()) method_at(c, 0, civ3_mp_send_air_action, mp, {id(), u32(x), u32(y), 1});
			else method_at(c, 0, civ3_unit_bombard_tile, self.current_unit(), {u32(x), u32(y)});
			break;
		case 8: case 9: case 10: case 11:
			if (multiplayer()) {
				method_at(c, 0, civ3_mp_send_air_action, mp, {id(), u32(x), u32(y), u32(mode - 6)});
			} else if (mode == 8) {
				direct<units::airlift>(c, cur(), x, y);
			} else if (mode == 9) {
				direct<units::air_recon>(c, cur(), x, y);
			} else if (mode == 10) {
				direct<units::rebase>(c, cur(), x, y);
			} else {
				direct<units::precision_strike>(c, cur(), x, y);
			}
			break;
		case 15:
			if (multiplayer()) method_at(c, 0, civ3_mp_send_bombard, mp, {id(), u32(x), u32(y), 1});
			else method_at(c, 0, civ3_main_screen_unit_action, self.addr, {self.current_unit(), u32(x), u32(y), 0x1f});
			break;
		case 16: case 17:
			if (multiplayer())
				method_at(c, 0, civ3_mp_send_air_action, mp, {id(), u32(x), u32(y), u32(mode - 10)});
			else
				method_at(c, 0, civ3_main_screen_unit_action, self.addr,
				          {self.current_unit(), u32(x), u32(y), u32(mode == 16 ? 0x20 : 0x21)});
			break;
		case 18: case 19:
			if (multiplayer())
				method_at(c, 0, civ3_mp_send_join, mp, {id(), u32(x), u32(y), u32(mode - 18), self.joining_ctrl()});
			else
				method_at(c, 0, mode == 18 ? civ3_main_screen_join : civ3_main_screen_join_air, self.addr,
				          {self.current_unit(), u32(x), u32(y), self.joining_ctrl()});
			break;
		case 22: {
			// The telepad found into the slot of `mode`, where the
			// originals have it.
			const uint32_t pad = c.esp + 4;
			rc::wr32(c.mem, pad, 0);
			if (!direct<units::find_telepad>(c, cur(), x, y, true, gaddr<uint32_t>(pad))) break;
			if (multiplayer())
				method_at(c, 0, civ3_mp_send_teleport, mp, {self.current_unit(), rc::rd32(c.mem, pad), u32(x), u32(y)});
			else
				method_at(c, 0, civ3_unit_teleport_by, self.current_unit(), {rc::rd32(c.mem, pad), u32(x), u32(y)});
			break;
		}
		default:
			done = false;
		}
		if (done) {
			virtual_at(c, 0, self.addr + MainScreen::main_gui_at, Window::refresh);
			return;
		}
	}
	const auto city = [&] { return find_city(the_city_list(c), self.mode_city()).addr; };
	switch (mode) {
	case 12: {
		if (multiplayer()) break;
		const Game game = the_game(c);
		if (multiplayer()) game.debug_bits() &= ~network_cleared;
		if ((game.debug_bits() & 4) != 4) break;
		if ((platform::input::asynchronous_key_state(c, 0x10) >> 8) & 0xff) break;
		if ((platform::input::asynchronous_key_state(c, 0x11) >> 8) & 0xff) break;
		if (multiplayer())
			method_at(c, 0, civ3_mp_send_create_unit, mp,
			          {u32(self.debug_player()), u32(self.debug_type()), u32(self.debug_experience()), u32(x), u32(y)});
		else
			method_at(c, 0, civ3_main_screen_create_unit, self.addr, {u32(x), u32(y)});
		break;
	}
	case 20:
		if (multiplayer()) {
			method_at(c, 0, civ3_mp_send_city_rally, mp, {u32(self.mode_city()), u32(x), u32(y)});
		} else if (const uint32_t at = city()) {
			rc::wr32(c.mem, at + 0x1d8, u32(static_cast<int16_t>(x)));
			rc::wr32(c.mem, at + 0x1dc, u32(static_cast<int16_t>(y)));
		}
		break;
	case 21: {
		const uint32_t at = city();
		if (multiplayer()) method_at(c, 0, civ3_mp_send_landmass_rally, mp, {rc::rd32(c.mem, at + 0x20), u32(x), u32(y)});
		else method_at(c, 0, civ3_city_set_landmass_rally, at, {u32(x), u32(y)});
		break;
	}
	default:
		return;
	}
	rc::wr8(c.mem, globals::keep_cursor, 1);
	virtual_at(c, 0, self.addr + MainScreen::main_gui_at, Window::refresh);
}

void main_screen_open_right_click_menu(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy) {
	// The originals' calls go from below their frame, whose locals the walk
	// of a tile's units, a blank item, a number's digits and the two popups
	// (the rename's at popup_at) are.
	constexpr uint32_t depth = 0x4eb4;
	const uint32_t frame = c.esp - depth;
	const uint32_t next = frame + 0x18, blank = frame + 0x44, digits = frame + 0x50;
	const uint32_t rename_popup = c.esp - popup_at, abandon_popup = frame + 0x140;
	const ContextMenu menu(c, globals::right_click_menu);
	const Game game = the_game(c);
	const IdList units = the_unit_list(c);
	const uint32_t items = globals::menu_unit_items, mp = globals::mp_object;
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const auto type_count = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_unit_type_count)); };
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto append = [&](uint32_t text) {
		uint32_t end = globals::temp_str;
		while (rc::rd8(c.mem, end)) ++end;
		copy_str(c, end, text);
	};
	const auto number = [&](int32_t v) {
		civ3::crt::write_decimal(c, digits, v);
		append(digits);
	};
	const auto clear = [&] { rc::wr8(c.mem, globals::temp_str, 0); };
	const auto add = [&](int32_t id) {
		direct_at<context_menu_add_item>(c, depth, menu, id, gaddr<int8_t>(globals::temp_str), false, 0);
	};
	const auto add_colored = [&](int32_t id, uint32_t colored) {
		method_at(c, depth, civ3_context_menu_add_item_and_set_color, menu.addr, {u32(id), globals::temp_str, colored});
	};
	const auto separator = [&] { direct_at<context_menu_add_separator>(c, depth, menu, 0); };
	// The units of the tile of `u`, by the walk the originals inline, but
	// `u` and those the main screen hides.
	const auto others = [&](Unit u, auto&& each) {
		for (auto id = static_cast<int32_t>(call_at(c, depth, civ3_tile_first_unit_at, {u32(u.x()), u32(u.y()), next}));
		     id != -1;
		     id = tile_units::get(c, the_tile_units(c), static_cast<int32_t>(rc::rd32(c.mem, next)), gaddr<int32_t>(next))) {
			const uint32_t v = units.object(id);
			if (v && v != u.addr && !static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_hides_unit, self.addr, {v})))
				each(v);
		}
	};
	const auto item_at = [&](uint32_t k) { return MenuUnitItem(c, rc::rd32(c.mem, items + 4) + MenuUnitItem::size * k); };
	const auto item_count = [&] {
		const uint32_t begin = rc::rd32(c.mem, items + 4);
		return begin ? (rc::rd32(c.mem, items + 8) - begin) / MenuUnitItem::size : 0;
	};

	const City city = direct_at<map::city_at>(c, depth, x, y);
	uint32_t unit = method_at(c, depth, civ3_main_screen_unit_at, self.addr, {u32(x), u32(y), 0});
	bool city_menu = false;
	if (city.addr) {
		city_menu = city.owner() == self.screen_player();
		if (!city_menu) {
			if (multiplayer()) game.debug_bits() &= ~network_cleared;
			city_menu = (game.debug_bits() & reveal_all) == reveal_all;
		}
	}
	bool shows_units = false;
	if (unit) {
		const Unit u(c, unit);
		const int32_t p = self.screen_player();
		shows_units = static_cast<uint8_t>(method_at(c, depth, civ3_game_has_debug_bit, globals::game, {reveal_all})) ||
		              static_cast<uint8_t>(method_at(c, depth, civ3_player_sees_tile, player(c, u32(p)).addr,
		                                             {u32(u.x()), u32(u.y())})) ||
		              static_cast<uint8_t>(method_at(c, depth, civ3_unit_owner_on_military_map_of, unit, {u32(p)}));
	}
	// The types of the units listed, whose Civilopedia entries it offers: a
	// strategy's under its base type.
	uint32_t types = 0;
	if (type_count()) types = call_at(c, depth, civ3_operator_new, {u32(type_count())});
	for (int32_t i = 0; i < type_count(); ++i) rc::wr8(c.mem, types + u32(i), 0);
	self.units_listed() = 0;

	for (;;) {
		method_at(c, depth, civ3_context_menu_make_window, menu.addr, {0});
		direct_at<context_menu_add_item>(c, depth, menu, 1, gaddr<int8_t>(label(labels::terrain_info)), false, 0);
		if (shows_units) {
			separator();
			int32_t n = 1;
			others(Unit(c, method_at(c, depth, civ3_main_screen_unit_at, self.addr, {u32(x), u32(y), 0})),
			       [&](uint32_t) { ++n; });
			method_at(c, depth, civ3_menu_unit_items_erase, items, {rc::rd32(c.mem, items + 4), rc::rd32(c.mem, items + 8)});
			method_at(c, depth, civ3_menu_unit_item_construct, blank, {0});
			method_at(c, depth, civ3_menu_unit_items_resize, items, {u32(n + 1), blank});
			for (uint32_t e = rc::rd32(c.mem, items + 4); e != rc::rd32(c.mem, items + 8); e += MenuUnitItem::size)
				method_at(c, depth, civ3_menu_unit_item_construct, e, {0});
			unit = method_at(c, depth, civ3_main_screen_unit_at, self.addr, {u32(x), u32(y), 0});
			uint32_t e = rc::rd32(c.mem, items + 4);
			method_at(c, depth, civ3_menu_unit_item_construct, e, {unit});
			e += MenuUnitItem::size;
			others(Unit(c, unit), [&](uint32_t v) {
				method_at(c, depth, civ3_menu_unit_item_construct, e, {v});
				e += MenuUnitItem::size;
			});
			// Ordered by a bubble sort, the blank items last.
			bool swapped = true;
			for (uint32_t pass = 0; pass < item_count() && swapped; ++pass) {
				swapped = false;
				for (uint32_t i = 0; i + 1 < item_count(); ++i) {
					const MenuUnitItem a = item_at(i), b = item_at(i + 1);
					if (!static_cast<uint8_t>(method_at(c, depth, civ3_menu_unit_item_before, a.addr, {b.addr}))) continue;
					swapped = true;
					const uint32_t u = a.unit();
					const int32_t d = a.depth();
					const uint8_t in_army = a.in_army(), colored = a.colored(), idle = a.idle();
					a.unit() = b.unit().get();
					a.depth() = b.depth().get();
					a.in_army() = b.in_army().get();
					a.colored() = b.colored().get();
					a.idle() = b.idle().get();
					b.unit() = u;
					b.depth() = d;
					b.in_army() = in_army;
					b.colored() = colored;
					b.idle() = idle;
				}
			}
			int32_t wake = 0, fortify = 0, transported = 0;
			rc::wr32(c.mem, globals::menu_font, call_at(c, depth, civ3_font_get, {0xe, 1, 0}));
			// The coloured items' colours [guess: red], RGB555's: the original
			// asks jgl's IsRGB565 (slot 0xb4), which answers 0
			// (jgl/include/jgl/surface.h, SurfaceFormat).
			rc::wr32(c.mem, globals::menu_item_colors + 4, 0xffffffffu);
			rc::wr32(c.mem, globals::menu_item_colors, 0x80007c00u);
			for (int32_t k = 0; k < n; ++k) {
				const MenuUnitItem item = item_at(u32(k));
				const Unit v(c, item.unit());
				if (!v.addr) continue;
				const int32_t base = type_of(c, v).base_type();
				rc::wr8(c.mem, types + u32(base != -1 ? base : v.type()), 1);
				self.units_listed() = 1;
				method_at(c, depth, civ3_menu_unit_item_write_text, item.addr);
				const uint32_t colored = item.colored() || v.captive_race() != -1;
				const int32_t id = plus(plus(type_count(), v.id()), 0x13);
				add_colored(id, colored);
				if (item.in_army()) method_at(c, depth, civ3_context_menu_disable_item, menu.addr, {u32(id)});
				if (v.owner() != self.screen_player()) continue;
				if (item.idle()) ++fortify;
				else if (item.depth() > 0) transported += !item.in_army();
				else ++wake;
			}
			if (wake > 1) {
				clear();
				append(label(labels::wake_all));
				append(globals::str_space);
				append(globals::str_open_paren);
				number(wake);
				append(globals::str_space);
				append(label(labels::units));
				append(globals::str_close_paren);
				add_colored(2, 0);
			}
			if (fortify > 1) {
				clear();
				append(globals::str_space);
				append(label(labels::fortify_all));
				append(globals::str_space);
				append(globals::str_open_paren);
				number(fortify);
				append(globals::str_space);
				append(label(labels::units));
				append(globals::str_close_paren);
				add_colored(4, 0);
			}
			if (transported > 1) {
				clear();
				append(label(labels::wake_transported));
				append(globals::str_open_paren);
				number(transported);
				append(globals::str_close_paren);
				add_colored(3, 0);
			}
		}
		if (city_menu) {
			const uint32_t name = city.name().addr;
			const auto item = [&](int32_t id, uint32_t offset) {
				clear();
				append(label(offset));
				add(id);
			};
			separator();
			clear();
			append(label(labels::zoom));
			append(globals::str_space);
			append(label(labels::to));
			append(globals::str_space);
			append(name);
			add_colored(5, 0);
			clear();
			append(label(labels::rename));
			append(globals::str_space);
			append(name);
			add(6);
			if (!rc::rd8(c.mem, globals::game_setup_unknown_1a72)) item(7, labels::aerial_view);
			separator();
			if (city.status() & 1) item(8, labels::disorder_report);
			item(9, labels::change_production);
			item(10, labels::hurry_production);
			if (static_cast<uint8_t>(method_at(c, depth, civ3_city_can_draft, city.addr, {0}))) item(11, labels::draft_citizen);
			if (static_cast<uint8_t>(method_at(c, depth, civ3_city_can_conduct_espionage, city.addr))) item(12, labels::conduct_espionage);
			item(13, labels::contact_governor);
			item(14, labels::set_rally_point);
			item(15, labels::set_continental_rally_point);
			// A rally point, read as words, where both are set.
			if (static_cast<int16_t>(city.rally_x()) != -1 && static_cast<int16_t>(city.rally_y()) != -1) item(16, labels::clear_rally_point);
			item(17, labels::clear_continental_rally_point);
			// Abandon City: unless the game's rules have 0x400 [guess: one
			// city challenge], where the player has another city or a unit
			// that can found one.
			if (!(game.flags() & 0x400)) {
				const int32_t p = self.screen_player();
				// The player's city count, at players_city_count, which
				// the tester places apart from the players as the original
				// reads it there.
				bool can = rc::rd32(c.mem, globals::players_city_count + u32(p) * sizeof(Player::Layout)) != 1;
				for (int32_t id = 0, last = units.last(); !can && id <= last; ++id) {
					const Unit v(c, units.object(id));
					can = v.addr && v.owner() == p && ((type_of(c, v).actions()[biq::UnitType::worker_actions] >> 1) & 1);
				}
				if (can) item(18, labels::abandon_city);
			}
		}
		if (self.units_listed()) {
			separator();
			for (int32_t i = 0; i < type_count(); ++i) {
				if (!rc::rd8(c.mem, types + u32(i))) continue;
				clear();
				append(label(labels::civilopedia_entry_for));
				append(globals::str_space);
				append(type_name(c, i));
				add_colored(plus(i, 0x13), 0);
			}
		}
		// A long menu in columns [guess].
		if (menu.count() > 0x2a) method_at(c, depth, civ3_context_menu_split, menu.addr, {0, u32(menu.count() - 1), 0x2a});
		direct_at<context_menu_open>(c, depth, menu, sx, sy, 0);
		int32_t chosen = menu.chosen();
		if (chosen != -1 && (menu.items()[u32(chosen)].flags() & MenuItem::submenu)) chosen = -1;
		const int32_t id = chosen < ContextMenu::capacity && chosen >= 0 ? menu.items()[u32(chosen)].id().get() : -1;
		reset_menu_scroll(c);
		const auto unit_id = [&] { return u32(Unit(c, unit).id()); };
		switch (id) {
		case -2: case -1: break;
		case 1: direct_at<open_tile_info>(c, depth, globals::tile_info, sx, sy, self.screen_player()); break;
		case 2:
			if (multiplayer()) method_at(c, depth, civ3_mp_send_wake_all, mp, {unit_id()});
			else method_at(c, depth, civ3_main_screen_wake_all, self.addr, {unit_id()});
			break;
		case 3:
			if (multiplayer()) method_at(c, depth, civ3_mp_send_wake_transported, mp, {unit_id()});
			else method_at(c, depth, civ3_main_screen_wake_transported, self.addr, {unit_id()});
			break;
		case 4:
			if (multiplayer()) method_at(c, depth, civ3_mp_send_fortify_all, mp, {unit_id()});
			else method_at(c, depth, civ3_main_screen_fortify_all, self.addr, {unit_id()});
			break;
		case 5: method_at(c, depth, civ3_city_zoom_to, city.addr, {0}); break;
		case 6: {
			const uint32_t name = city.name().addr;
			ui::construct_game_popup(c, depth, GamePopup(c, rename_popup));
			for (;;) {
				call_at(c, depth, civ3_text_param_string, {0, name, none, none});
				virtual_at(c, depth, rename_popup, Popup::text_slot,
				           {globals::script_path, globals::str_rename_city, 0x17, name, 0x44, 0});
				// The name taken unless it is empty or another city's.
				if (method_at(c, depth, civ3_popup_show, rename_popup, {0, 0})) break;
				call_at(c, depth, civ3_string_trim, {globals::entered_text});
				bool ok = rc::rd8(c.mem, globals::entered_text) != 0;
				const IdList cities = the_city_list(c);
				for (int32_t i = 0; ok && i <= cities.last(); ++i) {
					const uint32_t other = cities.object(i);
					if (other && other != city.addr && rc::rd8(c.mem, globals::entered_text) &&
					    crt::same_ignoring_case(c, City(c, other).name().addr, globals::entered_text))
						ok = false;
				}
				if (ok) break;
				virtual_at(c, depth, rename_popup, Popup::text_slot,
				           {globals::script_path, globals::str_bad_city_name, none, 0, multiplayer() ? Popup::not_now : 0u, 0});
				method_at(c, depth, civ3_popup_show, rename_popup, {0, 0});
			}
			if (multiplayer()) {
				method_at(c, depth, civ3_mp_send_city_name, mp, {city.addr, globals::entered_text});
			} else {
				// lstrcpynA's: at most 23 bytes and a NUL.
				uint32_t i = 0;
				for (; i + 1 < 0x18 && rc::rd8(c.mem, globals::entered_text + i); ++i)
					rc::wr8(c.mem, name + i, rc::rd8(c.mem, globals::entered_text + i));
				rc::wr8(c.mem, name + i, 0);
				virtual_at(c, depth, self.addr, 0x124);
			}
			ui::destroy_game_popup(c, depth, GamePopup(c, rename_popup));
			break;
		}
		case 7:
			if (!rc::rd8(c.mem, globals::game_setup_unknown_1a72))
				direct_at<ui::aerial_view_open>(c, depth, AerialView(c, globals::aerial_view), gaddr<City>(city.addr));
			break;
		case 8: method_at(c, depth, civ3_main_screen_disorder_report, self.addr, {city.addr, 0}); break;
		case 9:
			method_at(c, depth, civ3_main_screen_production_menu, self.addr, {city.addr, u32(sx), u32(sy)});
			break;
		case 10: method_at(c, depth, civ3_city_hurry, city.addr, {0}); break;
		case 11:
			if (multiplayer()) method_at(c, depth, civ3_mp_send_city_citizens, mp, {u32(city.id()), none, none, none, 0});
			else method_at(c, depth, civ3_city_draft, city.addr);
			break;
		case 12: method_at(c, depth, civ3_city_espionage_menu, city.addr); break;
		case 13:
			rc::wr32(c.mem, globals::governor_city, u32(city.id()));
			method_at(c, depth, civ3_governor_open, globals::governor);
			break;
		case 14: case 15: {
			// The rally point's modes, which a click on a tile ends
			// (main_screen_perform_action).
			const int32_t mode = id == 14 ? 20 : 21;
			self.mode_city() = city.id();
			if (self.mode_5() || self.mode() != mode) {
				self.mode() = mode;
				self.mode_5() = 0;
				method_at(c, depth, civ3_window_set_cursor_image, self.addr,
				          {globals::cursor_images + (id == 14 ? 8 : 9) * 0x2c, 0, 0});
				call_at(c, depth, civ3_cursor_update);
			}
			break;
		}
		case 16:
			if (multiplayer()) {
				method_at(c, depth, civ3_mp_send_city_rally, mp, {u32(self.mode_city()), none, none});
			} else {
				city.rally_x() = -1;
				city.rally_y() = -1;
			}
			break;
		case 17: method_at(c, depth, civ3_city_set_landmass_rally, city.addr, {none, none}); break;
		case 18: {
			const uint32_t name = city.name().addr;
			ui::construct_game_popup(c, depth, GamePopup(c, abandon_popup));
			call_at(c, depth, civ3_text_param_string, {0, name, none, none});
			virtual_at(c, depth, abandon_popup, Popup::text_slot,
			           {globals::script_path, globals::str_confirm_abandon_city, none, 0, Popup::cancel, 0});
			if (!method_at(c, depth, civ3_popup_show, abandon_popup, {0, 0})) {
				if (multiplayer()) {
					// The other players are told, with the city's size's level.
					const uint32_t form = call_at(c, depth, civ3_get_popup_form);
					call_at(c, depth, civ3_text_param_string, {0, name, none, none});
					const int32_t size = city.population().size();
					const auto max_size = [&](uint32_t k) {
						return static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_city_level_max_size + 4 * k));
					};
					const int32_t level = size > max_size(1) ? 2 : size > max_size(0) ? 1 : 0;
					call_at(c, depth, civ3_text_param_int, {0, u32(level + 1)});
					virtual_at(c, depth, form, Popup::text_slot,
					           {globals::script_path, globals::str_mp_abandon_city_timer, none, 0,
					            multiplayer() ? Popup::not_now : 0u, 0});
					method_at(c, depth, civ3_popup_show, form, {0, 0});
					method_at(c, depth, civ3_mp_send_abandon_city, mp, {u32(city.id()), u32(self.screen_player()), 0});
				} else {
					method_at(c, depth, civ3_main_screen_abandon_city, self.addr, {u32(city.id()), u32(self.screen_player())});
				}
			}
			ui::destruct_game_popup<abandon_inlines>(c, depth, GamePopup(c, abandon_popup));
			break;
		}
		default: {
			// A type's Civilopedia entry, or a unit: one of the player's
			// selected (and the menu opened again with Shift held), another's
			// [guess: its info].
			const int32_t count = type_count();
			if (id < plus(count, 0x13)) {
				const uint32_t link = method_at(c, depth, civ3_civilopedia_link, globals::civilopedia,
				                                {u32(minus(id, 0x13)), 9});
				method_at(c, depth, civ3_civilopedia_show_entry, globals::civilopedia, {link, 1});
				break;
			}
			const Unit v(c, units.object(minus(minus(id, count), 0x13)));
			if (!v.addr) break;
			if (v.owner() != self.screen_player()) {
				method_at(c, depth, civ3_main_screen_other_unit, self.addr, {v.addr, 1});
				break;
			}
			method_at(c, depth, civ3_unit_select, v.addr);
			if ((civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10) >> 8) & 0xff) continue;
		}
		}
		break;
	}
	if (types) call_at(c, depth, civ3_operator_delete, {types});
}

void open_tile_info(rc::Cpu& c, uint32_t self, int32_t sx, int32_t sy, int32_t player) {
	// The surface the picture is read into, the tile, and the yields and
	// the digits of a number, where the originals have them; the screen's
	// place of the tile goes into the argument slots of (sx, sy).
	constexpr uint32_t depth = 0x33c;
	const uint32_t surface = c.esp - 0x2c4, tile_x = c.esp - 0x32c, tile_y = c.esp - 0x328;
	const uint32_t food_at = c.esp - 0x318, shields_at = c.esp - 0x314, commerce_at = c.esp - 0x310;
	const uint32_t digits = c.esp - 0x30c, at_x = c.esp + 4, at_y = c.esp + 8;
	const uint32_t sprite = self + 0x574, button = self + 0x5a0, box = self + Form::surface_at;
	method_at(c, depth, civ3_surface_construct, surface);
	const uint32_t path = method_at(c, depth, civ3_scenario_resolve, globals::scenario, {globals::str_tile_info_pcx, 1});
	method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 2});
	method_at(c, depth, civ3_sprite_from_surface, sprite, {surface, 0, 0, 0x100, 0xad, 1, 1});
	method_at(c, depth, civ3_surface_release, surface);
	// Nothing where the point gives no tile (0 is the place's, here).
	if (method_at(c, depth, civ3_main_screen_tile_from_point, globals::main_screen, {u32(sx), u32(sy), tile_x, tile_y})) {
		method_at(c, depth, civ3_surface_destruct, surface);
		return;
	}
	const int32_t x = static_cast<int32_t>(rc::rd32(c.mem, tile_x)), y = static_cast<int32_t>(rc::rd32(c.mem, tile_y));
	direct_at<main_screen_tile_to_point>(c, depth, MainScreen(c, globals::main_screen), x, y, gaddr<int32_t>(at_x), gaddr<int32_t>(at_y));
	const auto zoomed = [&] { return static_cast<uint8_t>(virtual_at(c, depth, globals::map, 0x28)) != 0; };
	int32_t left = minus(static_cast<int32_t>(rc::rd32(c.mem, at_x)), (zoomed() ? 0x40 : 0x80) >> 1);
	int32_t top = plus(static_cast<int32_t>(rc::rd32(c.mem, at_y)), 9 - ((zoomed() ? 0x20 : 0x40) >> 1));
	if (left < 0) left = 0;
	const int32_t width = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_width));
	if (plus(left, 0x100) > width) left = minus(width, 0x100);
	if (top < 0) top = 0;
	const int32_t height = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_height));
	if (plus(top, 0xad) > height) top = minus(height, 0xad);
	rc::wr32(c.mem, at_x, u32(left));
	rc::wr32(c.mem, at_y, u32(top));
	method_at(c, depth, civ3_window_create, self,
	          {u32(left), u32(top), 0x100, 0xad, globals::str_none, 0x20, globals::main_screen, 0, 0});
	method_at(c, depth, civ3_form_clear, self, {0x80000000});
	// The close button, of the sprites' size, at the top right.
	const uint32_t bw = rc::rd32(c.mem, globals::close_button_sprites + 0x18);
	const uint32_t bh = rc::rd32(c.mem, globals::close_button_sprites + 0x1c);
	direct_at<button_create>(c, depth, Button(c, button), gaddr<const char>(0), 0xa, minus(0xf6, static_cast<int32_t>(bw)),
	                         0xa, static_cast<int32_t>(bw), static_cast<int32_t>(bh), gaddr<void>(self), 0);
	for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, button + 0x654 + 4 * k, globals::close_button_sprites + 0x2c * k);
	virtual_at(c, depth, button, Window::close);
	const Map map = the_map(c);
	const auto tile = [&] {
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		return direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index)).addr;
	};
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const Game game = the_game(c);
	const auto debug = [&](uint32_t bit) {
		if (multiplayer()) game.debug_bits() &= ~network_cleared;
		return (game.debug_bits() & bit) == bit;
	};
	const auto style = [&] {
		const uint32_t font = call_at(c, depth, civ3_font_get, {0xc, 0, 0});
		method_at(c, depth, civ3_surface_set_font, box, {font, 0, 0, 0});
		method_at(c, depth, civ3_surface_set_style0, box, {0x80000000, 0xffffffff, 2, 2});
	};
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto append = [&](uint32_t text) {
		uint32_t end = globals::temp_str;
		while (rc::rd8(c.mem, end)) ++end;
		copy_str(c, end, text);
	};
	const auto number = [&](int32_t v) {
		civ3::crt::write_decimal(c, digits, v);
		append(digits);
	};
	const auto draw = [&](int32_t at_left, int32_t at_top) {
		const uint32_t n = static_cast<uint32_t>(std::strlen(ptr(c, globals::temp_str)));
		method_at(c, depth, civ3_surface_draw_text, box, {globals::temp_str, u32(at_left), u32(at_top), n});
	};
	const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(c, u32(player)).id().get()) & 31);
	const bool explored = (Tile(c, tile()).explored() & bit) || (!multiplayer() && debug(4));
	if (!explored) {
		method_at(c, depth, civ3_sprite_draw, sprite, {self ? box : 0, 0, 0, 0});
		style();
		rc::wr8(c.mem, globals::temp_str, 0);
		append(label(labels::no_information));
		draw(0x1e, 0x7e);
	} else {
		const uint8_t was_zoomed = rc::rd8(c.mem, globals::map_zoomed);
		rc::wr8(c.mem, globals::map_zoomed, 0);
		virtual_at(c, depth, globals::map_renderer, 0x118,
		           {rc::rd32(c.mem, globals::screen_player), 0x80, 0x37, self ? box : 0, u32(x), u32(y)});
		rc::wr8(c.mem, globals::map_zoomed, was_zoomed);
		method_at(c, depth, civ3_sprite_draw, sprite, {self ? box : 0, 0, 0, 0});
		const auto yield = [&](void (*fn)(rc::Cpu&)) {
			const uint32_t p = rc::rd32(c.mem, globals::screen_player);
			const uint32_t terrain = virtual_at(c, depth, tile(), Tile::terrain_type);
			return method_at(c, depth, fn, globals::map, {u32(x), u32(y), terrain, p, 0, 0});
		};
		rc::wr32(c.mem, food_at, yield(civ3_map_food_yield_at));
		rc::wr32(c.mem, shields_at, yield(civ3_map_shield_yield_at));
		rc::wr32(c.mem, commerce_at, yield(civ3_map_commerce_yield_at));
		style();
		rc::wr8(c.mem, globals::temp_str, 0);
		append(label(labels::food));
		append(globals::str_space);
		number(static_cast<int32_t>(rc::rd32(c.mem, food_at)));
		append(globals::str_space);
		append(globals::str_space);
		append(label(labels::gold_yield));
		append(globals::str_space);
		number(static_cast<int32_t>(rc::rd32(c.mem, commerce_at)));
		draw(0x62, 0x7c);
		rc::wr8(c.mem, globals::temp_str, 0);
		append(label(labels::shields));
		append(globals::str_space);
		number(static_cast<int32_t>(rc::rd32(c.mem, shields_at)));
		draw(0x6e, 0x8a);
		const uint32_t t = tile();
		rc::wr8(c.mem, globals::temp_str, 0);
		const bool landmark = static_cast<uint8_t>(virtual_at(c, depth, t, Tile::is_landmark)) != 0;
		const uint32_t record = rc::rd32(c.mem, globals::scenario_terrains) + 0xf0 * virtual_at(c, depth, t, Tile::terrain_type);
		append(method_at(c, depth, landmark ? civ3_terrain_landmark_name : civ3_terrain_name, record));
		draw(0x1e, 0x6e);
		const int32_t resource = static_cast<int32_t>(
			debug(8) ? virtual_at(c, depth, t, Tile::get_resource)
			         : method_at(c, depth, civ3_tile_resource_visible_to, t, {u32(player)}));
		if (resource != -1) {
			rc::wr8(c.mem, globals::temp_str, 0);
			append(rc::rd32(c.mem, globals::scenario_goods) + 0x5c * u32(resource) + 4);
			draw(0x1e, 0x8a);
		}
	}
	if (!multiplayer() && debug(4)) {
		// The tile's place, in the middle of its picture's width.
		style();
		rc::wr8(c.mem, globals::temp_str, 0);
		append(globals::str_open_paren);
		number(x);
		append(globals::str_comma_space);
		number(y);
		append(globals::str_close_paren);
		const uint32_t w = zoomed() ? 0x40 : 0x80;
		const uint32_t n = static_cast<uint32_t>(std::strlen(ptr(c, globals::temp_str)));
		method_at(c, depth, civ3_surface_draw_text_in, box, {globals::temp_str, w, 0, 0x1e, 0xf, n});
	}
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, self, Window::open, {0});
	virtual_at(c, depth, button, Window::open, {0});
	virtual_at(c, depth, self, Window::run, {0, 0, 0});
	method_at(c, depth, civ3_surface_destruct, surface);
}

int32_t main_screen_key_down(rc::Cpu& c, MainScreen self, int32_t ch, int32_t key) {
	// The originals' calls go from below their frame, whose locals the
	// arrows' tile size goes into (4 and 8 below the return address); the
	// space's tile goes into the argument slots.
	constexpr uint32_t depth = 0x1c;
	const uint32_t tile_w = c.esp - 4, tile_h = c.esp - 8, tile_x = c.esp + 4, tile_y = c.esp + 8;
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const Game game = the_game(c);
	const auto debug = [&](uint32_t bit) {
		if (multiplayer()) game.debug_bits() &= ~network_cleared;
		return (game.debug_bits() & bit) == bit;
	};
	const auto issue = [&](uint32_t command, uint32_t unit = 0) {
		return direct_at<main_screen_issue_command>(c, depth, self, command, Unit(c, unit));
	};
	const auto refresh = [&](uint32_t form) { virtual_at(c, depth, form, Window::refresh); };
	const auto strategy = [&](uint32_t unit, uint32_t bit) { return (type_of(c, Unit(c, unit)).ai_strategies() >> bit) & 1; };
	const auto unit_class = [&](uint32_t unit) { return type_of(c, Unit(c, unit)).unit_class().get(); };
	// The tile of a unit, by map_tile's index.
	const auto tile_of = [&](uint32_t unit) {
		const Unit u(c, unit);
		const Map map = the_map(c);
		const uint32_t index = (u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
		return direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index)).addr;
	};
	const auto has_city = [&](uint32_t tile) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_tile_has_city, tile)) != 0;
	};
	// The city of an id, or none.
	const auto city_of = [&](int32_t id) { return find_city(the_city_list(c), id).addr; };
	const auto centre = [&](int32_t x, int32_t y, uint32_t a, uint32_t b, uint32_t c3) {
		method_at(c, depth, civ3_main_screen_center_on, self.addr, {u32(x), u32(y), a, b, c3});
	};
	// A mode's target redone at the tile under the mouse, where it is in one.
	const auto retarget = [&] {
		self.unknown_4ed4() = -1;
		if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr,
		              {u32(self.mouse_x()), u32(self.mouse_y()), tile_x, tile_y})) {
			method_at(c, depth, civ3_main_screen_mode_target, self.addr,
			          {rc::rd32(c.mem, tile_x), rc::rd32(c.mem, tile_y)});
			if (self.mode() && self.mode() != MainScreen::mode_7f00)
				method_at(c, depth, civ3_main_screen_mode_path, self.addr);
		}
	};
	const auto end_mode = [&] {
		self.mode() = 0;
		self.mode_5() = 0;
		method_at(c, depth, civ3_window_set_cursor, self.addr, {MainScreen::mode_7f00});
		call_at(c, depth, civ3_cursor_update);
	};

	bool shift = false, ctrl = false;
	if (method_at(c, depth, civ3_window_shown, globals::city_form)) return 1;
	method_at(c, depth, civ3_tutorial_key_check, globals::tutorial);
	call_at(c, depth, civ3_get_popup_form);
	call_at(c, depth, civ3_tooltip_hide);
	method_at(c, depth, civ3_timer_reset, self.addr + MainScreen::timer_at);
	if (rc::rd32(c.mem, globals::quit_game)) return 1;
	if (rc::rd8(c.mem, globals::main_menu_shown)) {
		switch (key) {
		case 0x0d: call_at(c, depth, civ3_main_menu_pick, {u32(self.main_menu_line())}); break;
		case 0x26: {
			const int32_t line = self.main_menu_line() - 1;
			self.main_menu_line() = line < 0 ? 0 : line;
			call_at(c, depth, civ3_main_menu_draw);
			break;
		}
		case 0x28: {
			const int32_t line = self.main_menu_line() + 1;
			self.main_menu_line() = line > 10 ? 10 : line;
			call_at(c, depth, civ3_main_menu_draw);
			break;
		}
		case 0x1b:
			self.main_menu_line() = 10;
			call_at(c, depth, civ3_main_menu_pick, {10});
			break;
		}
		return 1;
	}
	if (multiplayer()) {
		method_at(c, depth, civ3_mp_key_down, globals::mp_object, {u32(ch), u32(key)});
		return 1;
	}
	if (key & 0x20000) ctrl = true;
	if (key & 0x10000) shift = true;
	key &= ~0x30000;
	ch = static_cast<int32_t>(crt::to_upper(u32(key >= 'A' && key <= 'Z' ? key : ch)));
	if (!shift) {
		ch = static_cast<int32_t>(crt::to_lower(u32(ch)));
		method_at(c, depth, civ3_context_menu_reset, globals::right_click_menu);
	}
	if (rc::rd8(c.mem, globals::key_swallowed)) {
		rc::wr8(c.mem, globals::key_swallowed, 0);
		return 1;
	}
	if (rc::rd8(c.mem, globals::keys_off)) return 1;
	if (((civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10) >> 8) & 0xff) &&
	    rc::rd8(c.mem, globals::right_click_menu_scroll + 0x08)) {
		// Shift, with the right-click menu split into pages (its scroll's
		// 0x8), turns the scroll's direction round and shows it on its More
		// item (-2).
		const int32_t dir = static_cast<int32_t>(rc::rd32(c.mem, globals::right_click_menu_scroll + 0x04)) >= 0 ? -1 : 1;
		rc::wr32(c.mem, globals::right_click_menu_scroll + 0x04, u32(dir));
		const uint32_t state = globals::menu_scroll_arrows + (dir > 0 ? 44 : 0);
		method_at(c, depth, civ3_context_menu_set_state, globals::right_click_menu, {0xfffffffe, state});
		const uint32_t item = method_at(c, depth, civ3_context_menu_find, globals::right_click_menu, {0xfffffffe});
		method_at(c, depth, civ3_context_menu_draw_item, globals::right_click_menu, {item, 0});
	}
	if (!key || key == 0x12) return 1;
	if (key == 0x1b) {
		if (debug(1)) {
			game.debug_bits() &= ~1u;
			refresh(self.addr);
			return 1;
		}
		refresh(self.addr);
		refresh(self.addr + MainScreen::main_gui_at);
		method_at(c, depth, civ3_main_screen_cancel, self.addr);
		return 1;
	}
	const auto select_none = [&] {
		method_at(c, depth, civ3_main_screen_select_unit, self.addr, {0, 0});
		self.turn_waiting() = 0;
		return 1;
	};
	if (key == 0x0d) {
		if (method_at(c, depth, civ3_window_shown, globals::notice_popup)) {
			method_at(c, depth, civ3_timer_stop, globals::notice_popup + 0x26b4);
			method_at(c, depth, civ3_window_close, globals::notice_popup);
			if (const uint32_t w = rc::rd32(c.mem, globals::notice_popup + 0x12c)) virtual_at(c, depth, w, Window::close);
			rc::wr8(c.mem, globals::notice_popup + 0x26e4, rc::rd8(c.mem, globals::notice_popup + 0x26e4) | 1);
		}
		if (debug(2) || shift) return select_none();
		const int32_t id = static_cast<int32_t>(rc::rd32(c.mem, globals::zoom_city));
		if (id != -1) {
			if (const City city(c, city_of(id)); city.addr && city.owner() == rc::rd32(c.mem, globals::screen_player)) {
				method_at(c, depth, civ3_city_zoom_to, city.addr, {0});
				return 1;
			}
		}
		const uint32_t cur = self.current_unit();
		if (!cur) return 1;
		const City city = direct_at<map::city_at>(c, depth, Unit(c, cur).x(), Unit(c, cur).y());
		if (!city.addr) return 1;
		if (!debug(8) && city.owner() != self.screen_player()) return 1;
		method_at(c, depth, civ3_city_zoom_to, city.addr, {0});
		return 1;
	}
	if (key == 0x08) {
		method_at(c, depth, civ3_units_control_toggle, self.addr + MainScreen::main_gui_at,
		          {u32(self.main_gui_units_control() ^ 1)});
		return 1;
	}
	if (key >= 0x70 && key <= 0x7a) {
		switch (key) {
		case 0x70:
			if (shift) {
				if (multiplayer()) return 1;
				if (debug(4)) direct_at<main_screen_debug_key>(c, depth, self);
				return 1;
			}
			method_at(c, depth, civ3_advisors_open, globals::advisors, {0});
			return 1;
		case 0x71: case 0x72: case 0x73: case 0x74: case 0x75:
			method_at(c, depth, civ3_advisors_open, globals::advisors, {u32(key - 0x70)});
			return 1;
		case 0x76: method_at(c, depth, civ3_wonders_screen_show, globals::wonders_screen); return 1;
		case 0x77: direct_at<victory_status_show>(c, depth, VictoryStatus(c, globals::victory_status)); return 1;
		case 0x78:
			if (rc::rd8(c.mem, globals::game_setup_unknown_1a72)) return 1;
			direct_at<palace_view_show>(c, depth, PalaceView(c, globals::palace_view),
			                            Palace(c, globals::palaces + 0xb0 * u32(self.screen_player())));
			return 1;
		case 0x79: method_at(c, depth, civ3_spaceship_screen_update, globals::spaceship_screen, {0}); return 1;
		default: method_at(c, depth, civ3_demographics_show, globals::demographics); return 1;
		}
	}
	if (key == 0x2e) {
		const uint32_t control = self.addr + MainScreen::main_gui_at;
		if (self.main_gui_open()) {
			method_at(c, depth, civ3_main_gui_close, control, {0});
		} else {
			for (const uint32_t part : {0x98d8u, 0x8b30u, 0x845cu}) virtual_at(c, depth, control + part, Window::open, {0});
			if (!self.main_gui_open()) {
				self.main_gui_open() = 1;
				refresh(control);
			} else {
				direct_at<window_open>(c, depth, Window(c, control), 0u);
			}
		}
	}
	if (civ3::platform_at<platform::input::key_state>(c, depth, 0x90) & 1) {
		// Num Lock: the arrows move the map by a screen's tiles.
		const int32_t x = self.scroll_x(), y = self.scroll_y();
		method_at(c, depth, civ3_main_screen_tile_size, self.addr, {tile_w, tile_h});
		const int32_t w = static_cast<int32_t>(rc::rd32(c.mem, tile_w)), h = static_cast<int32_t>(rc::rd32(c.mem, tile_h));
		int32_t to_x = x, to_y = y;
		bool arrow = true;
		switch (key) {
		case 0x25: to_x = minus(x, w); break;
		case 0x26: to_y = minus(y, h); break;
		case 0x27: to_x = plus(x, w); break;
		case 0x28: to_y = plus(y, h); break;
		default: arrow = false;
		}
		if (arrow) {
			method_at(c, depth, civ3_main_screen_scroll_to, self.addr, {u32(to_x), u32(to_y), 1, 0});
			return 1;
		}
	}
	// The keypad's and the arrows' directions.
	int32_t direction = 0;
	switch (key) {
	case 0x21: case 0x69: direction = 1; break;
	case 0x27: case 0x66: direction = 2; break;
	case 0x22: case 0x63: direction = 3; break;
	case 0x28: case 0x62: direction = 4; break;
	case 0x23: case 0x61: direction = 5; break;
	case 0x25: case 0x64: direction = 6; break;
	case 0x24: case 0x67: direction = 7; break;
	case 0x26: case 0x68: direction = 8; break;
	}
	if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_move_unit, self.addr,
	                                   {self.current_unit(), u32(direction), 0})))
		return 1;
	const uint32_t cur = self.current_unit();
	const auto civilopedia = [&] {
		const uint32_t link = method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {0, 0xd});
		method_at(c, depth, civ3_civilopedia_show_entry, globals::civilopedia, {link, 1});
		return 1;
	};
	const auto capital = [&] { return city_of(player(c, u32(self.screen_player())).capital()); };
	// J and X: the command with the unit, its 0x4e95 set meanwhile.
	const auto join = [&] {
		if (!cur) return 1;
		const int32_t cls = unit_class(cur);
		self.joining() = 1;
		self.joining_ctrl() = ctrl;
		issue(cls == 2 ? 0x30000008 : 0x10, cur);
		self.joining() = 0;
		return 1;
	};
	switch (ch) {
	case 'a':
		if (!cur) return 1;
		issue(direct_at<units::can_perform_command>(c, depth, Unit(c, cur), 0x20000800) ? 0x20000800 : 0x10000020);
		return 1;
	case 'A':
		if (!cur || !strategy(cur, 12)) return 1;
		issue(ctrl ? 0x20002000 : 0x40000800);
		return 1;
	case 'B': case 'b':
		if (ctrl) {
			if (cur) issue(0x40000004);
			return 1;
		}
		if (!cur) return 1;
		if (direct_at<units::can_perform_command>(c, depth, Unit(c, cur), 0x20000002) ||
		    direct_at<units::can_perform_command>(c, depth, Unit(c, cur), 0x20001000)) {
			issue(has_city(tile_of(cur)) ? 0x20001000 : 0x20000002);
		} else if (strategy(cur, 12)) {
			issue(has_city(tile_of(cur)) ? 0x20001000 : 0x20000001);
		} else if (strategy(cur, 14)) {
			issue(0x10000040);
		} else if (unit_class(cur) == 2) {
			issue(ch == 'b' ? 0x30000001 : 0x40001000);
		} else {
			issue(ch == 'b' ? 0x10000010 : 0x40000002);
		}
		return 1;
	case 'c':
		if (ctrl) return civilopedia();
		if (cur) centre(Unit(c, cur).x(), Unit(c, cur).y(), 0, 0, 0);
		return 1;
	case 'C': {
		if (ctrl) return civilopedia();
		if (!cur) return 1;
		const uint32_t tile = tile_of(cur);
		if (static_cast<uint8_t>(virtual_at(c, depth, tile, Tile::has_pollution_or_craters, {0}))) {
			issue(0x20000400);
		} else if (virtual_at(c, depth, tile, Tile::terrain_type, {}) == 7) {
			issue(0x20000080);
		} else if (virtual_at(c, depth, tile, Tile::terrain_type, {}) == 8 || virtual_at(c, depth, tile, Tile::terrain_type, {}) == 9) {
			issue(0x20000100);
		}
		return 1;
	}
	case 'd':
		if (cur) issue(8);
		return 1;
	case 'D':
		if (!ctrl && cur && strategy(cur, 12)) {
			issue(0x40000200);
			return 1;
		}
		method_at(c, depth, civ3_diplomacy_form_do_diplomacy, globals::diplomacy_form,
		          {none, 0, none, 1, 0, 0, 0, 0});
		return 1;
	case 'e':
		if (cur) issue(0x20);
		return 1;
	case 'E':
		if (capital()) method_at(c, depth, civ3_espionage_screen_open, globals::espionage_screen, {none});
		return 1;
	case 'f':
		if (!cur) return 1;
		if (ctrl) {
			if (!issue(0x20000010)) issue(0x20010000);
		} else {
			issue(4);
		}
		return 1;
	case 'F':
		if (cur && strategy(cur, 12)) issue(0x40000080);
		return 1;
	case 'g':
		if (ctrl) {
			virtual_at(c, depth, globals::map_renderer, MapRenderer::toggle_grid);
			refresh(self.addr);
		} else if (cur) {
			issue(0x10);
		}
		return 1;
	case 'G':
		if (ctrl) issue(0x40008000);
		else method_at(c, depth, civ3_main_screen_confirm_revolution, self.addr);
		return 1;
	case 'H': case 'h':
		if (ctrl) {
			if (cur) issue(0x10000080);
		} else if (const City city(c, capital()); city.addr) {
			centre(city.x(), city.y(), 0, 0, 0);
		}
		return 1;
	case 'i':
		if (cur) issue(ctrl ? 0x40000040 : 0x20000040);
		return 1;
	case 'I':
		if (cur) issue(ctrl ? 0x40004000 : 0x40000400);
		return 1;
	case 'j': case 'x':
		return join();
	case 'J': case 'X':
		method_at(c, depth, civ3_message_log_jump, globals::main_gui);
		return 1;
	case 'l': {
		if (ctrl) {
			if (game.is_offline_mp() || !self.turn_waiting()) return 1;
			if (call_at(c, depth, civ3_load_game_dialog, {0})) return 1;
			if (rc::rd32(c.mem, globals::start_pending)) call_at(c, depth, civ3_game_prepare_start);
			const uint32_t zoom = call_at(c, depth, civ3_prefs_read_int, {globals::str_map_zoom, 0, 0});
			rc::wr8(c.mem, globals::map_zoomed, zoom != 0);
			Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
			return 1;
		}
		if (!cur) return 1;
		const Unit u(c, cur);
		int32_t capacity = type_of(c, u).capacity();
		if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_ability, cur, {0x12})) &&
		    static_cast<int32_t>(method_at(c, depth, civ3_player_count_wonders_with_small_flag,
		                                   player(c, u32(u.owner())).addr, {4, 0})) > 0)
			capacity = plus(type_of(c, u).capacity(), 1);
		if (capacity > 0 && !static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_ability, self.current_unit(), {0x12})))
			issue(0x10000002);
		else
			issue(0x10000001);
		return 1;
	}
	case 'L': method_at(c, depth, civ3_main_screen_cities_popup, self.addr); return 1;
	case 'm':
		if (ctrl) method_at(c, depth, civ3_game_menu_show, globals::game_menu);
		else if (cur) issue(0x20000020);
		return 1;
	case 'M':
		if (!ctrl) {
			method_at(c, depth, civ3_main_screen_m_key, self.addr);
			return 1;
		}
		rc::wr32(c.mem, globals::clean_map_bits, rc::rd32(c.mem, globals::clean_map));
		if (debug(1)) game.debug_bits() &= ~1u;
		else game.debug_bits() |= 1;
		refresh(self.addr);
		return 1;
	case 'n':
		if (!cur) return 1;
		if (ctrl) {
			if (strategy(cur, 12)) issue(0x40000020);
		} else {
			issue(0x20000200);
		}
		return 1;
	case 'N':
		if (ctrl) method_at(c, depth, civ3_main_screen_clean_map_popup, self.addr);
		else issue(0x40010000);
		return 1;
	case 'o':
		if (ctrl && cur) issue(0x20008000);
		return 1;
	case 'p':
		if (ctrl) {
			method_at(c, depth, civ3_preferences_run, globals::preferences_screen);
			if (self.main_gui_open()) refresh(self.addr + MainScreen::main_gui_at);
			return 1;
		}
		if (cur) issue(unit_class(cur) == 2 ? 0x30000010 : 0x10000020);
		return 1;
	case 'P':
		if (ctrl) {
			direct_at<player_change_password>(c, depth, player(c, rc::rd32(c.mem, globals::screen_player)));
			return 1;
		}
		if (cur) issue(unit_class(cur) == 2 ? 0x40002000 : 0x10000008);
		return 1;
	case 'q':
		if (ctrl) method_at(c, depth, civ3_main_screen_retire, self.addr);
		return 1;
	case 'Q':
		if (!ctrl) return 1;
		method_at(c, depth, civ3_main_screen_cancel, self.addr);
		if (rc::rd32(c.mem, globals::quit_game)) rc::wr8(c.mem, globals::back_to_menu, 1);
		return 1;
	case 'r':
		if (!cur) return 1;
		if (ctrl) issue(0x40000008);
		else if (unit_class(cur) == 2) issue(0x30000002);
		else issue(static_cast<uint8_t>(virtual_at(c, depth, tile_of(cur), Tile::has_road, {0})) ? 0x20000008 : 0x20000004);
		return 1;
	case 'R':
		if (!cur) return 1;
		if (ctrl) issue(0x40000010);
		else issue(unit_class(cur) == 2 ? 0x30000008 : 0x20000008);
		return 1;
	case 's':
		if (ctrl) {
			if (!game.is_pbem()) call_at(c, depth, civ3_save_game_dialog);
			return 1;
		}
		if (cur && unit_class(cur) == 2) issue(0x30000004);
		return 1;
	case 'S': issue(0x10000200); return 1;
	case 't':
		if (ctrl && cur) issue(0x20004000);
		return 1;
	case 'T':
		if (cur) issue(0x10000004);
		return 1;
	case 'u':
		if (cur) issue(0x10000100);
		return 1;
	case 'U':
		if (cur) direct_at<main_screen_upgrade_all_units>(c, depth, self, Unit(c, cur).type().get());
		return 1;
	case 'w':
		if (cur) issue(2);
		return 1;
	case 'W':
		if (cur && strategy(cur, 12)) issue(0x40000100);
		return 1;
	case 'y':
		if (cur) issue(0x40);
		return 1;
	case 'Y':
		if (cur) issue(0x40000001);
		return 1;
	case 'Z': case 'z': {
		// The map zoomed in or out about the middle of the tiles shown.
		int32_t x = plus(self.screen_tile_right(), self.screen_tile_left()) / 2;
		const int32_t y = plus(self.screen_tile_bottom(), self.screen_tile_top()) / 2;
		if ((x ^ y) & 1) {
			if (x & 1) --x;
			if (y & 1) ++x;
		}
		const uint8_t zoomed = !rc::rd8(c.mem, globals::map_zoomed);
		rc::wr8(c.mem, globals::map_zoomed, zoomed);
		call_at(c, depth, civ3_prefs_write_int, {globals::str_map_zoom, zoomed ? 1u : 0u, 0});
		centre(minus(x, 1), minus(y, 1), 0, 1, 0);
		return 1;
	}
	case '$': {
		if (multiplayer() || !debug(4) || multiplayer()) return 1;
		// The debug treasury: 100 more, its key part a number of the clock.
		const Player p = player(c, u32(self.screen_player()));
		int32_t total = plus(plus(p.gold_rest(), p.gold_key()), 100);
		uint32_t part;
		if (total > 0) {
			part = civ3::platform_at<platform::timer::milliseconds>(c, depth) % u32(total) - 0x3039;
		} else {
			total = 0;
			part = civ3::platform_at<platform::timer::milliseconds>(c, depth) % 0xd431 - 0x8235;
		}
		p.gold_key() = static_cast<int32_t>(part);
		p.gold_rest() = minus(total, static_cast<int32_t>(part));
		refresh(self.addr + MainScreen::main_gui_at);
		return 1;
	}
	case '-': case '_': {
		const int32_t v = self.scroll_speed() - 1;
		self.scroll_speed() = v < 0 ? 0 : v > 2 ? 2 : v;
		return 1;
	}
	case '+': case '=': {
		const int32_t v = self.scroll_speed() + 1;
		self.scroll_speed() = v < 0 ? 0 : v > 2 ? 2 : v;
		return 1;
	}
	case ' ':
		if (self.dragging()) {
			self.dragging() = 0;
			rc::wr8(c.mem, globals::keep_cursor, 1);
		}
		for (uint32_t k = 0; k < 4; ++k) self.drag()[k] = -1;
		if (self.mode_5() || self.mode()) {
			const bool redraw = rc::rd32(c.mem, globals::map_range_shown) != 0;
			if (self.mode()) end_mode();
			retarget();
			rc::wr32(c.mem, globals::map_range_shown, 0);
			if (redraw) refresh(self.addr);
			if (self.mode()) end_mode();
			retarget();
			Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
		}
		if (self.current_unit()) {
			issue(1);
			return 1;
		}
		if (debug(2)) self.turn_waiting() = 0;
		return 1;
	case '<': method_at(c, depth, civ3_main_screen_zoom_key, self.addr, {1, 1}); return 1;
	case ',': method_at(c, depth, civ3_main_screen_zoom_key, self.addr, {1, 0}); return 1;
	case '>': method_at(c, depth, civ3_main_screen_zoom_key, self.addr, {0, 1}); return 1;
	case '.': method_at(c, depth, civ3_main_screen_zoom_key, self.addr, {0, 0}); return 1;
	case '{': method_at(c, depth, civ3_main_screen_bracket_key, self.addr, {1, 1}); return 1;
	case '[': method_at(c, depth, civ3_main_screen_bracket_key, self.addr, {1, 0}); return 1;
	case '}': method_at(c, depth, civ3_main_screen_bracket_key, self.addr, {0, 1}); return 1;
	case ']': method_at(c, depth, civ3_main_screen_bracket_key, self.addr, {0, 0}); return 1;
	}
	return 1;
}

// A civilization destroyed, as the screen's player hears of it. The texts'
// parameters: the dead one's noun, the killer's adjective (none for the
// barbarians), the screen player's title and the dead one's culture level.
// The killer's own screen shows CIV_DESTROYED_BY_PLAYER, whose first answer
// opens the foreign advisor; in a network game the game's popup shows
// CIV_DESTROYED_BY_PLAYER_NO_MODAL instead. Any other screen gets the
// screen's popup set to VERBOSE_ and a summary SUMMARY_ of
// CIV_DESTROYED_BY_CIV (by a killer it has met) or CIV_DESTROYED, whose click
// opens the advisor. A dead one that was in play gives the killer's palace
// its upgrade 0x8000000. The popup and the keys' texts are the original's
// locals, 0x26c0, 0x2700 and 0x2740 below the entry esp.
void main_screen_civ_destroyed(rc::Cpu& c, MainScreen self, int32_t dead, int32_t killer) {
	constexpr uint32_t depth = 0x2754;
	const uint32_t entry = c.esp;
	const uint32_t popup = entry - popup_at, key = entry - 0x2700, text = entry - 0x2740;
	const auto param = [&](uint32_t i, uint32_t s) { call_at(c, depth, civ3_text_param_string, {i, s, none, none}); };
	const auto player_of = [&](int32_t k) { return Player(c, globals::players + u32(k) * uint32_t{sizeof(Player::Layout)}); };
	const auto of = [&](uint32_t global, int32_t k, uint32_t off = 0) {
		return Field<int32_t>(c.mem, global + u32(k) * uint32_t{sizeof(Player::Layout)} + off);
	};
	// The text's parameters' two -1s go first, the names' calls below them.
	param(0, direct_at<players::civ_noun>(c, depth + 8, player_of(dead)).addr);
	if (killer > 0) param(1, direct_at<players::civ_adjective>(c, depth + 8, player_of(killer)).addr);
	const int32_t s = self.screen_player();
	const int32_t gov = of(globals::players_government, s);
	const int32_t gender = direct_at<players::leader_gender>(c, depth + 8, player_of(s));
	param(2, direct_at<biq::government::leader_title>(c, depth + 8, globals::leader_titles, gov, gender).addr);
	const int32_t level = of(globals::players_culture, dead, 0x1c);
	param(3, u32(level) * 64 + the_scenario(c).rules().culture_level_names().get());

	if (killer == self.screen_player()) {
		ui::construct_game_popup(c, depth, GamePopup(c, popup));
		if (call_at(c, depth, civ3_is_multiplayer) & 0xff) {
			const uint32_t form = call_at(c, depth, civ3_get_popup_form);
			method_at(c, depth, civ3_popup_form_set_text, form, {globals::script_path, globals::str_civ_destroyed_by_player_no_modal, none, 0, 0x4000, 0});
			method_at(c, depth, civ3_popup_show, form, {0, 0});
		} else {
			virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_civ_destroyed_by_player, none, 0, 0, 0});
			if (method_at(c, depth, civ3_popup_show, popup, {0, 0}) == 0) method_at(c, depth, civ3_advisors_open, globals::advisors, {3});
		}
		ui::destroy_game_popup(c, depth, GamePopup(c, popup));
	} else {
		const bool met = killer > 0 && (of(globals::players_contact, s, u32(killer) * 4) & Player::has_contact);
		rc::wr8(c.mem, key, 0);
		copy_str(c, key, met ? globals::str_civ_destroyed_by_civ : globals::str_civ_destroyed);
		rc::wr8(c.mem, text, 0);
		copy_str(c, text, globals::str_verbose_prefix);
		copy_str(c, text + u32(std::strlen(ptr(c, text))), key);
		const uint32_t screen_popup = self.addr + MainScreen::popup_at;
		virtual_at(c, depth, screen_popup, Popup::text_slot, {globals::script_path, text, none, 0, 0, 0});
		rc::wr8(c.mem, text, 0);
		copy_str(c, text, globals::str_summary_prefix);
		copy_str(c, text + u32(std::strlen(ptr(c, text))), key);
		method_at(c, depth, civ3_main_gui_show_notice, self.addr + MainScreen::main_gui_at, {text, entries::summary_open_foreign_advisor});
	}
	if (of(globals::players_id, dead) != 0)
		method_at(c, depth, civ3_palace_earn_upgrade, globals::palaces + u32(killer) * 0xb0, {0x8000000});
}

namespace {

// The player popup's destructor as the original inlines it: the choices'
// list's members, its text's list whole and its other list's arena part, and
// both buttons' members.
constexpr GamePopupInlines player_inlines{Inline::once, Inline::whole, Inline::once, Inline::once, Inline::once};

} // namespace

namespace {

// The clean map popup's destructor as the original inlines it: the choices'
// list's members, both lists' arena parts and both buttons' members.
constexpr GamePopupInlines clean_map_inlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once};
// Its check boxes in order, each with the clean map's bits it stands for
// (the first the three of 1 to 3 together).
constexpr uint32_t clean_map_boxes[] = {0xe, 0x10, 0x4000, 0x20, 0x80, 0x400, 0x800, 0x1000, 0x40, 0x8000, 0x200, 0x2000, 0x10000};
// The debug bit of the clean map's being on.
constexpr uint32_t clean_map_on = 1;

} // namespace

void main_screen_clean_map_popup(rc::Cpu& c, MainScreen self) {
	// A popup on the stack where the original has it (CLEAN_MAP_PREFS),
	// its boxes checked by the map's bits; what was chosen becomes the
	// map's bits and the game's, which the setup's file keeps. With the
	// clean map on, the map is drawn anew where they changed; else it is
	// turned on and the screen redrawn.
	constexpr uint32_t depth = 0x26d0, popup_at = 0x26c0;
	const uint32_t popup = c.esp - popup_at;
	construct_game_popup(c, depth, GamePopup(c, popup));
	const uint32_t old = rc::rd32(c.mem, globals::clean_map_bits);
	method_at(c, depth, civ3_popup_form_set_text, popup, {globals::script_path, globals::str_clean_map_prefs, 0xffffffff, 0, 0x41, 0});
	for (uint32_t k = 0; k < std::size(clean_map_boxes); ++k) {
		const uint32_t checked = method_at(c, depth, civ3_popup_checked, popup);
		const uint32_t bit = 1u << k;
		method_at(c, depth, civ3_popup_set_checked, popup, {old & clean_map_boxes[k] ? checked | bit : checked & ~bit});
	}
	if (static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0})) >= 0) {
		uint32_t bits = old;
		for (uint32_t k = 0; k < std::size(clean_map_boxes); ++k) {
			const uint32_t checked = method_at(c, depth, civ3_popup_checked, popup);
			bits = (checked >> k) & 1 ? bits | clean_map_boxes[k] : bits & ~clean_map_boxes[k];
		}
		rc::wr32(c.mem, globals::clean_map_bits, bits);
		rc::wr32(c.mem, globals::clean_map, bits);
		call_at(c, depth, civ3_prefs_write_setup);
		const Game game = the_game(c);
		const auto network = [&] {
			if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() = game.debug_bits() & ~0x0cu;
		};
		network();
		if (game.debug_bits() & clean_map_on) {
			if (bits != old) Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
		} else {
			rc::wr32(c.mem, globals::clean_map_bits, rc::rd32(c.mem, globals::clean_map));
			network();
			game.debug_bits() = game.debug_bits() & clean_map_on ? game.debug_bits() & ~clean_map_on : game.debug_bits() | clean_map_on;
			virtual_at(c, depth, self.addr, 0x124);
		}
	}
	destruct_game_popup<clean_map_inlines>(c, depth, GamePopup(c, popup));
}

// The clean map turned on or off (Ctrl-M's, the game menu's): the map's
// bits the game's, the network game's debug bits 2 and 3 cleared, the debug
// bit of the clean map toggled, and the screen redrawn (its slot 0x124, a
// tail call), as the clean map's popup does where it was off.
void main_screen_toggle_clean_map(rc::Cpu& c, MainScreen self) {
	rc::wr32(c.mem, globals::clean_map_bits, rc::rd32(c.mem, globals::clean_map));
	const Game game = the_game(c);
	if (static_cast<uint8_t>(call_at(c, 4, civ3_is_multiplayer))) game.debug_bits() = game.debug_bits() & ~0x0cu;
	game.debug_bits() = game.debug_bits() & clean_map_on ? game.debug_bits() & ~clean_map_on : game.debug_bits() | clean_map_on;
	virtual_at(c, 0, self.addr, 0x124);
}

// The game menu's load: where the turn waits for its end, the Load dialog;
// where it loaded nothing, the start's preparation where one is pending,
// the map's zoom from the preferences, and the map to be drawn anew.
void main_screen_load_game(rc::Cpu& c, MainScreen self) {
	constexpr uint32_t depth = 4;
	if (!self.turn_waiting()) return;
	if (call_at(c, depth, civ3_load_game_dialog, {0})) return;
	if (rc::rd32(c.mem, globals::start_pending)) call_at(c, depth, civ3_game_prepare_start);
	const auto zoom = call_at(c, depth, civ3_prefs_read_int, {globals::str_map_zoom, 0, 0});
	rc::wr8(c.mem, globals::map_zoomed, zoom != 0 ? 1 : 0);
	Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
}

void main_screen_cities_popup(rc::Cpu& c, MainScreen self) {
	// A popup of the cities on tiles the screen's player has explored, by
	// name (a name list on the stack sorts them), another player's within
	// brackets and its owner after it, a capital's name within braces; or a
	// text that there are none. The city picked is centred on. The list and
	// the popup are where the original has them.
	constexpr uint32_t depth = 0x2718, after = 0x2708, list_at = 0x26fc, popup_at = 0x26c0;
	constexpr uint32_t no_cities = 0x7dc, title = 0x7d8;
	const NameList list(c, c.esp - list_at);
	const uint32_t popup = c.esp - popup_at;
	list.vbtable() = globals::name_list_vbtable;
	list.base_vtable() = globals::arena_object_vtable;
	list.base_arena() = rc::rd32(c.mem, globals::object_arena);
	rc::wr32(c.mem, globals::object_arena, 0);
	method_at(c, depth, civ3_name_list_base_construct, list.addr, {0});
	list.vtable() = globals::name_list_vtable;
	rc::wr32(c.mem, list.addr + 4 + rc::rd32(c.mem, list.vbtable() + 4), globals::name_list_vbase_vtable);
	construct_game_popup(c, depth, GamePopup(c, popup));
	method_at(c, depth, civ3_popup_clear_choices, popup, {0x42, 0});
	const IdList cities = the_city_list(c);
	const auto label = [&](uint32_t at) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + at)});
	};
	bool none = true;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city(c, cities.object(id));
		if (!city) continue;
		const Tile t(c, call_at(c, depth, civ3_tile_at, {u32(city.x()), u32(city.y())}));
		if (!(t.explored() & (1u << (player(c, u32(self.screen_player())).id() & 0x1f)))) continue;
		list.name().set(city.name().addr);
		list.unknown_20() = 0;
		list.tag() = 0;
		method_at(c, depth, civ3_name_list_add, list.addr, {u32(id)});
		none = false;
	}
	if (none) {
		method_at(c, depth, civ3_popup_add_text, popup, {label(no_cities), 0});
	} else {
		method_at(c, depth, civ3_name_list_sort, list.addr, {0});
		if (list.count() - 1 >= 0) {
			list.index() = 0;
			list.cursor() = list.first().get();
		}
		const auto at_cursor = [&] { return list.first() ? static_cast<int32_t>(rc::rd32(c.mem, list.cursor() + 4)) : 0; };
		const auto append = [&](uint32_t text) {
			uint32_t end = globals::temp_str;
			while (rc::rd8(c.mem, end)) ++end;
			for (;; ++text, ++end) {
				const uint8_t b = rc::rd8(c.mem, text);
				rc::wr8(c.mem, end, b);
				if (!b) break;
			}
		};
		for (int32_t k = 0; k < list.count(); ++k) {
			const City city(c, cities.object(at_cursor()));
			rc::wr8(c.mem, globals::temp_str, 0);
			const int32_t owner = city.owner();
			const bool others = owner != self.screen_player();
			const bool capital = city.id() == Field<int32_t>(c.mem, globals::players_capital + u32(owner) * sizeof(PlayerLayout));
			if (others) append(globals::str_open_bracket);
			if (capital) append(globals::str_open_brace);
			append(city.name().addr);
			if (capital) append(globals::str_close_brace);
			if (others) {
				append(globals::str_bracket_paren);
				append(method_at(c, depth, civ3_player_civ_formal_name, player(c, u32(owner)).addr));
				append(globals::str_paren_bracket);
			}
			method_at(c, depth, civ3_popup_add_choice, popup + Popup::choices_at, {globals::temp_str, u32(at_cursor())});
			method_at(c, depth, civ3_name_list_next, list.addr);
		}
	}
	method_at(c, depth, civ3_popup_set_title, popup, {label(title)});
	const int32_t picked = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0}));
	if (picked >= 0)
		if (const City city{c, cities.object(picked)})
			method_at(c, after, civ3_main_screen_center_on, self.addr, {u32(city.x()), u32(city.y()), 0, 0, 0});
	destroy_game_popup(c, after, GamePopup(c, popup));
	list.vtable() = globals::name_list_vtable;
	rc::wr32(c.mem, list.addr + 4 + rc::rd32(c.mem, list.vbtable() + 4), globals::name_list_vbase_vtable);
	method_at(c, after, civ3_name_list_clear, list.addr);
	list.index() = 0;
	method_at(c, after, civ3_name_list_base_destruct, list.addr + 0x1c);
	rc::wr32(c.mem, globals::object_arena, list.base_arena());
}

void main_screen_go_to_city_popup(rc::Cpu& c, MainScreen self, Unit u) {
	// The screen player's cities `u` can go to, in a popup (GOTO_CITY) by
	// name (a name list on the stack sorts them): a land unit's on its
	// landmass; a sea unit's beside a water landmass of those beside it, or
	// beside its own where it is on one but none beside it is; an air unit's
	// it can rebase to. The one picked is its go-to's end (an air unit
	// rebases there). The list, the popup and the landmasses found are where
	// the original has them; the original keeps 4 of those before the popup,
	// whose first bytes the rest take, and reads them back after it made it.
	constexpr uint32_t depth = 0x2738, inner = 0x2740, list_at = 0x270c, popup_at = 0x26c0, found_at = 0x26d0;
	constexpr uint32_t dx = 0x2718, dy = 0x271c;
	constexpr uint32_t sea_label = 0x7e8, air_label = 0x7e0, land_label = 0x7e4;
	const NameList list(c, c.esp - list_at);
	const uint32_t popup = c.esp - popup_at, found = c.esp - found_at;
	list.vbtable() = globals::name_list_vbtable;
	list.base_vtable() = globals::arena_object_vtable;
	list.base_arena() = rc::rd32(c.mem, globals::object_arena);
	rc::wr32(c.mem, globals::object_arena, 0);
	method_at(c, depth, civ3_name_list_base_construct, list.addr, {0});
	list.vtable() = globals::name_list_vtable;
	const auto vbase = [&] { return list.addr + 4 + rc::rd32(c.mem, list.vbtable() + 4); };
	rc::wr32(c.mem, vbase(), globals::name_list_vbase_vtable);
	if (!u) {
		method_at(c, depth, civ3_arena_list_destruct, list.addr + offsetof(NameListLayout, base_vtable));
		rc::wr32(c.mem, globals::object_arena, list.base_arena());
		return;
	}
	const Map map = the_map(c);
	const auto tile = [&](int32_t x, int32_t y) {
		const uint32_t index = (u32(static_cast<int32_t>(map.width()) >> 1) * u32(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff;
		return Tile(c, method_at(c, inner, civ3_map_tile, globals::map, {index}));
	};
	const auto landmass = [&](const Tile& t) { return static_cast<int32_t>(static_cast<int16_t>(virtual_at(c, inner, t.addr, Tile::get_landmass))); };
	const auto water = [&](const Tile& t) { return static_cast<uint8_t>(virtual_at(c, inner, t.addr, Tile::is_water)) != 0; };
	const auto neighbor = [&](int32_t k, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		call_at(c, inner, civ3_neighbor_offset, {u32(k), c.esp - dx, c.esp - dy});
		nx = static_cast<int32_t>(method_at(c, inner, civ3_map_wrap_x, globals::map, {u32(x + static_cast<int32_t>(rc::rd32(c.mem, c.esp - dx)))}));
		ny = static_cast<int32_t>(method_at(c, inner, civ3_map_wrap_y, globals::map, {u32(y + static_cast<int32_t>(rc::rd32(c.mem, c.esp - dy)))}));
	};
	const auto found_at_index = [&](int32_t j) { return static_cast<int32_t>(rc::rd32(c.mem, found + 4 * u32(j))); };
	const int32_t x = u.x(), y = u.y();
	const int32_t kind = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())].unit_class();
	int32_t count = 0;
	// A sea unit off the land's waters: the water landmasses beside it.
	if (kind == biq::UnitType::sea && (map.largest_sea() == -1 || landmass(tile(x, y)) < map.largest_sea())) {
		for (int32_t k = 1; k < 9; ++k) {
			int32_t nx, ny;
			neighbor(k, x, y, nx, ny);
			if (!static_cast<uint8_t>(method_at(c, inner, civ3_map_in_bounds, globals::map, {u32(nx), u32(ny)}))) continue;
			if (!water(tile(nx, ny))) continue;
			bool fresh = true;
			for (int32_t j = 0; j < count; ++j)
				if (landmass(tile(nx, ny)) == found_at_index(j)) fresh = false;
			if (!fresh) continue;
			rc::wr32(c.mem, found + 4 * u32(count), u32(landmass(tile(nx, ny))));
			++count;
		}
	}
	construct_game_popup(c, inner, GamePopup(c, popup));
	method_at(c, inner, civ3_popup_form_set_text, popup, {globals::script_path, globals::str_goto_city, 0xffffffff, 0, 0x40, 0});
	const IdList cities = the_city_list(c);
	const int32_t screen = self.screen_player();
	bool none = true;
	const auto add = [&](const City& city, int32_t id) {
		list.name().set(city.name().addr);
		list.unknown_20() = 0;
		list.tag() = 0;
		none = false;
		method_at(c, inner, civ3_name_list_add, list.addr, {u32(id)});
	};
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city(c, cities.object(id));
		if (!city || int32_t{city.owner()} != screen) continue;
		const int32_t cx = city.x(), cy = city.y();
		if (kind == biq::UnitType::land) {
			const Tile there = tile(cx, cy), here = tile(x, y);
			const int16_t theirs = static_cast<int16_t>(landmass(there));
			if (theirs == static_cast<int16_t>(landmass(here))) add(city, id);
		} else if (kind == biq::UnitType::sea) {
			bool open = true;
			for (int32_t k = 1; k < 9; ++k) {
				int32_t nx, ny;
				neighbor(k, cx, cy, nx, ny);
				if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height() || !open) continue;
				if (!water(tile(nx, ny))) continue;
				if (count) {
					for (int32_t j = 0; j < count; ++j) {
						if (landmass(tile(nx, ny)) == found_at_index(j)) {
							add(city, id);
							open = false;
						}
					}
				} else {
					const Tile there = tile(nx, ny), here = tile(x, y);
					const int16_t theirs = static_cast<int16_t>(landmass(there));
					if (theirs == static_cast<int16_t>(landmass(here))) {
						add(city, id);
						open = false;
					}
				}
			}
		} else if (kind == biq::UnitType::air) {
			if (static_cast<uint8_t>(method_at(c, inner, civ3_unit_check_rebase_target, u.addr, {u32(cx), u32(cy)}))) add(city, id);
		}
	}
	const auto label = [&](uint32_t at) {
		return method_at(c, inner, civ3_text_buffer_check_ptr, globals::text_buffer, {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + at)});
	};
	if (none) {
		const uint32_t at = kind == biq::UnitType::sea ? sea_label : kind == biq::UnitType::air ? air_label : land_label;
		method_at(c, inner, civ3_popup_add_text, popup, {label(at), 0});
	} else {
		method_at(c, inner, civ3_name_list_sort, list.addr, {0});
		if (list.count() - 1 >= 0) {
			list.index() = 0;
			list.cursor() = list.first().get();
		}
		for (int32_t k = 0; k < list.count(); ++k) {
			uint32_t id = 0, text = 0;
			if (list.first()) {
				id = rc::rd32(c.mem, list.cursor() + 4);
				text = rc::rd32(c.mem, rc::rd32(c.mem, list.cursor() + 8) + 4);
			}
			method_at(c, inner, civ3_popup_add_choice, popup + Popup::choices_at, {text, id});
			method_at(c, inner, civ3_name_list_next, list.addr);
		}
	}
	const int32_t picked = static_cast<int32_t>(method_at(c, inner, civ3_popup_show, popup, {0, 0}));
	if (const City city{c, cities.object(picked)}; city && !none) {
		const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, inner, civ3_is_multiplayer)) != 0; };
		const int32_t cx = city.x(), cy = city.y();
		if (kind == biq::UnitType::air) {
			if (multiplayer())
				method_at(c, inner, civ3_mp_send_air_action, globals::mp_object, {u32(u.id()), u32(cx), u32(cy), 4});
			else
				method_at(c, inner, civ3_unit_rebase, u.addr, {u32(cx), u32(cy)});
		} else if (multiplayer()) {
			method_at(c, inner, civ3_mp_send_goto, globals::mp_object, {u.addr, u32(cx), u32(cy)});
		} else {
			method_at(c, inner, civ3_unit_set_state, u.addr, {Unit::go_to});
			u.goto_x() = cx;
			u.goto_y() = cy;
		}
	}
	destruct_game_popup<clean_map_inlines>(c, inner, GamePopup(c, popup));
	// The list's destructor inlined whole: its own vtables and clear, then its
	// base's and clear again.
	list.vtable() = globals::name_list_vtable;
	rc::wr32(c.mem, vbase(), globals::name_list_vbase_vtable);
	method_at(c, inner, civ3_name_list_clear, list.addr);
	list.index() = 0;
	list.vtable() = globals::name_list_base_vtable;
	rc::wr32(c.mem, vbase(), globals::name_list_base_vbase_vtable);
	method_at(c, inner, civ3_name_list_clear, list.addr);
	rc::wr32(c.mem, globals::object_arena, list.base_arena());
}

int32_t main_screen_choose_player(rc::Cpu& c, MainScreen, int32_t chosen, int32_t first) {
	// A popup on the stack where the original has it ("EDITORWHO"), of the
	// civilizations' nouns of the players in the game from `first` on,
	// `chosen` selected where it is one; gives the player picked, or -1.
	constexpr uint32_t depth = 0x26d0, popup_at = 0x26c0;
	const uint32_t popup = c.esp - popup_at;
	construct_game_popup(c, depth, GamePopup(c, popup));
	rc::wr32(c.mem, globals::popup_player_list, 6);
	c.ecx = popup;
	call_indirect_at(c, depth, rc::rd32(c.mem, globals::popup_vtable + Popup::text_slot),
	                 {globals::script_path, globals::str_editor_who, 0xffffffff, 0, 0x40, 0});
	const Game game = the_game(c);
	for (int32_t p = first; p < static_cast<int32_t>(Player::count); ++p) {
		const Player who = player(c, u32(p));
		if (!(game.player_bits() & (1u << (who.id() & 0x1f)))) continue;
		const uint32_t noun = method_at(c, depth, civ3_player_civ_noun, who.addr);
		method_at(c, depth, civ3_popup_add_choice, popup + Popup::choices_at, {noun, u32(p)});
	}
	if (chosen >= 0) Popup(c, popup).preset() = chosen;
	const int32_t picked = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0}));
	rc::wr32(c.mem, globals::popup_player_list, 0);
	destruct_game_popup<player_inlines>(c, depth, GamePopup(c, popup));
	return picked;
}

// (0x0056b040) The screen player's password changed (Ctrl+P), in a
// hotseat or email game: where it has one, it is asked for first
// (MP_RETRIEVE_PASSWORD), and a cancel ends it, an answer that is neither
// its password nor the game's (MP_INVALID_PASSWORD) too; then the new one
// is asked for (MP_ENTER_PASSWORD), which a cancel clears. The prompts
// name the player by its custom formal name, else its civilization's
// name.
void player_change_password(rc::Cpu& c, Player self) {
	constexpr uint32_t depth = 0x14;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const Game game = the_game(c);
	if (!game.is_offline_mp() && !game.is_pbem()) return;
	const auto me = [&] { return player(c, rc::rd32(c.mem, globals::screen_player)); };
	const auto name = [&] {
		const Player p = me();
		if (rc::rd8(c.mem, p.custom_formal_name().addr)) return p.custom_formal_name().addr;
		const uint32_t civ = rc::rd32(c.mem, globals::scenario_civilizations) + 0x974 * u32(p.race());
		return virtual_at(c, depth, civ, biq::Civilization::get_name);
	};
	const auto text = [&](uint32_t at) { return reinterpret_cast<const char*>(c.mem + at); };
	if (std::strcmp(text(self.password().addr), text(globals::str_none)) != 0) {
		call_at(c, depth, civ3_text_param_string, {1, name(), ~0u, ~0u});
		method_at(c, depth, civ3_popup_form_set_text, popup,
		          {globals::script_path, globals::str_mp_retrieve_password, 0xe4, globals::str_none, 0x44, 0});
		if (method_at(c, depth, civ3_popup_show, popup, {0, 0})) return;
		if (std::strcmp(text(globals::entered_text), text(me().password().addr)) != 0 &&
		    std::strcmp(text(globals::entered_text), text(game.password().addr)) != 0) {
			virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_mp_invalid_password, ~0u, 0, 0, 0});
			method_at(c, depth, civ3_popup_show, popup, {0, 0});
			return;
		}
	}
	call_at(c, depth, civ3_text_param_string, {1, name(), ~0u, ~0u});
	virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_mp_enter_password, 0xe4, globals::str_none, 0x44, 0});
	const bool cancelled = method_at(c, depth, civ3_popup_show, popup, {0, 0}) != 0;
	const char* const from = cancelled ? text(globals::str_none) : text(globals::entered_text);
	civ3::guest_copy(c.mem, me().password().addr, from, std::strlen(from) + 1);
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_map_message, civ3::ui::main_screen_map_message);
CIV3_ADAPTER(main_screen_choose_player, civ3::ui::main_screen_choose_player);
CIV3_ADAPTER(main_screen_cities_popup, civ3::ui::main_screen_cities_popup);
CIV3_ADAPTER(main_screen_go_to_city_popup, civ3::ui::main_screen_go_to_city_popup);
CIV3_ADAPTER(main_screen_clean_map_popup, civ3::ui::main_screen_clean_map_popup);
CIV3_ADAPTER(main_screen_toggle_clean_map, civ3::ui::main_screen_toggle_clean_map);
CIV3_ADAPTER(main_screen_load_game, civ3::ui::main_screen_load_game);
CIV3_ADAPTER(main_screen_right_click_tile, civ3::ui::main_screen_right_click_tile);
CIV3_ADAPTER(main_screen_next_unit, civ3::ui::main_screen_next_unit);
CIV3_ADAPTER(main_screen_assemble_units, civ3::ui::main_screen_assemble_units);
CIV3_ADAPTER(main_screen_select_unit, civ3::ui::main_screen_select_unit);
CIV3_ADAPTER(main_screen_end_human_turn, civ3::ui::main_screen_end_human_turn);
CIV3_ADAPTER(main_screen_confirm_population_unit, civ3::ui::main_screen_confirm_population_unit);
CIV3_ADAPTER(main_screen_key_down, civ3::ui::main_screen_key_down);
CIV3_ADAPTER(main_screen_debug_key, civ3::ui::main_screen_debug_key);
CIV3_ADAPTER(main_screen_perform_action, civ3::ui::main_screen_perform_action);
CIV3_ADAPTER(main_screen_civ_destroyed, civ3::ui::main_screen_civ_destroyed);
CIV3_ADAPTER(main_screen_open_right_click_menu, civ3::ui::main_screen_open_right_click_menu);
CIV3_ADAPTER(open_tile_info, civ3::ui::open_tile_info);
CIV3_ADAPTER(player_change_password, civ3::ui::player_change_password);

// The deleting destructor (its vtable's only slot) of the main screen's
// member at 0x4d70, a class of that vtable and the current unit (0x4d74):
// its vtable put back and the unit cleared, as its destructor does
// (0x004ee550), then operator delete where bit 0 of the flags is set.
CIV3_THISCALL(current_unit_holder_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	rc::wr32(c.mem, self, civ3::globals::current_unit_holder_vtable);
	rc::wr32(c.mem, self + 4, 0);
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}
