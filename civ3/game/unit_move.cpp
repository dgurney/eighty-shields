// A unit's moves (civ3/include/civ3/game/unit.h, docs/re/units.md,
// "Moving"): its orders set, the next step of its path, its step to a
// neighbouring tile and its move onto a tile, with what the move takes (a
// colony, an airbase, a camp, a hut, a flag carried home) and its sight;
// and an attack's war, the declaration it may bring and the battle. The
// code is the same in both releases but for the frames below and the order
// of a few calls of queries, which read only.
//
// The original reads the players' fields through the players_ globals
// where it indexes them by a player, and through the player's address
// where it has one; the hand-written code does the same, as the tester
// keeps the two apart. Where it passes the address of a local or of an
// argument slot (neighbor_offset's offsets, the walks' next slots, the
// attack's defender, the popup of a declaration of war), it stays where the
// original has it, and the calls are below it. The originals ask some
// queries again (whether the game is a network one, the screen player's
// sight of a tile, a unit's strengths); those are asked once.

#include "civ3/engine/animation.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(unit_escorters_next);
CIV3_RECOMPILED(unit_leave_group);
CIV3_RECOMPILED(unit_send_animation);
CIV3_RECOMPILED(unit_choose_stealth_target);
CIV3_RECOMPILED(unit_after_win);
CIV3_HAND_WRITTEN(unit_disembark);
CIV3_HAND_WRITTEN(unit_disembark_passengers);
CIV3_HAND_WRITTEN(unit_add_to_army);
CIV3_RECOMPILED(unit_animate_move);
CIV3_RECOMPILED(unit_in_contact_with);
CIV3_RECOMPILED(mp_send_leave_group);
CIV3_RECOMPILED(mp_send_war);
CIV3_RECOMPILED(mp_queue_attack);
CIV3_RECOMPILED(mp_send_attack);
CIV3_RECOMPILED(mp_fight);
CIV3_RECOMPILED(main_screen_show_tile);
CIV3_RECOMPILED(main_screen_redraw_explored_tile);
CIV3_RECOMPILED(main_screen_map_message);
CIV3_RECOMPILED(main_screen_unit_on_screen);
CIV3_RECOMPILED(animator_run);
CIV3_RECOMPILED(animator_start_battle);
CIV3_RECOMPILED(game_preferences_for);
CIV3_RECOMPILED(player_declare_war);
CIV3_RECOMPILED(player_civ_adjective);
CIV3_RECOMPILED(player_civ_noun);
CIV3_RECOMPILED(player_leader_name);
CIV3_RECOMPILED(player_leader_gender);
CIV3_RECOMPILED(player_is_enemy_unit);
CIV3_RECOMPILED(player_count_aggression);
CIV3_RECOMPILED(player_capture_camp);
CIV3_RECOMPILED(player_take_goody_hut);
CIV3_RECOMPILED(player_capture_city);
CIV3_RECOMPILED(player_spawn_at_capital);
CIV3_RECOMPILED(government_leader_title);
CIV3_RECOMPILED(race_player);
CIV3_RECOMPILED(palace_earn_upgrade);
CIV3_RECOMPILED(city_stop_working_tile);
CIV3_RECOMPILED(map_neighbor_index);
CIV3_RECOMPILED(map_remove_radar_tower);
CIV3_RECOMPILED(map_remove_outpost);
CIV3_RECOMPILED(tile_has_units);
CIV3_RECOMPILED(colony_remove);
CIV3_RECOMPILED(airfield_transfer);
CIV3_RECOMPILED(airfield_remove);
CIV3_RECOMPILED(find_nearest_city);
CIV3_RECOMPILED(id_list_grow);
CIV3_RECOMPILED(int_vector_size);
CIV3_RECOMPILED(replay_add);
CIV3_RECOMPILED(get_popup_form);
CIV3_RECOMPILED(popup_set_text_key);
CIV3_RECOMPILED(popup_form_set_text);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(popup_construct);
CIV3_RECOMPILED(popup_part_construct);
CIV3_RECOMPILED(popup_part_destruct);
CIV3_RECOMPILED(popup_base_destruct);
CIV3_RECOMPILED(table_destruct);
CIV3_RECOMPILED(popup_1674_destruct);
CIV3_RECOMPILED(popup_1bec_destruct);
CIV3_RECOMPILED(arena_list_destruct);
CIV3_RECOMPILED(popup_list_destruct);
CIV3_RECOMPILED(popup_13a8_destruct);
CIV3_RECOMPILED(button_destruct);
CIV3_RECOMPILED(popup_5a4_destruct);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);

namespace {

using civ3::Animation;
using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;
using civ3::TileUnits;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr int32_t no_type = -1;
constexpr uint32_t player_size = sizeof(Player::Layout);
// The abilities they test (UnitType's index).
constexpr uint32_t immobile = 0x0a, hidden_nationality = 0x11, army = UnitType::army;
// The orders (Unit::State) that set_state treats apart: a go-to the screen
// player watches, a sentry, the three it keeps without moves left, and the
// one it gives instead (no orders, its turn done [guess]).
constexpr int32_t no_orders = 0, fortify = 1, go_to = 0x10, sentry = 0x0f, state_1f = 0x1f, state_20 = 0x20,
                  state_21 = 0x21, turn_done = 0x22;
// The animations' kinds the moves queue (Animation::Kind): none, the idle
// one, and the camp's capture [guess: a victory].
constexpr int32_t kind_none = 0, kind_idle = Animation::idle, kind_9 = 9;
constexpr int32_t most_points = 9999;
// The flags of the step's cost (trade_net::movement_cost) and of the path's
// check of the next step: the terrain's cost alone, with the zone's rules.
constexpr uint32_t step_cost_flags = 0x80000080, path_cost_flags = 0x80000000;
// The game's flags of the scenario's flags (capture the flag) and of the
// flags' return to a victory location (Game::flags) [guess: the names].
constexpr uint32_t capture_the_flag = 0x4000, return_the_flag = 0x20000;
// The small wonder flag that lets an army carry one more unit.
constexpr int32_t carries_one_more = 4;
// The palace's upgrades that a taken camp and a battle earn its owner
// (palace_earn_upgrade) [guess: what they mark].
constexpr uint32_t palace_camp = 0x4000000, palace_city_battle = 0x10000000;
// The difficulties up to which they do.
constexpr int32_t camp_upgrade_difficulty = 4, battle_upgrade_difficulty = 1;
// The command a unit that stepped onto the main screen's view may be given
// (UnitType::Actions), for which the map redraws [guess: what it is].
constexpr uint32_t command_redraw = 0x20000002;
// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
// The kinds of aggression a move counts against an owner
// (player_count_aggression) [guess: taking what is theirs].
constexpr uint32_t aggression_taken = 2;
// The replay's kind of a flag brought home.
constexpr uint32_t replay_flag = 8;
// The neighbour index's ring of a city's area (map_neighbor_index's last
// argument).
constexpr uint32_t city_ring = 0x15;
// The tiles a unit's sight changes on: the 49 within 3 of it.
constexpr int32_t sight_tiles = 0x31;
// The splits of the treasury: of a positive treasury, by its own size, of
// none, by this.
constexpr uint32_t split_none = 0xd431;
constexpr int32_t split_offset = 0x3039, split_none_offset = 0x8235;
// The popup's part (Steam 0x0062b5a0's popup), and the vtable slot through
// which it sets its text.
constexpr uint32_t popup_part = 0x2138, popup_part_vtable = 0x274, popup_part_flag = 0x2134, popup_text_slot = 0x170;
// The popup form's flag of a network game [guess: no wait for the others].
constexpr uint32_t popup_network = 0x4000;
// The keys that swap the preference of following a unit's move: caps lock
// on, shift down (Win32's VK_CAPITAL, VK_SHIFT).
constexpr uint32_t vk_capital = 0x14, vk_shift = 0x10;
// The city's virtual method that its moves ask after its tiles change
// [what: not known].
constexpr uint32_t city_method_38 = 0x38;
// The unit's virtual method of a step's end (Unit::unknown_28).
constexpr uint32_t unit_after_step = 0x28;
// The text label a colony's message names for no nearest city, by its
// offset in Steam's labels (GOG's are 4 lower).
constexpr uint32_t label_no_city = 0x7f0;
// The worker job (TFRM) whose tech lets a unit take an enemy's airfield.
constexpr uint32_t airfield_job = 9;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(type)];
}
Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
// A player's field as the original reads it, from the first player's.
template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool human(const Cpu& c, int32_t p) {
	return (civ3::the_game(c).human_players() & bit(of_player<int32_t>(c, civ3::globals::players_id, p))) != 0;
}
bool at_war(const Cpu& c, int32_t p, int32_t other) {
	return rc::rd8(c.mem, civ3::globals::players_at_war + u32(p) * player_size + u32(other)) != 0;
}
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }

Unit unit_by_id(const Cpu& c, int32_t id) { return civ3::find_unit(civ3::the_unit_list(c), id); }

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
bool in_bounds(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::in_bounds>(c, depth, civ3::the_map(c), x, y);
}
bool overlay(Cpu& c, uint32_t depth, const Tile& t, uint32_t slot) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, slot, {0})) != 0;
}
bool is_water(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::is_water)) != 0;
}
int32_t building_owner(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<int32_t>(civ3::virtual_at(c, depth, t.addr, Tile::building_owner));
}
int16_t building_id(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<int16_t>(civ3::virtual_at(c, depth, t.addr, Tile::get_building));
}

// Whether a player sees (x, y) now, by the tile's bits of its units', its
// buildings', its territory's and its air reconnaissance's sight.
bool sees(Cpu& c, uint32_t depth, int32_t player, int32_t x, int32_t y) {
	const Tile t = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y);
	const uint32_t id = u32(of_player<int32_t>(c, civ3::globals::players_id, player));
	return ((t.visible()[0] | t.visible()[1] | t.visible()[2] | t.visible_by_recon()) & bit(static_cast<int32_t>(id))) != 0;
}

bool type_has(Cpu& c, uint32_t depth, int32_t type, uint32_t ability) {
	return civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth, type_of(c, type), static_cast<int32_t>(ability));
}
// What the original inlines of has_ability for every ability: the unit's
// type's, or the type of its army's units.
bool type_or_army_has(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability) {
	const int32_t of_army = civ3::direct_at<civ3::units::army_type>(c, depth, u);
	if (type_has(c, depth, u.type(), ability)) return true;
	return of_army != no_type && type_has(c, depth, of_army, ability);
}
bool has(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability) {
	return civ3::direct_at<civ3::units::has_ability>(c, depth, u, static_cast<int32_t>(ability));
}
int32_t moves_left(Cpu& c, uint32_t depth, const Unit& u) {
	const int32_t left = minus(civ3::direct_at<civ3::units::max_move_points>(c, depth, u), u.moves_used());
	return left < 0 ? 0 : left > most_points ? most_points : left;
}

void text_param(Cpu& c, uint32_t depth, uint32_t index, uint32_t text) {
	civ3::call_at(c, depth, civ3_text_param_string, {index, text, none, none});
}
uint32_t popup_flags(Cpu& c, uint32_t depth) { return multiplayer(c, depth) ? popup_network : 0; }

// The barbarians' tribe names (the first RACE record's city names, 0x18
// bytes each), and a unit type's name.
uint32_t tribe_name(const Cpu& c, int32_t tribe) {
	const uint32_t names = rc::rd32(c.mem, Field<uint32_t>(c.mem, civ3::globals::scenario_civilizations) + 0x14);
	return names + u32(tribe) * 0x18;
}
uint32_t type_name(const Cpu& c, int32_t type) { return type_of(c, type).name().addr; }

// The player whose civilization a unit's flag belongs to (its captive's
// race), or -1.
int32_t flag_player(Cpu& c, const Unit& u) {
	if (u.captive_race() == -1) return -1;
	const uint32_t race = Field<uint32_t>(c.mem, civ3::globals::scenario_civilizations) +
	                      u32(int32_t{u.captive_race()}) * u32(sizeof(civ3::biq::CivilizationLayout));
	return static_cast<int8_t>(civ3::call_method(c, civ3_race_player, race));
}

// The treasury anew, split by timeGetTime as the original's inline split:
// none for less than none.
void set_gold(Cpu& c, int32_t p, int32_t total) {
	if (total < 0) total = 0;
	const uint32_t time = civ3::call_import(c, civ3::imports::timeGetTime);
	const int32_t key = total > 0 ? minus(static_cast<int32_t>(time % u32(total)), split_offset)
	                              : minus(static_cast<int32_t>(time % split_none), split_none_offset);
	of_player<int32_t>(c, civ3::globals::players_gold_key, p) = key;
	of_player<int32_t>(c, civ3::globals::players_gold_rest, p) = minus(total, key);
}

// The flag's reward to the unit's owner and its end: the game's gold and
// score for a flag (Game's unknown_36c and unknown_340[10]), and the flag
// unit back at its civilization's capital where the setup's rule asks it.
void flag_home(Cpu& c, const Unit& u) {
	const Game game = civ3::the_game(c);
	const int32_t owner = u.owner();
	set_gold(c, owner,
	         plus(plus(of_player<int32_t>(c, civ3::globals::players_gold_rest, owner),
	                   of_player<int32_t>(c, civ3::globals::players_gold_key, owner)),
	              game.unknown_36c()));
	const int32_t score = game.unknown_340()[10];
	of_player<int32_t>(c, civ3::globals::players_unknown_11cc, u.owner()) += score;
	of_player<int32_t>(c, civ3::globals::players_unknown_11d8, u.owner()) += score;
	if (Field<int32_t>(c.mem, civ3::globals::game_setup_respawn_flag) == 1) {
		const int16_t type = u.captive_type();
		civ3::call_method(c, civ3_player_spawn_at_capital, player_of(c, flag_player(c, u)).addr,
		                  {u32(int32_t{type})});
	}
	u.captive_race() = -1;
	u.captive_type() = -1;
}

// The unit taken off its tile's list of units (the tile list's slots, by
// the tile's `unit`), its slot freed; a unit not in the list empties it.
void leave_tile(Cpu& c, const Unit& u, const Tile& t) {
	const TileUnits list = civ3::the_tile_units(c);
	const int32_t id = u.id();
	const auto first = static_cast<int32_t>(t.call_virtual(c, Tile::get_unit));
	if (!list.slots().get() || first == -1 || first > list.last()) {
		t.unit() = -1;
		return;
	}
	int32_t at = first, before = -1;
	while (list.slots()[u32(at)].unit() != id) {
		before = at;
		at = list.slots()[u32(at)].next();
		if (at == -1) {
			t.unit() = -1;
			return;
		}
	}
	if (before == -1)
		t.unit() = list.slots()[u32(at)].next();
	else
		list.slots()[u32(before)].next() = list.slots()[u32(at)].next();
	list.slots()[u32(at)].next() = list.free_head();
	list.free_head() = at;
	list.free_count() += 1;
}

// The unit put first on its tile's list, in a free slot, or a new one after
// the last, the list grown where it is full.
void enter_tile(Cpu& c, const Unit& u, const Tile& t) {
	const TileUnits list = civ3::the_tile_units(c);
	const int32_t id = u.id();
	const auto first = static_cast<int32_t>(t.call_virtual(c, Tile::get_unit));
	if (!list.slots().get()) {
		t.unit() = -1;
		return;
	}
	if (list.last() == minus(list.capacity(), 1) && list.free_count() == 0)
		civ3::call_method(c, civ3_id_list_grow, list.addr);
	int32_t slot;
	if (list.free_count() > 0) {
		slot = list.free_head();
		list.free_head() = list.slots()[u32(slot)].next();
		list.free_count() -= 1;
	} else {
		slot = list.last() == -1 ? 0 : plus(list.last(), 1);
		list.last() = slot;
	}
	list.slots()[u32(slot)].next() = first;
	list.slots()[u32(slot)].unit() = id;
	t.unit() = slot;
}

// The city whose area a tile is in, or none.
City area_city(const Cpu& c, const Tile& t) {
	return {c.mem, IdList(c, civ3::globals::city_list).object(t.city_area())};
}
bool is_enemy(Cpu& c, const City& city, const Unit& u) {
	return static_cast<uint8_t>(
		       civ3::call_method(c, civ3_player_is_enemy_unit, player_of(c, city.owner()).addr, {u.addr})) != 0;
}

// What a military unit's arrival or departure changes in the city on the
// tile (x, y), under a government whose military police count
// (Government+0x1ac): its happiness.
void police(Cpu& c, const Unit& u, int32_t x, int32_t y) {
	if (civ3::direct<civ3::units::attack_strength>(c, u) <= 0 && civ3::direct<civ3::units::defence_strength>(c, u) <= 0)
		return;
	const int32_t government = of_player<int32_t>(c, civ3::globals::players_government, u.owner());
	const auto g = civ3::Ptr<civ3::biq::Government>(c.mem, civ3::globals::scenario_governments)[u32(government)];
	if (g.military_police_limit() <= 0) return;
	const City city = civ3::direct<civ3::map::city_at>(c, x, y);
	if (!city) return;
	civ3::direct<civ3::cities::recompute_happiness>(c, city);
	civ3::call_virtual(c, city.addr, city_method_38, {0});
}

// The popup's destructor as confirm_war inlines it (Steam 0x00427180's,
// popup_destruct, but for one list's destructor that it calls): its
// members' destructors, the arena lists' that restore the object arena they
// kept, and its part's and its own.
void destruct_popup(Cpu& c, uint32_t depth, uint32_t popup) {
	using civ3::method_at;
	namespace g = civ3::globals;
	method_at(c, depth, civ3_popup_part_destruct, popup + popup_part);
	Field<uint32_t>(c.mem, popup) = g::popup_base_vtable;
	Field<uint32_t>(c.mem, popup + popup_part_vtable) = g::popup_part_base_vtable;
	method_at(c, depth, civ3_popup_base_destruct, popup);
	method_at(c, depth, civ3_table_destruct, popup + 0x1f1c);
	method_at(c, depth, civ3_popup_1674_destruct, popup + 0x1674);
	method_at(c, depth, civ3_popup_1bec_destruct, popup + 0x1bec);
	method_at(c, depth, civ3_popup_part_destruct, popup + 0x1674);
	method_at(c, depth, civ3_arena_list_destruct, popup + 0x1440);
	Field<uint32_t>(c.mem, popup + 0x1440) = g::arena_object_vtable;
	Field<uint32_t>(c.mem, g::object_arena) = Field<uint32_t>(c.mem, popup + 0x1444);
	method_at(c, depth, civ3_popup_list_destruct, popup + 0x13e8);
	Field<uint32_t>(c.mem, popup + 0x13a8) = g::popup_13a8_vtable;
	method_at(c, depth, civ3_popup_13a8_destruct, popup + 0x13a8);
	method_at(c, depth, civ3_button_destruct, popup + 0xcb0);
	method_at(c, depth, civ3_button_destruct, popup + 0x5dc);
	method_at(c, depth, civ3_popup_5a4_destruct, popup + 0x5a4);
	method_at(c, depth, civ3_popup_part_destruct, popup);
}

} // namespace

namespace civ3::units {

// The escortees' chain is walked to its end, and the group's units from
// there, by the escorters' walk, whose index is the local the original
// keeps below its frame's top.
void set_state(rc::Cpu& c, Unit u, int32_t state) {
	constexpr uint32_t depth = 4;
	const uint32_t at = c.esp - depth;
	if (u.state() == state) return;
	// The moves left are asked twice, as the original asks them:
	// max_move_points calls recompiled code.
	if (!multiplayer(c, depth) && state != no_orders && moves_left(c, depth, u) <= 0 && u.container() == -1 &&
	    state != state_1f && state != state_20 && state != state_21 && moves_left(c, depth, u) <= 0) {
		u.state() = turn_done;
		return;
	}
	u.goto_x() = -1;
	u.goto_y() = -1;
	u.path_length() = 0;
	if (state == no_orders) {
		if (u.state() == go_to && u.owner() == screen_player(c)) {
			if (u.group_move()) {
				Unit top = u;
				while (top.escortee() != -1) top = unit_by_id(c, top.escortee());
				while (top) {
					const auto next = static_cast<int32_t>(
						method_at(c, depth, civ3_unit_escorters_next, top.escorters().addr, {at, 1}));
					if (multiplayer(c, depth))
						method_at(c, depth, civ3_mp_send_leave_group, globals::mp_object, {u32(top.id())});
					else
						method_at(c, depth, civ3_unit_leave_group, top.addr);
					top = next == -1 ? Unit{c, 0} : unit_by_id(c, next);
				}
			}
			Field<uint8_t>(c.mem, globals::battle_animating) = 1;
			if (!multiplayer(c, depth))
				method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(u.x()), u32(u.y())});
			method_at(c, depth, civ3_animator_run, globals::tile_effects);
			Field<uint8_t>(c.mem, globals::battle_animating) = 0;
			u.job() = -1;
			u.state() = no_orders;
			u.job_progress() = 0;
			return;
		}
		if (u.unknown_24d()) {
			u.animation().queued_kind() = kind_idle;
		} else {
			u.animation().unknown_24() = 1;
			u.animation().queued_kind() = kind_none;
		}
	}
	u.job_progress() = 0;
	u.job() = -1;
	u.state() = state;
}

// The step's offsets are the locals at the top of the frame, Steam's above
// GOG's by 4.
uint8_t pop_next_move(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = off(8, 0xc);
	const uint32_t dx = c.esp - off(4, 8), dy = dx - 4;
	if (u.path_length() <= 0) return 0;
	const int32_t direction = u.path()[u32(minus(u.path_length(), 1))];
	if (human(c, u.owner())) {
		const Map map = the_map(c);
		direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const int32_t to_y = direct_at<map::wrap_y>(c, depth, map, plus(u.y(), static_cast<int32_t>(rc::rd32(c.mem, dy))));
		const int32_t to_x = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), static_cast<int32_t>(rc::rd32(c.mem, dx))));
		if (direct_at<trade_net::movement_cost>(c, depth, TradeNet(c, globals::trade_net), u.x(), u.y(), to_x, to_y, u,
		                                        u.owner(), path_cost_flags, direction, gaddr<PathStep>(0)) == -1)
			return 0;
	}
	direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
	u.path_length() = minus(u.path_length(), 1);
	return static_cast<uint8_t>(u.path()[u32(u.path_length().get())]);
}

void may_declare_war(rc::Cpu& c, Unit u, int32_t player, bool in_territory) {
	if (player <= 0 || player == u.owner()) return;
	if (!type_or_army_has(c, 0, u, hidden_nationality)) {
		if (!multiplayer(c, 0) || !human(c, u.owner()))
			call_method(c, civ3_player_declare_war, player_of(c, u.owner()).addr, {u32(player), 0});
		if (in_territory) {
			for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
				if (p == u.owner() || p == player) continue;
				if (!(the_game(c).player_bits() & bit(player_of(c, p).id()))) continue;
				const uint32_t treaty = player_of(c, player).treaties()[u32(p)];
				if (treaty & 4 || treaty & 1)
					call_method(c, civ3_player_declare_war, player_of(c, p).addr, {u32(u.owner()), u32(plus(player, 2))});
			}
		}
	}
	Field<int32_t>(c.mem, globals::players_relations_5 + u32(player) * player_size + u32(u.owner()) * 0x4c) += 1;
}

// The popup is on the original's stack, at the top of its frame.
bool confirm_war(rc::Cpu& c, Unit u, int32_t player, bool tell) {
	// The calls are below the frame and its saved registers, with ebp's
	// too while the popup is set up and shown.
	constexpr uint32_t depth = 0x26c8, showing = 0x26cc;
	const uint32_t popup = c.esp - 0x26c0;
	const int32_t owner = u.owner();
	if (rc::rd32(c.mem, player_of(c, owner).treaties().addr + u32(player) * 4) & 4) {
		const int32_t screen = screen_player(c);
		if (tell && (screen == owner || screen == player)) {
			method_at(c, depth, civ3_main_screen_redraw_explored_tile, globals::main_screen, {u32(u.x()), u32(u.y())});
			method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
			          {u32(u.x()), u32(u.y()), globals::str_noalliance_aggression, 0});
		}
		return false;
	}
	if (direct_at<has_ability>(c, depth, u, static_cast<int32_t>(hidden_nationality))) return true;
	if (player <= 0 || player == u.owner() || at_war(c, u.owner(), player) || u.owner() != screen_player(c)) return true;
	method_at(c, showing, civ3_popup_construct, popup);
	method_at(c, showing, civ3_popup_part_construct, popup + popup_part);
	Field<uint32_t>(c.mem, popup) = globals::popup_vtable;
	Field<uint32_t>(c.mem, popup + popup_part_vtable) = globals::popup_part_vtable;
	Field<uint8_t>(c.mem, popup + popup_part_flag) = 0;
	text_param(c, showing, 0, method_at(c, showing, civ3_player_civ_adjective, player_of(c, player).addr));
	const int32_t government = of_player<int32_t>(c, globals::players_government, u.owner());
	const uint32_t gender = method_at(c, showing, civ3_player_leader_gender, player_of(c, u.owner()).addr);
	text_param(c, showing, 1,
	           method_at(c, showing, civ3_government_leader_title, globals::leader_titles, {u32(government), gender}));
	c.ecx = popup;
	call_indirect_at(c, showing, Field<uint32_t>(c.mem, globals::popup_vtable + popup_text_slot),
	                 {globals::script_path, globals::str_declare_war, none, 0, 0, 0});
	if (method_at(c, showing, civ3_popup_show, popup, {0, 0}) != 0) {
		destruct_popup(c, depth, popup);
		return false;
	}
	if (multiplayer(c, depth)) method_at(c, depth, civ3_mp_send_war, globals::mp_object, {u32(u.owner()), u32(player)});
	destruct_popup(c, depth, popup);
	return true;
}

// The offsets and the walk's next slot are locals of the frame, GOG's 4
// below Steam's.
void update_sight(rc::Cpu& c, Unit u, bool hiding, bool from_previous, bool redraw) {
	constexpr uint32_t depth = off(0x30, 0x34);
	const uint32_t dx = c.esp - off(0x1c, 0x20), dy = dx + 4, next = c.esp - off(0xc, 0x10);
	const Map map = the_map(c);
	const auto neighbour = [&](int32_t k, int32_t x, int32_t y) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(x, static_cast<int32_t>(rc::rd32(c.mem, dx))));
		const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(y, static_cast<int32_t>(rc::rd32(c.mem, dy))));
		return std::pair{nx, ny};
	};
	const auto on_map = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto can_see = [&](const Unit& v, int32_t x, int32_t y) { return direct_at<can_see_tile>(c, depth, v, x, y); };
	if (!hiding) {
		if (u.container() != -1) return;
		for (int32_t k = 0; k < sight_tiles; ++k) {
			const auto [x, y] = neighbour(k, u.x(), u.y());
			if (on_map(x, y) && can_see(u, x, y))
				direct_at<players::see_by_units>(c, depth, player_of(c, u.owner()), x, y);
		}
	}
	for (int32_t k = 0; k < sight_tiles; ++k) {
		const bool previous = !hiding && from_previous;
		const auto [x, y] = neighbour(k, previous ? u.previous_x() : u.x(), previous ? u.previous_y() : u.y());
		if (!on_map(x, y)) continue;
		if (hiding) {
			if (!can_see(u, x, y)) continue;
		} else if (!sees(c, depth, u.owner(), x, y) || can_see(u, x, y)) {
			continue;
		}
		// The tile stays seen where another of the owner's units within 3
		// of it sees it.
		bool seen = false;
		for (int32_t n = 0; n < sight_tiles && !seen; ++n) {
			direct_at<map::neighbor_offset>(c, depth, n & 0xffff, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
			const int32_t sx = direct_at<map::wrap_x>(c, depth, map, plus(x, static_cast<int32_t>(rc::rd32(c.mem, dx))));
			const int32_t sy = direct_at<map::wrap_y>(c, depth, map, plus(y, static_cast<int32_t>(rc::rd32(c.mem, dy))));
			if (!on_map(sx, sy) || !in_bounds(c, depth, sx, sy)) continue;
			const Stack walk{c, next};
			for (int32_t id = walk.first(tile_there(c, depth, sx, sy), depth); id != -1; id = walk.after()) {
				const Unit v = unit_by_id(c, id);
				if (v && v.owner() == u.owner() && v.addr != u.addr && can_see(v, x, y)) {
					seen = true;
					break;
				}
			}
		}
		if (!seen) direct_at<players::unsee_by_units>(c, depth, player_of(c, u.owner()), x, y);
	}
	if (redraw && u.owner() == screen_player(c)) Field<uint8_t>(c.mem, globals::sight_redraw) = 1;
}

// The defender the stealth attack picks is in the y argument's slot in
// Steam, a local at the top of the frame in GOG. The calls are below the
// frame and the registers it saves, 0x14 bytes in both: the battle reads a
// local of its own frame that it may leave unset (fight.cpp's kind_at).
int32_t attack(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t player, int32_t direction) {
	constexpr uint32_t depth = 0x14;
	const uint32_t target = release_is_gog ? c.esp - 8 : c.esp + 8;
	const Tile t = tile_there(c, depth, x, y);
	const auto territory = static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::get_territory));
	method_at(c, depth, civ3_unit_may_declare_war, u.addr, {u32(player), int32_t{territory} == player});
	if (u.owner() == 0 && player == screen_player(c)) {
		const auto reported =
			Field<uint8_t>(c.mem, globals::players_unknown_50 + u32(screen_player(c)) * player_size + u32(u.barbarian_tribe()));
		if (!reported) {
			text_param(c, depth, 0, tribe_name(c, u.barbarian_tribe()));
			method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
			          {u32(u.x()), u32(u.y()), globals::str_barbarian_attack, 0});
			Field<uint8_t>(c.mem, globals::players_unknown_50 + u32(screen_player(c)) * player_size +
			                          u32(u.barbarian_tribe())) = 1;
		}
	}
	if (multiplayer(c, depth)) {
		u.unknown_230() = direction;
		u.unknown_234() = x;
		u.unknown_238() = y;
		u.unknown_254() = player;
		method_at(c, depth, civ3_unit_send_animation, u.addr, {0});
		if (human(c, u.owner()))
			method_at(c, depth, civ3_mp_queue_attack, globals::mp_attacks, {u32(u.id())});
		else if (static_cast<uint8_t>(method_at(c, depth, civ3_is_multiplayer_host, globals::mp_host)))
			method_at(c, depth, civ3_mp_send_attack, globals::mp_object,
			          {u32(u.id()), u32(u.x()), u32(u.y()), u32(u.unknown_230())});
		if (human(c, u.owner())) method_at(c, depth, civ3_mp_fight, globals::mp_object, {0});
		return 1;
	}
	rc::wr32(c.mem, target, 0);
	method_at(c, depth, civ3_unit_choose_stealth_target, u.addr, {u32(player), u32(x), u32(y), 1, target});
	if (rc::rd32(c.mem, target)) import_at(c, depth, imports::OutputDebugStringA, {globals::str_assassin_target});
	if (direct_at<fighter::fight>(c, depth, the_fighter(c), u, direction, Unit{c, rc::rd32(c.mem, target)}))
		return static_cast<int32_t>(method_at(c, depth, civ3_unit_after_win, u.addr, {u32(x), u32(y), u32(player)}));
	if (minus(direct_at<max_hit_points>(c, depth, u), u.damage()) <= 0) {
		if (direct_at<tile::has_city>(c, depth, tile_there(c, depth, x, y)))
			method_at(c, depth, civ3_palace_earn_upgrade, globals::palaces + u32(player) * 0xb0, {palace_city_battle});
		return 0;
	}
	const int32_t owner = u.owner();
	if (owner != 0 && of_player<int32_t>(c, globals::players_difficulty, owner) <= battle_upgrade_difficulty)
		method_at(c, depth, civ3_palace_earn_upgrade, globals::palaces + u32(owner) * 0xb0, {palace_camp});
	return 3;
}

void move(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	if (u.x() == x && u.y() == y) return;
	if (!in_bounds(c, 0, x, y)) call_method(c, civ3_unit_update_sight, u.addr, {1, 0, 1});
	u.previous_x() = u.x();
	u.x() = x;
	u.previous_y() = u.y();
	u.y() = y;
	u.job_progress() = 0;
	u.job() = -1;
	// Where it is drawn, in the map's pixels, unless the network game's
	// queue of moves holds it.
	const Animation a = u.animation();
	const bool mp = multiplayer(c, 0);
	if (mp ? !mp::move_queued(c, u.id()) : a.unknown_111() != 0) {
		const int32_t px = static_cast<int32_t>(u32(x) << 7) / 2, py = static_cast<int32_t>(u32(y) << 6) / 2;
		a.x() = plus(px, 0x40);
		a.y() = plus(py, 0x20);
		a.to_x() = plus(px, 0x40);
		a.to_y() = plus(py, 0x20);
	}
	if (has(c, 0, u, army)) {
		const Unit top = unit_by_id(c, u.army_top_defender());
		if (top) top.animation().queued_kind() = kind_idle;
	}
	if (in_bounds(c, 0, u.previous_x(), u.previous_y())) {
		const Tile from = tile_there(c, 0, u.previous_x(), u.previous_y());
		leave_tile(c, u, from);
		if (from.city_area() != -1) {
			const City city = area_city(c, from);
			if (city && is_enemy(c, city, u)) call_virtual(c, city.addr, city_method_38, {0});
		}
		int32_t carried = type_of(c, u.type()).capacity();
		if (has(c, 0, u, army) &&
		    direct<players::count_wonders_with_small_flag>(c, player_of(c, u.owner()), carries_one_more, City{c, 0}) > 0)
			carried = plus(carried, 1);
		if (carried > 0) {
			const IdList units = the_unit_list(c);
			for (int32_t id = 0; id <= units.last(); ++id) {
				const Unit in = find_unit(units, id);
				if (!in || in.container() != u.id()) continue;
				if (in.state() != sentry) call_method(c, civ3_unit_set_state, in.addr, {u32(fortify)});
				call_method(c, civ3_unit_move, in.addr, {u32(x), u32(y)});
			}
		}
		const Unit holder = unit_by_id(c, u.container());
		if (u.container() != -1 && holder && (u.x() != holder.x() || u.y() != holder.y()))
			call_method(c, civ3_unit_disembark, u.addr, {none, none});
		police(c, u, u.previous_x(), u.previous_y());
	}
	if (!in_bounds(c, 0, u.x(), u.y())) return;
	const Tile to = tile_there(c, 0, u.x(), u.y());
	enter_tile(c, u, to);
	if (to.city_area() != -1) {
		const City city = area_city(c, to);
		if (city && is_enemy(c, city, u)) {
			const uint32_t n = call_method(c, civ3_map_neighbor_index, the_map(c).addr,
			                               {u32(int32_t{city.x()}), u32(int32_t{city.y()}), u32(u.x()), u32(u.y()), city_ring});
			call_method(c, civ3_city_stop_working_tile, city.addr, {n});
			call_virtual(c, city.addr, city_method_38, {0});
		}
	}
	police(c, u, u.x(), u.y());
	if (direct<tile::has_colony>(c, to)) {
		const MapBuilding colony{c.mem, IdList(c, globals::colony_list).object(building_id(c, 0, to))};
		if (colony && u.owner() != colony.owner()) {
			call_method(c, civ3_player_count_aggression, player_of(c, u.owner()).addr,
			            {colony.owner(), aggression_taken});
			if (colony.owner() == u32(screen_player(c))) {
				const uint32_t form = call(c, civ3_get_popup_form);
				const auto resource = static_cast<int32_t>(virtual_at(c, 0, to.addr, Tile::get_resource));
				text_param(c, 0, 0, Field<uint32_t>(c.mem, globals::scenario_goods) + u32(resource) * 0x5c + 4);
				uint32_t key;
				if (of_player<int32_t>(c, globals::players_id, u.owner()) == 0) {
					text_param(c, 0, 1, tribe_name(c, u.barbarian_tribe()));
					key = globals::str_colony_barbs;
				} else {
					const Tile here = direct<map::tile_at>(c, u.x(), u.y());
					const auto landmass = static_cast<int16_t>(virtual_at(c, 0, here.addr, Tile::get_landmass));
					const City near{c.mem, call(c, civ3_find_nearest_city,
					                            {u32(u.x()), u32(u.y()), colony.owner(), u32(int32_t{landmass}), none, none, 0})};
					const uint32_t name = near ? near.name().addr
					                           : call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
					                                         {rc::rd32(c.mem, Field<uint32_t>(c.mem, globals::text_labels) +
					                                                              off(label_no_city, label_no_city - 4))});
					text_param(c, 0, 2, name);
					text_param(c, 0, 1, call_method(c, civ3_player_civ_noun, player_of(c, u.owner()).addr));
					key = globals::str_colony_civ;
				}
				call_method(c, civ3_popup_set_text_key, form, {globals::script_path, key, none, 0, popup_flags(c, 0)});
				call_method(c, civ3_popup_show, form, {0, 0});
			}
			call_method(c, civ3_colony_remove, colony.addr, {1});
		}
	}
	// The airfield, the radar tower and the outpost of the tile at the
	// arguments' place.
	const Tile at = tile_there(c, 0, x, y);
	if (overlay(c, 0, at, Tile::has_airfield)) {
		const int32_t owner = building_owner(c, 0, at);
		if (owner != u.owner()) {
			call_method(c, civ3_player_count_aggression, player_of(c, u.owner()).addr, {u32(owner), aggression_taken});
			const uint32_t base = IdList(c, globals::airbase_list).object(building_id(c, 0, at));
			if (base) {
				const auto j = Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs)[airfield_job];
				if (direct<players::has_tech>(c, player_of(c, u.owner()), j.required_tech()))
					call_method(c, civ3_airfield_transfer, base, {u32(u.owner())});
				else
					call_method(c, civ3_airfield_remove, base, {1});
			}
		}
	}
	if (overlay(c, 0, at, Tile::has_radar)) {
		const int32_t owner = building_owner(c, 0, at);
		if (owner != u.owner()) {
			call_method(c, civ3_player_count_aggression, player_of(c, u.owner()).addr, {u32(owner), aggression_taken});
			call_method(c, civ3_map_remove_radar_tower, the_map(c).addr, {u32(x), u32(y)});
		}
	}
	if (overlay(c, 0, at, Tile::has_outpost)) {
		const int32_t owner = building_owner(c, 0, at);
		if (owner != u.owner()) {
			call_method(c, civ3_player_count_aggression, player_of(c, u.owner()).addr, {u32(owner), aggression_taken});
			call_method(c, civ3_map_remove_outpost, the_map(c).addr, {u32(x), u32(y)});
		}
	}
	if (overlay(c, 0, tile_there(c, 0, u.x(), u.y()), Tile::has_camp) && u.owner() != 0) {
		call_method(c, civ3_player_capture_camp, player_of(c, u.owner()).addr, {u32(u.x()), u32(u.y())});
		if (of_player<int32_t>(c, globals::players_difficulty, u.owner()) <= camp_upgrade_difficulty)
			call_method(c, civ3_palace_earn_upgrade, globals::palaces + u32(u.owner()) * 0xb0, {palace_camp});
		if (screen_player(c) == u.owner() && a.unknown_111()) {
			a.queued_kind() = kind_9;
			a.direction() = a.unknown_20();
		}
	}
	if (overlay(c, 0, tile_there(c, 0, u.x(), u.y()), Tile::has_goody_hut) && u.owner() != 0)
		call_method(c, civ3_player_take_goody_hut, player_of(c, u.owner()).addr, {u32(u.x()), u32(u.y()), u.addr});
	// A flag brought to its owner's capital.
	const uint32_t flags = the_game(c).flags();
	if (u.captive_race() != -1 && flags & capture_the_flag) {
		const City city = direct<map::city_at>(c, u.x(), u.y());
		if (city && city.id() == of_player<int32_t>(c, globals::players_capital, u.owner())) {
			call_method(c, civ3_replay_add, globals::replay,
			            {replay_flag, u32(u.owner()), u32(u.x()), u32(u.y()), 0, 0});
			if (u.owner() == screen_player(c)) {
				const uint32_t form = call(c, civ3_get_popup_form);
				text_param(c, 0, 0, call_method(c, civ3_player_leader_name, player_of(c, flag_player(c, u)).addr));
				call_method(c, civ3_popup_form_set_text, form,
				            {globals::script_path, globals::str_we_capture_flag, none, 0, popup_flags(c, 0), 0});
				call_method(c, civ3_popup_show, form, {0, 0});
			} else if (flag_player(c, u) == screen_player(c) && !Field<uint8_t>(c.mem, globals::game_setup_capture_any_flag)) {
				const uint32_t form = call(c, civ3_get_popup_form);
				text_param(c, 0, 0, call_method(c, civ3_player_leader_name, player_of(c, u.owner()).addr));
				call_method(c, civ3_popup_form_set_text, form,
				            {globals::script_path, globals::str_they_capture_flag, none, 0, popup_flags(c, 0), 0});
				call_method(c, civ3_popup_show, form, {0, 0});
			}
			flag_home(c, u);
		}
	}
	// A flag brought to a victory location.
	if (u.captive_race() != -1 && the_game(c).flags() & return_the_flag) {
		const IdList places(c, globals::victory_location_list);
		for (int32_t k = 0; k <= places.last(); ++k) {
			const uint32_t place = places.object(k);
			if (!place || u.x() != int32_t{Field<int16_t>(c.mem, place + 0x24)} ||
			    u.y() != int32_t{Field<int16_t>(c.mem, place + 0x28)})
				continue;
			call_method(c, civ3_replay_add, globals::replay,
			            {replay_flag, u32(u.owner()), u32(u.x()), u32(u.y()), 0, 0});
			if (u.owner() == screen_player(c)) {
				const uint32_t form = call(c, civ3_get_popup_form);
				text_param(c, 0, 0, type_name(c, u.captive_type()));
				c.ecx = form;
				call_indirect(c, Field<uint32_t>(c.mem, rc::rd32(c.mem, form) + popup_text_slot),
				              {globals::script_path, globals::str_we_returned_flag, none, 0, popup_flags(c, 0), 0});
				call_method(c, civ3_popup_show, form, {0, 0});
			} else if (flag_player(c, u) == screen_player(c)) {
				const uint32_t form = call(c, civ3_get_popup_form);
				text_param(c, 0, 0, call_method(c, civ3_player_leader_name, player_of(c, u.owner()).addr));
				text_param(c, 0, 1, type_name(c, u.captive_type()));
				c.ecx = form;
				call_indirect(c, Field<uint32_t>(c.mem, rc::rd32(c.mem, form) + popup_text_slot),
				              {globals::script_path, globals::str_they_returned_flag, none, 0, popup_flags(c, 0), 0});
				call_method(c, civ3_popup_show, form, {0, 0});
			}
			flag_home(c, u);
			break;
		}
	}
	call_method(c, civ3_unit_update_sight, u.addr, {0, 1, 1});
}

// The step's offsets are locals near the top of the frame, Steam's 4 above
// GOG's. The argument slot of `fast` and of `no_ask` hold, once read, the
// caps lock key's state and whether the step animates, which nothing reads
// after the original.
int32_t step(rc::Cpu& c, Unit u, int32_t direction, bool fast, uint32_t unused, bool no_ask) {
	(void)unused;
	constexpr uint32_t depth = off(0x4c, 0x48);
	const uint32_t dx = c.esp - off(0x10, 0x14), dy = dx + 4;
	if (fast && !the_game(c).unknown_514()) return 0;
	if (multiplayer(c, depth) && u.unknown_22c() != 0) return 10;
	if (type_or_army_has(c, depth, u, immobile) || direction == 0) return 1;
	const int32_t x = u.x(), y = u.y();
	const Map map = the_map(c);
	direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
	const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(static_cast<int32_t>(rc::rd32(c.mem, dx)), x));
	const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(static_cast<int32_t>(rc::rd32(c.mem, dy)), y));
	bool moved = false;
	if (!in_bounds(c, depth, nx, ny)) return 1;
	const Tile to = tile_there(c, depth, nx, ny);
	virtual_at(c, depth, to.addr, Tile::get_landmass);
	const int32_t occupier = direct_at<map::occupier_at>(c, depth, nx, ny, u.owner(), false);
	const int32_t holder = direct_at<map::holder_at>(c, depth, nx, ny, u.owner(), false);
	const City city = direct_at<map::city_at>(c, depth, nx, ny);
	const bool from_water = is_water(c, depth, tile_there(c, depth, x, y));
	const bool to_water = is_water(c, depth, tile_there(c, depth, nx, ny));
	const int32_t cls = type_of(c, u.type()).unit_class();
	Unit transport{c, 0};
	if (!to_water) {
		if (!city && cls == UnitType::sea)
			return static_cast<int32_t>(method_at(c, depth, civ3_unit_disembark_passengers, u.addr, {u32(nx), u32(ny)}));
	} else if (cls == UnitType::land) {
		transport = direct_at<select_transport>(c, depth, u, nx, ny, !multiplayer(c, depth) && !no_ask);
		if (!transport) return 1;
	}
	// Whether a player's units are allies of the unit's owner by the
	// scenario's alliances.
	const auto allied = [&](int32_t p) {
		const biq::GameSetup setup(c, globals::game_setup);
		const auto alliance = [&](int32_t q) {
			return direct_at<biq::game_setup::civ_alliance>(c, depth, setup, of_player<int32_t>(c, globals::players_race, q));
		};
		if (!alliance(u.owner())) return false;
		const int32_t theirs = of_player<int32_t>(c, globals::players_race, p);
		const int32_t ours = alliance(u.owner());
		return direct_at<biq::game_setup::civ_alliance>(c, depth, setup, theirs) == ours;
	};
	bool attacked = false;
	bool walk = true;
	if (occupier != -1 && occupier != u.owner()) {
		if (allied(occupier)) return 10;
		const auto r = static_cast<int32_t>(
			method_at(c, depth, civ3_unit_attack, u.addr, {u32(nx), u32(ny), u32(holder), u32(direction)}));
		attacked = true;
		if (multiplayer(c, depth)) moved = true;
		if (r == 3) {
			u.moves_used() = plus(u.moves_used(), Field<int32_t>(c.mem, globals::scenario_road_movement_rate));
			walk = false;
		} else if (r != 2) {
			return moved ? 0 : 1;
		}
	} else if (holder != -1 && holder != u.owner()) {
		if (allied(holder)) return 10;
		const auto territory = static_cast<uint8_t>(virtual_at(c, depth, to.addr, Tile::get_territory));
		method_at(c, depth, civ3_unit_may_declare_war, u.addr, {u32(holder), int32_t{territory} == holder});
	}
	if (walk) {
		if (from_water == to_water)
			direct_at<fighter::apply_zone_of_control>(c, depth, the_fighter(c), u, x, y, nx, ny);
		int32_t cost = direct_at<trade_net::movement_cost>(c, depth, TradeNet(c, globals::trade_net), x, y, nx, ny, u,
		                                                   u.owner(), step_cost_flags, direction, gaddr<PathStep>(0));
		const bool free = cost == 0;
		if (cost == -1) {
			if (direct_at<can_move_to_adjacent_tile>(c, depth, u, direction, false) != 0) return 1;
			cost = direct_at<max_move_points>(c, depth, u);
		}
		const int32_t road = Field<int32_t>(c.mem, globals::scenario_road_movement_rate);
		if (attacked && cost <= road) cost = road;
		if (fast && cost == 0) cost = 1;
		moved = true;
		u.moves_used() = plus(u.moves_used(), cost);
		if (from_water && !to_water && cls == UnitType::land) u.moves_used() = direct_at<max_move_points>(c, depth, u);
		// Whether the screen player watches the step, and follows the unit,
		// by the game's preferences for its class: of its own units moved
		// by hand or not, of its enemies' and of the others'.
		const int32_t screen = screen_player(c);
		bool animate = false;
		uint32_t follow = u32(holder) & ~0xffu;
		if (direct_at<is_visible_to>(c, depth, u, screen, 1)) {
			const Game game = the_game(c);
			if (multiplayer(c, depth)) game.debug_bits() = game.debug_bits() & ~network_cleared;
			const bool watched = (game.debug_bits() & reveal_all) == reveal_all ||
			                     direct_at<players::sees_tile>(c, depth, player_of(c, screen), u.x(), u.y()) ||
			                     static_cast<uint8_t>(method_at(c, depth, civ3_unit_in_contact_with, u.addr, {u32(screen)})) ||
			                     sees(c, depth, screen, nx, ny);
			if (watched) {
				const auto prefs = [&] {
					return method_at(c, depth, civ3_game_preferences_for, globals::game,
					                 {u32(type_of(c, u.type()).unit_class())});
				};
				uint32_t animate_bit, follow_bit;
				if (u.owner() == screen_player(c)) {
					const bool by_hand = u.state() == no_orders && !fast;
					animate_bit = by_hand ? 8 : 9;
					follow_bit = by_hand ? 4 : 5;
				} else if (static_cast<uint8_t>(
							   method_at(c, depth, civ3_player_is_enemy_unit, player_of(c, screen_player(c)).addr, {u.addr}))) {
					animate_bit = 0x18;
					follow_bit = 7;
				} else {
					animate_bit = 0x17;
					follow_bit = 6;
				}
				animate = (prefs() >> animate_bit & 1) != 0;
				follow |= prefs() >> follow_bit & 1;
			}
		}
		const bool caps = (import_at(c, depth, imports::GetKeyState, {vk_capital}) & 1) != 0;
		const bool shift = (import_at(c, depth, imports::GetAsyncKeyState, {vk_shift}) >> 8 & 0xff) != 0;
		if (shift != caps) follow &= ~0xffu;
		if (u.group_move()) {
			const uint32_t vector = u.escorters().addr + 0x24;
			for (uint32_t k = 0; k < method_at(c, depth, civ3_int_vector_size, vector); ++k) {
				if (u.escorters().first()[k] != -1) {
					animate = false;
					break;
				}
			}
		}
		if (animate) {
			const Animation a = u.animation();
			a.queued_kind() = kind_none;
			a.unknown_186() = 1;
			if (!free && !multiplayer(c, depth) &&
			    static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(x), u32(y)})))
				method_at(c, depth, civ3_animator_run, globals::tile_effects);
			if (sees(c, depth, screen_player(c), nx, ny)) {
				if (!sees(c, depth, screen_player(c), x, y)) u.unknown_24f() = 1;
			} else if (sees(c, depth, screen_player(c), x, y)) {
				u.unknown_250() = 1;
			}
			u.unknown_1dc() = 1;
			method_at(c, depth, civ3_animator_start_battle, globals::tile_effects);
			if (!free) {
				if (!multiplayer(c, depth))
					method_at(c, depth, civ3_unit_animate_move, u.addr, {u32(x), u32(y), u32(direction), follow, 0});
				else
					mp::queue_move(c, u.id(), x, y, direction, static_cast<uint8_t>(follow),
					               import_at(c, depth, imports::timeGetTime));
			}
			u.unknown_1dc() = 0;
			u.unknown_24f() = 0;
			u.unknown_250() = 0;
			a.unknown_186() = 0;
			a.queued_kind() = kind_idle;
		}
		const City taken = direct_at<map::city_at>(c, depth, nx, ny);
		if (taken && int32_t{taken.owner()} != u.owner() &&
		    static_cast<uint8_t>(method_at(c, depth, civ3_player_capture_city, player_of(c, u.owner()).addr,
		                                   {taken.addr, u.addr, 1, 0})))
			return 0;
		method_at(c, depth, civ3_unit_move, u.addr, {u32(nx), u32(ny)});
		if (animate) {
			const bool own = human(c, u.owner());
			bool run = false;
			if (own || free) {
				if (u.owner() == screen_player(c) && free && u.state() != go_to && own && !u.automated()) {
					if (!multiplayer(c, depth))
						method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(u.x()), u32(u.y())});
					Field<uint8_t>(c.mem, globals::battle_animating) = 1;
					run = true;
				}
			} else {
				const int32_t left = minus(direct_at<max_move_points>(c, depth, u), u.moves_used());
				bool start = left <= 0;
				if (!start) {
					if (static_cast<uint8_t>(method_at(c, depth, civ3_tile_has_units, tile_there(c, depth, nx, ny).addr))) {
						start = true;
					} else if (!sees(c, depth, screen_player(c), nx, ny)) {
						const Game game = the_game(c);
						if (multiplayer(c, depth)) game.debug_bits() = game.debug_bits() & ~network_cleared;
						start = (game.debug_bits() & reveal_all) != reveal_all;
					}
				}
				if (start) {
					Field<uint8_t>(c.mem, globals::battle_animating) = 1;
					method_at(c, depth, civ3_animator_start_battle, globals::tile_effects);
					run = true;
				}
			}
			if (run) {
				method_at(c, depth, civ3_animator_run, globals::tile_effects);
				Field<uint8_t>(c.mem, globals::battle_animating) = 0;
			}
		}
		virtual_at(c, depth, u.addr, unit_after_step, {u32(nx), u32(ny)});
		if (direct_at<can_perform_command>(c, depth, u, command_redraw) &&
		    static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_unit_on_screen, globals::main_screen, {u.addr, 0, 0})))
			Field<uint8_t>(c.mem, globals::map_redraw) = 1;
	}
	if (transport) {
		u.container() = transport.id();
		method_at(c, depth, civ3_unit_set_state, u.addr, {u32(fortify)});
		if (type_has(c, depth, transport.type(), army)) method_at(c, depth, civ3_unit_add_to_army, transport.addr, {u.addr});
	}
	return moved ? 0 : 1;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_set_state, civ3::units::set_state);
CIV3_ADAPTER(unit_pop_next_move, civ3::units::pop_next_move);
CIV3_ADAPTER(unit_may_declare_war, civ3::units::may_declare_war);
CIV3_ADAPTER(unit_confirm_war, civ3::units::confirm_war);
CIV3_ADAPTER(unit_update_sight, civ3::units::update_sight);
CIV3_ADAPTER(unit_attack, civ3::units::attack);
CIV3_ADAPTER(unit_move, civ3::units::move);
CIV3_ADAPTER(unit_step, civ3::units::step);
