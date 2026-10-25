// A player's production phase (civ3/include/civ3/game/player.h,
// docs/re/players.md, "The production phase"): the barbarians' new units
// at their camps, and for the others the end of a golden age, the AI's
// weights, contacts, the treasury's interest, deals and maintenance,
// research, government, culture, war weariness, rates, the palace and the
// warning of a low treasury. The code is the same in both releases but for
// the compilers' arrangement of blocks.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. Locals whose addresses it passes (the
// direction toward the sea, neighbor_offset's offsets, and the popup of the
// palace's upgrade it constructs on its stack) stay where its frame has
// them, and the calls are below them. Its exception frames, whose handlers
// only unwinding runs, are left out. The treasury is two fields whose sum
// is the gold, split anew at each change by timeGetTime: the original
// calls it at each split, and so does this.

#include <bit>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(player_spawn_unit);
CIV3_RECOMPILED(map_sea_direction);
CIV3_RECOMPILED(player_place_barbarian_camp);
CIV3_RECOMPILED(message_log_add_summary);
CIV3_RECOMPILED(player_check_contact);
CIV3_RECOMPILED(player_collect_income);
CIV3_RECOMPILED(player_pay_unit_maintenance);
CIV3_RECOMPILED(player_improvements_maintenance);
CIV3_RECOMPILED(player_units_maintenance);
CIV3_RECOMPILED(player_sell_improvement);
CIV3_RECOMPILED(player_set_treasury);
CIV3_RECOMPILED(player_advance_research);
CIV3_RECOMPILED(player_update_cities_and_units);
CIV3_RECOMPILED(player_choose_government);
CIV3_RECOMPILED(player_war_weariness);
CIV3_RECOMPILED(player_start_revolution);
CIV3_RECOMPILED(culture_add_turn);
CIV3_RECOMPILED(player_update_war_weariness);
CIV3_RECOMPILED(player_limit_rates);
CIV3_RECOMPILED(palace_add_levels);
CIV3_RECOMPILED(palace_can_upgrade);
CIV3_RECOMPILED(palace_upgrade);
CIV3_RECOMPILED(palace_view_show);
CIV3_RECOMPILED(play_sound_effect);
CIV3_RECOMPILED(popup_construct);
CIV3_RECOMPILED(popup_part_construct);
CIV3_RECOMPILED(popup_part_destruct);
CIV3_RECOMPILED(popup_base_destruct);
CIV3_RECOMPILED(table_destruct);
CIV3_RECOMPILED(popup_1674_destruct);
CIV3_RECOMPILED(popup_1bec_destruct);
CIV3_RECOMPILED(arena_list_destruct);
CIV3_RECOMPILED(popup_13a8_destruct);
CIV3_RECOMPILED(button_destruct);
CIV3_RECOMPILED(popup_5a4_destruct);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(player_in_game);
CIV3_RECOMPILED(player_cities_gold);
CIV3_RECOMPILED(player_cities_corruption);
CIV3_RECOMPILED(player_gold_paid);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::biq::Building;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// The frame below the entry esp: the original's esp after its prologue, and
// its locals whose addresses it passes.
constexpr uint32_t depth = 0x26f4;
constexpr uint32_t direction_at = 0x26cc, dx_at = 0x26c8, dy_at = 0x26c4, popup_at = 0x26c0;
// The popup's part (Steam 0x0062b5a0's popup), and the vtable slot through
// which it sets its text.
constexpr uint32_t popup_part = 0x2138, popup_part_vtable = 0x274, popup_part_flag = 0x2134, popup_text_slot = 0x170;
// The popup's flags of the palace's upgrade [guess: no cancel].
constexpr uint32_t popup_flags_palace = 0x40;
// The palaces' records, one per player.
constexpr uint32_t palace_size = 0xb0;
// The sound of the palace's upgrade.
constexpr uint32_t sound_palace = 0x10;
// The kind of war weariness under which a government falls to anarchy
// (Government::war_weariness), above the weariness it does at.
constexpr int32_t war_weariness_revolts = 2, revolt_weariness = 0x5a;
// The game type at which the network game's turn skips the cities' and
// units' upkeep [guess].
constexpr int32_t game_type_2 = 2;
// The wonders' interest on the treasury: one in 20 of the gold for each, at
// most 50.
constexpr int32_t interest_divisor = 20, interest_cap = 50;
// A sea larger than this is no lake.
constexpr int32_t lake_tiles = 20;
// The splits of the treasury: of a positive treasury, by its own size, of
// none, by this.
constexpr uint32_t split_none = 0xd431;
constexpr int32_t split_offset = 0x3039, split_none_offset = 0x8235;
// Below this the screen's player hears of a falling treasury.
constexpr int32_t low_treasury = 10;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, "player_do_production_phase");
	return a / b;
}
int32_t remainder(Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, "player_do_production_phase");
	return a % b;
}

uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t players_in_game(const Cpu& c) { return std::popcount(uint32_t{civ3::the_game(c).player_bits()}); }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
template <class T> Field<T> nth(const Cpu& c, uint32_t first, int32_t q) { return {c.mem, first + u32(q) * player_size}; }
int32_t gold(const Player& p) { return plus(p.gold_key(), p.gold_rest()); }

UnitType unit_type(const Cpu& c, int32_t t) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)];
}
civ3::biq::Government government(const Cpu& c, int32_t g) {
	return civ3::Ptr<civ3::biq::Government>(c.mem, civ3::globals::scenario_governments)[u32(g)];
}
civ3::biq::Rules rules(const Cpu& c) { return civ3::the_scenario(c).rules(); }

// The treasury anew: none for less than none.
void set_gold(Cpu& c, const Player& p, int32_t total) {
	if (total < 0) total = 0;
	const uint32_t time = civ3::import_at(c, depth, civ3::imports::timeGetTime);
	const int32_t key = total > 0 ? minus(static_cast<int32_t>(time % u32(total)), split_offset)
	                              : minus(static_cast<int32_t>(time % split_none), split_none_offset);
	p.gold_key() = key;
	p.gold_rest() = minus(total, key);
}

// What its units of a class number, as a word.
int16_t units_of_class(const Cpu& c, const Player& p, int32_t unit_class) {
	int32_t sum = 0;
	for (int32_t t = 0; t < Field<int32_t>(c.mem, civ3::globals::scenario_unit_type_count); ++t)
		if (unit_type(c, t).unit_class() == unit_class) sum = plus(sum, p.unit_type_counts()[u32(t)]);
	return static_cast<int16_t>(sum);
}

// Its cities' fields, summed.
template <class F> int32_t sum_cities(Cpu& c, const Player& p, F field) {
	int32_t sum = 0;
	for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i) {
		const City city{c, civ3::direct_at<civ3::id_list::object>(c, depth, civ3::the_city_list(c), i)};
		if (city && int32_t{city.owner()} == p.id()) sum = plus(sum, field(city));
	}
	return sum;
}

// The tile at a camp's index, as the original inlines tile_at's.
Tile camp_tile(Cpu& c, int32_t y, uint32_t half_x) {
	const Map map = civ3::the_map(c);
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + half_x) & 0xFFFF);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, index);
}

// A barbarian unit of the type at (x, y), of the camp's tribe, made a
// conscript.
void spawn(Cpu& c, const Player& p, int32_t type, int32_t x, int32_t y, const Tile& camp) {
	const auto tribe = static_cast<int16_t>(civ3::virtual_at(c, depth, camp.addr, Tile::get_barbarian_tribe));
	const civ3::Unit u{c.mem, civ3::method_at(c, depth, civ3_player_spawn_unit, p.addr,
	                                          {u32(type), u32(x), u32(y), u32(int32_t{tribe}), none, 0, 0, none})};
	if (u) u.experience() = 0;
}

// The barbarians' turn: at each camp, while they have fewer land units than
// the activity allows, a land unit at one draw in 8, and late in the game a
// sea unit beside it on a sea that is no lake; a new camp where there are
// fewer camps than other players.
void barbarians(Cpu& c, const Player& p) {
	const uint32_t entry = c.esp;
	const Map map = civ3::the_map(c);
	if (map.world().barbarian_activity() <= 0) return;
	const civ3::Game game = civ3::the_game(c);
	if (game.city_count() < minus(times(players_in_game(c), 2), 2)) return;
	const bool late = game.city_count() > minus(times(players_in_game(c), 4), 4);
	int32_t camps = 0;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(c, i & 0xFFFF, half);
		const int32_t x = plus(y & 1, times(remainder(c, i & 0xFFFF, half), 2));
		const uint32_t half_x = (u32(x) & 0xFFFF) >> 1;
		if (!static_cast<uint8_t>(civ3::virtual_at(c, depth, camp_tile(c, y, half_x).addr, Tile::has_camp, {0})))
			continue;
		++camps;
		const int32_t activity = map.world().barbarian_activity();
		if (units_of_class(c, p, UnitType::land) < times(times(players_in_game(c) - 1, activity), 2) &&
		    (civ3::direct_at<civ3::random::draw>(c, depth, game.random(), 8) & 0xFFFF) == 0) {
			const int32_t type = late ? rules(c).advanced_barbarian() : rules(c).basic_barbarian();
			spawn(c, p, type, x & 0xFFFF, y & 0xFFFF, camp_tile(c, y, half_x));
		}
		if (!late) continue;
		const int32_t sea = units_of_class(c, p, UnitType::sea);
		if (sea >= times(players_in_game(c) - 1, map.world().barbarian_activity()) / 2 ||
		    (civ3::direct_at<civ3::random::draw>(c, depth, game.random(), 8) & 0xFFFF) != 0)
			continue;
		const int32_t cx = x & 0xFFFF, cy = y & 0xFFFF;
		const Field<int32_t> direction{c.mem, entry - direction_at};
		if (!static_cast<uint8_t>(civ3::method_at(c, depth, civ3_map_sea_direction, civ3::globals::map,
		                                          {u32(cx), u32(cy), u32(p.id()), direction.addr, 0})) ||
		    direction == 0)
			continue;
		const Field<int32_t> dx{c.mem, entry - dx_at}, dy{c.mem, entry - dy_at};
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, direction, civ3::gaddr<int32_t>(dx.addr),
		                                            civ3::gaddr<int32_t>(dy.addr));
		const int32_t nx = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(cx, dx));
		const int32_t ny = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(cy, dy));
		const Tile there = civ3::direct_at<civ3::map::tile_at>(c, depth, nx, ny);
		const int16_t landmass = static_cast<int16_t>(civ3::virtual_at(c, depth, there.addr, Tile::get_landmass));
		const civ3::Ptr<civ3::Continent> continents{c.mem, civ3::globals::map_continents};
		if (continents[u32(int32_t{landmass})].tile_count() <= lake_tiles) continue;
		const Tile camp = camp_tile(c, y, half_x);
		spawn(c, p, rules(c).barbarian_sea_unit(), nx, ny, camp);
	}
	if (camps < players_in_game(c) - 1) civ3::method_at(c, depth, civ3_player_place_barbarian_camp, p.addr);
}

// The improvements' maintenance, from the treasury; one it cannot pay sells
// an improvement of a city at difficulties above the first.
void pay_improvements(Cpu& c, const Player& p) {
	const int32_t cost =
		static_cast<int32_t>(civ3::method_at(c, depth, civ3_player_improvements_maintenance, p.addr, {u32(p.government())}));
	if (cost <= gold(p)) {
		civ3::method_at(c, depth, civ3_player_set_treasury, p.addr, {u32(minus(gold(p), cost))});
		return;
	}
	set_gold(c, p, 0);
	if (p.difficulty() >= 1) civ3::method_at(c, depth, civ3_player_sell_improvement, p.addr);
}

// The popup's destructor as the original inlines it (Steam 0x00427180's,
// popup_destruct): its members' destructors, two arena lists' that restore
// the object arena they kept, and its part's and its own.
void destruct_popup(Cpu& c, uint32_t popup) {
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
	for (const uint32_t list : {popup + 0x1440, popup + 0x1410}) {
		method_at(c, depth, civ3_arena_list_destruct, list);
		Field<uint32_t>(c.mem, g::object_arena) = Field<uint32_t>(c.mem, list + 4);
		Field<uint32_t>(c.mem, list) = g::arena_object_vtable;
	}
	Field<uint32_t>(c.mem, popup + 0x13a8) = g::popup_13a8_vtable;
	method_at(c, depth, civ3_popup_13a8_destruct, popup + 0x13a8);
	method_at(c, depth, civ3_button_destruct, popup + 0xcb0);
	method_at(c, depth, civ3_button_destruct, popup + 0x5dc);
	method_at(c, depth, civ3_popup_5a4_destruct, popup + 0x5a4);
	method_at(c, depth, civ3_popup_part_destruct, popup);
}

// The palace's upgrade that the screen's player chooses, on its stack's
// popup, and the palace's view unless it is cancelled.
void palace_popup(Cpu& c, const Player& p, uint32_t palace) {
	const uint32_t popup = c.esp - popup_at;
	civ3::call_at(c, depth, civ3_play_sound_effect, {sound_palace});
	civ3::method_at(c, depth, civ3_palace_upgrade, palace);
	civ3::method_at(c, depth, civ3_popup_construct, popup);
	civ3::method_at(c, depth, civ3_popup_part_construct, popup + popup_part);
	Field<uint32_t>(c.mem, popup) = civ3::globals::popup_vtable;
	Field<uint32_t>(c.mem, popup + popup_part_vtable) = civ3::globals::popup_part_vtable;
	Field<uint8_t>(c.mem, popup + popup_part_flag) = 0;
	c.ecx = popup;
	civ3::call_indirect_at(c, depth, Field<uint32_t>(c.mem, civ3::globals::popup_vtable + popup_text_slot),
	                       {civ3::globals::script_path, civ3::globals::str_palace_view_upgrade, none, 0,
	                        popup_flags_palace, 0});
	if (civ3::method_at(c, depth, civ3_popup_show, popup, {0, 0}) == 0)
		civ3::method_at(c, depth, civ3_palace_view_show, civ3::globals::palace_view,
		                {civ3::globals::palaces + u32(p.id()) * palace_size});
	Field<uint8_t>(c.mem, civ3::globals::map_redraw) = 1;
	destruct_popup(c, popup);
}

// Whether next turn's gold, as the treasury's forecast has it, falls below
// what it has by more than it has, and below 10.
bool treasury_falls(Cpu& c, const Player& p) {
	const int32_t commerce = sum_cities(c, p, [](const City& city) {
		return plus(city.yields()[City::commerce_net], city.yields()[City::corruption]);
	});
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (static_cast<uint8_t>(civ3::method_at(c, depth, civ3_player_in_game, civ3::globals::players + u32(q) * player_size)))
			paid_to_it = plus(paid_to_it, Field<int32_t>(c.mem, civ3::globals::players_unknown_e30 + u32(q) * player_size +
			                                                         u32(p.id()) * 4));
	int32_t income = plus(static_cast<int32_t>(civ3::method_at(c, depth, civ3_player_cities_gold, p.addr)), paid_to_it);
	income = plus(income, commerce);
	const int32_t wonders = civ3::direct_at<civ3::players::count_wonders_with_small_flag>(
		c, depth, p, Building::treasury_interest, City{c, 0});
	income = plus(income, std::min(times(wonders, gold(p)) / interest_divisor, interest_cap));
	const int32_t science = sum_cities(c, p, [](const City& city) { return int32_t{city.yields()[City::science]}; });
	const int32_t luxury = sum_cities(c, p, [](const City& city) { return int32_t{city.yields()[City::luxury]}; });
	int32_t spent = static_cast<int32_t>(civ3::method_at(c, depth, civ3_player_cities_corruption, p.addr));
	spent = plus(plus(spent, luxury), science);
	const int32_t g = p.government();
	const int32_t units = static_cast<int32_t>(civ3::method_at(c, depth, civ3_player_units_maintenance, p.addr, {u32(g)}));
	const int32_t upkeep =
		plus(units, static_cast<int32_t>(civ3::method_at(c, depth, civ3_player_improvements_maintenance, p.addr, {u32(g)})));
	const int32_t paid = static_cast<int32_t>(civ3::method_at(c, depth, civ3_player_gold_paid, p.addr));
	const int32_t net = minus(minus(minus(income, upkeep), spent), paid);
	return net < 0 && plus(gold(p), net) < low_treasury;
}

} // namespace

namespace civ3::players {

// The direction toward the sea, neighbor_offset's offsets and the popup are
// locals below the entry esp (0x26cc, 0x26c8, 0x26c4 and 0x26c0). A deal's
// gold a turn from another player (unknown_e30 by the payer) is at most the
// payer's treasury in a network game where a person plays the payer, and
// the gold it pays at most its own where a person plays it. At one draw in 4
// its units' maintenance is paid before its improvements', else after.
void do_production_phase(rc::Cpu& c, Player p) {
	if (p.id() == 0) {
		barbarians(c, p);
		return;
	}
	const Game game = the_game(c);
	if (p.golden_age_end() == game.turn()) {
		for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
			const City city{c, direct_at<id_list::object>(c, depth, the_city_list(c), i)};
			if (city && int32_t{city.owner()} == p.id()) direct_at<cities::recompute_yields_and_happiness>(c, depth, city);
		}
		if (p.id() == screen_player(c))
			method_at(c, depth, civ3_message_log_add_summary, globals::message_log, {globals::str_summary_end_golden_age, 0});
	}
	if (human(c, p.id())) {
		for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_unit_type_count); ++t) {
			Field<int16_t> w = p.unknown_15f8()[u32(t)];
			if (w > 0) w = static_cast<int16_t>(w - 1);
			else if (w < 0) w = static_cast<int16_t>(w + 1);
		}
		for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b) {
			Field<int16_t> w = p.unknown_15e4()[u32(b)];
			if (w > 0) w = static_cast<int16_t>(w - 1);
		}
	}
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (q != p.id() && (game.player_bits() & bit(nth<int32_t>(c, globals::players_id, q))) &&
		    !(p.contact()[u32(q)] & Player::has_contact))
			method_at(c, depth, civ3_player_check_contact, p.addr, {u32(q)});
	if (!human(c, p.id())) virtual_at(c, depth, p.addr, Player::slot_2c);

	// The wonders' interest, then the deals' gold.
	const int32_t wonders = direct_at<count_wonders_with_small_flag>(c, depth, p, biq::Building::treasury_interest, City{c, 0});
	const int32_t had = gold(p);
	set_gold(c, p, plus(had, std::min(times(wonders, had) / interest_divisor, interest_cap)));
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id() || !(game.player_bits() & bit(nth<int32_t>(c, globals::players_id, q)))) continue;
		const int32_t owed = nth<int32_t>(c, globals::players_unknown_e30 + u32(p.id()) * 4, q);
		int32_t v = owed;
		if (multiplayer(c) && human(c, nth<int32_t>(c, globals::players_id, q))) {
			const int32_t has = plus(nth<int32_t>(c, globals::players_gold_key, q), nth<int32_t>(c, globals::players_gold_rest, q));
			if (has < owed) v = has;
		}
		set_gold(c, p, plus(gold(p), v));
	}
	method_at(c, depth, civ3_player_collect_income, p.addr);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id() || !(game.player_bits() & bit(nth<int32_t>(c, globals::players_id, q)))) continue;
		int32_t v = p.unknown_e30()[u32(q)];
		if (multiplayer(c) && human(c, p.id())) {
			const int32_t id = p.id();
			const int32_t has = plus(nth<int32_t>(c, globals::players_gold_rest, id), Field<int32_t>(c.mem, globals::players + u32(id) * player_size + 0x44));
			if (has < v) v = plus(nth<int32_t>(c, globals::players_gold_rest, id), nth<int32_t>(c, globals::players_gold_key, id));
		}
		set_gold(c, p, plus(minus(p.gold_key(), v), p.gold_rest()));
	}
	if ((direct_at<random::draw>(c, depth, game.random(), 4) & 0xFFFF) == 0) {
		method_at(c, depth, civ3_player_pay_unit_maintenance, p.addr);
		pay_improvements(c, p);
	} else {
		pay_improvements(c, p);
		method_at(c, depth, civ3_player_pay_unit_maintenance, p.addr);
	}

	method_at(c, depth, civ3_player_advance_research, p.addr);
	if (!(multiplayer(c) && Field<int32_t>(c.mem, globals::mp_game_type) == game_type_2))
		method_at(c, depth, civ3_player_update_cities_and_units, p.addr);
	if (p.government() == the_scenario(c).transition_government()) {
		if (p.unknown_9c() > 0) p.unknown_9c() = p.unknown_9c() - 1;
		if (p.unknown_9c() == 0) method_at(c, depth, civ3_player_choose_government, p.addr);
	} else if (government(c, p.government()).war_weariness() == war_weariness_revolts &&
	           static_cast<int32_t>(method_at(c, depth, civ3_player_war_weariness, p.addr)) > revolt_weariness) {
		method_at(c, depth, civ3_player_start_revolution, p.addr);
	}
	method_at(c, depth, civ3_culture_add_turn, p.culture().addr);
	method_at(c, depth, civ3_player_update_war_weariness, p.addr);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!(game.player_bits() & bit(nth<int32_t>(c, globals::players_id, q)))) continue;
		Field<uint32_t> contact = p.contact()[u32(q)];
		if (!(contact & Player::has_contact)) continue;
		contact = contact & ~Player::military_map;
		Field<uint8_t> d90 = p.unknown_d90()[u32(q)];
		if (d90 != 0 && (direct_at<random::draw>(c, depth, game.random(), 3) & 0xFFFF) == 0) d90 = 0;
	}
	if (!human(c, p.id())) virtual_at(c, depth, p.addr, Player::slot_30);
	if (!human(c, p.id())) {
		virtual_at(c, depth, p.addr, Player::slot_24);
		virtual_at(c, depth, p.addr, Player::slot_28);
	}
	method_at(c, depth, civ3_player_limit_rates, p.addr);
	method_at(c, depth, civ3_palace_add_levels, globals::palaces + u32(p.id()) * palace_size, {u32(p.id())});
	if (static_cast<uint8_t>(method_at(c, depth, civ3_palace_can_upgrade, globals::palaces + u32(p.id()) * palace_size)) &&
	    p.id() == screen_player(c) && !multiplayer(c) && the_scenario(c).game_setup().unknown_1a72() == 0) {
		palace_popup(c, p, globals::palaces + u32(p.id()) * palace_size);
	}
	if (p.id() == screen_player(c) && treasury_falls(c, p))
		method_at(c, depth, civ3_message_log_add_summary, globals::message_log, {globals::str_summary_low_treasury, 0});
}

} // namespace civ3::players

CIV3_ADAPTER(player_do_production_phase, civ3::players::do_production_phase);
