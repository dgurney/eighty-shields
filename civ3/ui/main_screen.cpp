// The main screen's methods (civ3/include/civ3/ui/main_screen.h,
// docs/re/interface.md, "The main screen").

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(play_sound_effect);
CIV3_RECOMPILED(map_message_show);
CIV3_RECOMPILED(main_screen_unit_at);
CIV3_RECOMPILED(main_screen_production_menu);
CIV3_RECOMPILED(main_screen_open_right_click_menu);
CIV3_RECOMPILED(open_tile_info);
CIV3_RECOMPILED(unit_in_contact_with);
CIV3_RECOMPILED(unit_can_move);
CIV3_RECOMPILED(main_screen_tile_on_screen);
CIV3_RECOMPILED(main_screen_center_on);
CIV3_RECOMPILED(game_prepare_screens);
CIV3_RECOMPILED(pump_frame);
CIV3_RECOMPILED(animator_wait);
CIV3_RECOMPILED(unit_id_list_append);
CIV3_RECOMPILED(unit_id_list_insert);
CIV3_RECOMPILED(main_screen_mode_reset);
CIV3_RECOMPILED(main_screen_mode_cursor);
CIV3_RECOMPILED(main_screen_tile_from_point);
CIV3_RECOMPILED(main_screen_mode_target);
CIV3_RECOMPILED(main_screen_mode_path);
CIV3_HAND_WRITTEN(popup_construct);
CIV3_HAND_WRITTEN(popup_show);
CIV3_RECOMPILED(popup_part_construct);
CIV3_RECOMPILED(popup_part_destruct);
CIV3_RECOMPILED(popup_base_destruct);
CIV3_RECOMPILED(table_destruct);
CIV3_RECOMPILED(popup_1674_destruct);
CIV3_RECOMPILED(popup_1bec_destruct);
CIV3_RECOMPILED(name_list_clear);
CIV3_RECOMPILED(name_list_base_destruct);
CIV3_RECOMPILED(popup_13a8_destruct);
CIV3_RECOMPILED(button_destruct_members);
CIV3_RECOMPILED(button_base_destruct);
CIV3_RECOMPILED(popup_5a4_destruct);
CIV3_RECOMPILED(text_param_string);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

// Whether the debug bits show everything, which a network game clears in
// the game first.
bool reveals_all(rc::Cpu& c) {
	const Game game = the_game(c);
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer))) game.debug_bits() &= ~network_cleared;
	return (game.debug_bits() & reveal_all) != 0;
}

// The unit of an id in the unit list, or none.
Unit unit_of(rc::Cpu& c, int32_t id) { return find_unit(the_unit_list(c), id); }

// The debug bit that keeps the animator from waiting for a unit off the
// screen [guess: no animations].
constexpr uint32_t no_animation = 0x02;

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

// A popup on the stack (0x26b4 bytes, popup_at below the entry esp, where
// the originals have it; their calls go below their frames, `depth`), as
// the originals construct it and inline its destructor (popup_destruct,
// Steam 0x00427180), its lists' and its buttons'.
constexpr uint32_t popup_at = 0x26c0;
constexpr uint32_t popup_part = 0x2138, popup_part_vtable = 0x274, popup_part_flag = 0x2134;
constexpr uint32_t popup_text_slot = 0x170, none = 0xffffffffu;

void construct_popup(rc::Cpu& c, uint32_t depth, uint32_t popup) {
	method_at(c, depth, civ3_popup_construct, popup);
	method_at(c, depth, civ3_popup_part_construct, popup + popup_part);
	rc::wr32(c.mem, popup, globals::popup_vtable);
	rc::wr32(c.mem, popup + popup_part_vtable, globals::popup_part_vtable);
	rc::wr8(c.mem, popup + popup_part_flag, 0);
}

void destruct_popup(rc::Cpu& c, uint32_t depth, uint32_t popup) {
	method_at(c, depth, civ3_popup_part_destruct, popup + popup_part);
	rc::wr32(c.mem, popup, globals::popup_base_vtable);
	rc::wr32(c.mem, popup + popup_part_vtable, globals::popup_part_base_vtable);
	method_at(c, depth, civ3_popup_base_destruct, popup);
	method_at(c, depth, civ3_table_destruct, popup + 0x1f1c);
	method_at(c, depth, civ3_popup_1674_destruct, popup + 0x1674);
	method_at(c, depth, civ3_popup_1bec_destruct, popup + 0x1bec);
	method_at(c, depth, civ3_popup_part_destruct, popup + 0x1674);
	// A name list: its own destructor, then its arena object's, which gives
	// the arena back.
	const auto name_list = [&](uint32_t list) {
		const NameList l(c, list);
		l.vtable() = globals::name_list_vtable;
		rc::wr32(c.mem, list + 4 + rc::rd32(c.mem, l.vbtable() + 4), globals::name_list_vbase_vtable);
		method_at(c, depth, civ3_name_list_clear, list);
		l.index() = 0;
		method_at(c, depth, civ3_name_list_base_destruct, list + 0x1c);
		rc::wr32(c.mem, globals::object_arena, l.base_arena());
		l.base_vtable() = globals::arena_object_vtable;
	};
	name_list(popup + 0x1418);
	name_list(popup + 0x13e8);
	rc::wr32(c.mem, popup + 0x13a8, globals::popup_13a8_vtable);
	method_at(c, depth, civ3_popup_13a8_destruct, popup + 0x13a8);
	for (const uint32_t button : {popup + 0xcb0, popup + 0x5dc}) {
		rc::wr32(c.mem, button, globals::button_vtable);
		rc::wr32(c.mem, button + 0x274, globals::button_part_vtable);
		method_at(c, depth, civ3_button_destruct_members, button);
		method_at(c, depth, civ3_button_base_destruct, button);
	}
	method_at(c, depth, civ3_popup_5a4_destruct, popup + 0x5a4);
	method_at(c, depth, civ3_popup_part_destruct, popup);
}

// The map's drag state that a click leaves (map_drag): no drag, its
// fields cleared, its 0x4 set and its 0x18 flag [guess].
void reset_drag(rc::Cpu& c) {
	for (const uint32_t at : {0x00u, 0x0cu, 0x10u, 0x14u}) rc::wr32(c.mem, globals::map_drag + at, 0);
	rc::wr32(c.mem, globals::map_drag + 0x04, 1);
	rc::wr8(c.mem, globals::map_drag + 0x08, 0);
	rc::wr8(c.mem, globals::map_drag + 0x18, 1);
}

} // namespace

void main_screen_map_message(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, gaddr<const char> key,
                             int32_t flag) {
	call(c, civ3_play_sound_effect, {0x17});
	for (uint32_t k = 0; k < 50; ++k) {
		const MapMessage m = self.map_messages()[k];
		if (m.shown()) {
			// Shown its time: unsigned, as the clock wraps.
			if (call_import(c, imports::timeGetTime) - m.shown_at() <= m.duration()) continue;
			m.shown() = 0;
		}
		call_method(c, civ3_map_message_show, m.addr, {u32(x), u32(y), key.addr, u32(flag)});
		return;
	}
}

void main_screen_right_click_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy) {
	const City city = direct<map::city_at>(c, x, y);
	const uint32_t unit = call_method(c, civ3_main_screen_unit_at, self.addr, {u32(x), u32(y), 0});
	const bool own_city = city.addr && (city.owner() == self.player() || reveals_all(c));
	bool known_unit = false;
	if (unit) {
		const int32_t p = self.player();
		known_unit = reveals_all(c);
		if (!known_unit) {
			// Seen by the player now on the unit's tile, by tile_at.
			const Unit u(c, unit);
			uint32_t seen = 0;
			for (uint32_t k = 0; k < 3; ++k) seen |= direct<map::tile_at>(c, u.x(), u.y()).visible()[k];
			seen |= direct<map::tile_at>(c, u.x(), u.y()).visible_by_recon();
			const uint32_t bit = 1u << (static_cast<uint32_t>(player(c, u32(p)).id().get()) & 31);
			known_unit = (seen & bit) || static_cast<uint8_t>(call_method(c, civ3_unit_in_contact_with, unit, {u32(p)}));
		}
	}
	const bool shift = (call_import(c, imports::GetAsyncKeyState, {0x10}) >> 8) & 0xff;
	if (shift && own_city)
		call_method(c, civ3_main_screen_production_menu, self.addr, {city.addr, u32(sx), u32(sy)});
	else if (own_city || known_unit)
		call_method(c, civ3_main_screen_open_right_click_menu, self.addr, {u32(x), u32(y), u32(sx), u32(sy)});
	else
		call_method(c, civ3_open_tile_info, globals::tile_info, {u32(sx), u32(sy), u32(self.player())});
	reset_drag(c);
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
		if (u.addr && u.owner() == self.player() && static_cast<uint8_t>(call_method(c, civ3_unit_can_move, u.addr))) {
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
			if (!(game.debug_bits() & no_animation)) {
				self.animator_flags() |= 1;
				if (!multiplayer())
					call_method(c, civ3_animator_wait, self.addr + MainScreen::animator_at, {300, 0});
				self.animator_flags() &= ~1u;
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
			px = plus(self.tile_x_max(), self.tile_x_min()) / 2;
			py = plus(self.tile_y_max(), self.tile_y_min()) / 2;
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
			if (!u.addr || u.owner() != self.player() || u.unknown_24c()) continue;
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
	self.unknown_4dc0() = -1;
	if (self.unknown_4e80()) {
		self.unknown_4e80() = 0;
		rc::wr8(c.mem, globals::select_redraw, 1);
	}
	for (uint32_t k = 0; k < 4; ++k) self.unknown_4e84()[k] = -1;
	if (self.mode_5() || self.mode()) {
		// The tile under the mouse, which the callee writes into the
		// argument slot of `unit` and the local below the return address,
		// where the originals have them.
		constexpr uint32_t depth = 4;
		const uint32_t tile_x = c.esp - 4, tile_y = c.esp + 4;
		method_at(c, depth, civ3_main_screen_mode_reset, self.addr);
		if (self.mode())
			method_at(c, depth, civ3_main_screen_mode_cursor, self.addr,
			          {0, rc::rd32(c.mem, globals::unknown_00a749dc), rc::rd32(c.mem, globals::unknown_00a74980)});
		self.unknown_4ed4() = -1;
		if (method_at(c, depth, civ3_main_screen_tile_from_point, self.addr,
		              {u32(self.mouse_x()), u32(self.mouse_y()), tile_x, tile_y})) {
			method_at(c, depth, civ3_main_screen_mode_target, self.addr,
			          {rc::rd32(c.mem, tile_x), rc::rd32(c.mem, tile_y)});
			if (self.mode() && self.mode() != MainScreen::mode_7f00)
				method_at(c, depth, civ3_main_screen_mode_path, self.addr);
		}
		self.unknown_2fac4() = 1;
	}
	if (!self.loading()) call_virtual(c, self.addr + MainScreen::units_control_at, Window::refresh);
	if (self.unknown_4e94()) self.unknown_4e94() = 0;
	const Unit cur(c, self.current_unit());
	if (!cur.addr) return;
	const int32_t x = cur.x(), y = cur.y();
	if (!static_cast<uint8_t>(call_method(c, civ3_main_screen_tile_on_screen, self.addr, {u32(x), u32(y), 4, 6}))) {
		self.unknown_4ec8() = 0;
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

int32_t main_screen_confirm_population_unit(rc::Cpu& c, MainScreen, int32_t type, uint32_t city) {
	constexpr uint32_t depth = 0x26cc;
	const uint32_t popup = c.esp - popup_at;
	construct_popup(c, depth, popup);
	call_at(c, depth, civ3_text_param_string, {0, City(c, city).name().addr, none, none});
	call_at(c, depth, civ3_text_param_string, {1, type_name(c, type), none, none});
	virtual_at(c, depth, popup, popup_text_slot, {globals::script_path, globals::str_abandonbase, none, 0, 0, 0});
	const uint32_t chosen = method_at(c, depth, civ3_popup_show, popup, {0, 0});
	destruct_popup(c, depth, popup);
	return static_cast<int32_t>(chosen);
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_map_message, civ3::ui::main_screen_map_message);
CIV3_ADAPTER(main_screen_right_click_tile, civ3::ui::main_screen_right_click_tile);
CIV3_ADAPTER(main_screen_next_unit, civ3::ui::main_screen_next_unit);
CIV3_ADAPTER(main_screen_assemble_units, civ3::ui::main_screen_assemble_units);
CIV3_ADAPTER(main_screen_select_unit, civ3::ui::main_screen_select_unit);
CIV3_ADAPTER(main_screen_confirm_population_unit, civ3::ui::main_screen_confirm_population_unit);
