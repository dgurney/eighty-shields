// A player's government (civ3/include/civ3/game/player.h, docs/re/players.md,
// "Government, anarchy and the ages"): the turns of anarchy a revolution
// takes, the revolution and the choice of a government after it, the change
// of government with its cities' resettlement, the person's revolution on
// the main screen, war weariness, and the golden and scientific ages with the
// cities' and units' upkeep of a turn. The code is the same in both releases
// but for the compilers' arrangement of blocks and registers, a frame that
// GOG's keeps 4 bytes larger, and a call that GOG's makes a tail jump.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. Its calls are at the depths of the
// original's, below the locals whose addresses it passes.

#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(get_popup_form);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(popup_add_choice);
CIV3_RECOMPILED(popup_form_set_text);
CIV3_RECOMPILED(popup_construct);
CIV3_RECOMPILED(popup_part_construct);
CIV3_RECOMPILED(popup_part_destruct);
CIV3_RECOMPILED(popup_base_destruct);
CIV3_RECOMPILED(table_destruct);
CIV3_RECOMPILED(popup_1468_destruct);
CIV3_RECOMPILED(popup_list_destruct);
CIV3_RECOMPILED(popup_13a8_destruct);
CIV3_RECOMPILED(button_destruct);
CIV3_RECOMPILED(popup_5a4_destruct);
CIV3_RECOMPILED(player_civ_noun);
CIV3_RECOMPILED(player_recompute_auto_improvements);
CIV3_RECOMPILED(player_declare_war);
CIV3_RECOMPILED(mp_start_revolution);
CIV3_RECOMPILED(message_log_add_summary);
CIV3_RECOMPILED(replay_add);
CIV3_RECOMPILED(unit_has_military_ability);
CIV3_RECOMPILED(map_military_owner_at);
CIV3_RECOMPILED(city_do_upkeep);
CIV3_RECOMPILED(airbase_reset_airlift);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// The civilizations' trait whose revolutions are of the least anarchy
// [guess: religious], and its turns; the draws of the rest, and the most
// that its cities over the optimal number add.
constexpr uint32_t trait_short_anarchy = 4;
constexpr int32_t least_anarchy = 2, most_for_cities = 3;
constexpr uint32_t anarchy_draw = 3;
// A city's sizes of the resettlement's levels.
constexpr int32_t resettle_large = 3, resettle_medium = 2, resettle_small = 1;
// The popup's flag in a network game, the vtable slot through which it sets
// its text, its list of choices, and the popup on the stack's parts
// (unit_move.cpp's).
constexpr uint32_t popup_network = 0x4000, popup_text_slot = 0x170, popup_choices = 0x1468;
constexpr uint32_t popup_part = 0x2138, popup_part_vtable = 0x274, popup_part_flag = 0x2134;
// The popup's flags of the choice of a government.
constexpr uint32_t popup_flags_government = 0x40;
// The network's pending message (the mp object's 0x2064 on), of a person's
// choice of a government.
constexpr uint32_t mp_pending = 0x2064, pending_choose_government = 2;
// The player's vtable slot of the AI's best government, and the main
// screen's player.
constexpr uint32_t best_government_slot = 0x1c, main_screen_player = 0x4dbc;
// A player's relation that adds to the war weariness [guess: the war's
// losses of a turn], the weariness below which it does not fall in a war,
// and a mobilized player's [guess: mobilization's value].
constexpr uint32_t relation_weariness = 14;
constexpr int32_t weariness_floor = 30, mobilized = 1;
// Unit abilities: [guess: bombard without a lethal effect] and hidden
// nationality.
constexpr int32_t ability_3 = 3, hidden_nationality = 0x11;
// Treaties of others with whom a war is shared [guess: a military alliance
// and a mutual protection pact].
constexpr uint32_t treaty_1 = 1, treaty_4 = 4;
// The war declared on the invader's behalf: the reason's offset of the
// player for whom.
constexpr int32_t war_reason_offset = 2;
// A scientific age's turns, the replay's event of a golden age.
constexpr int32_t science_age_turns = 20;
constexpr uint32_t replay_golden_age = 0xe;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t remainder(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a % b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

template <class T> Field<T> nth(const Cpu& c, uint32_t first, int32_t q) { return {c.mem, first + u32(q) * player_size}; }
uint32_t player_at(int32_t q) { return civ3::globals::players + u32(q) * player_size; }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool in_game(const Cpu& c, int32_t id) { return (civ3::the_game(c).player_bits() & bit(id)) != 0; }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
uint32_t popup_flag(Cpu& c, uint32_t depth) { return multiplayer(c, depth) ? popup_network : 0; }

civ3::biq::Government government(const Cpu& c, int32_t g) {
	return civ3::Ptr<civ3::biq::Government>(c.mem, civ3::globals::scenario_governments)[u32(g)];
}
civ3::biq::Civilization civ_of(const Cpu& c, int32_t race) {
	return civ3::Ptr<civ3::biq::Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(race)];
}
City city_at(const Cpu& c, int32_t i) { return civ3::find_city(civ3::the_city_list(c), i); }
bool owns(const Player& p, const City& city) { return city && int32_t{city.owner()} == p.id(); }
// Each city of the player's, by the list's last slot as each call leaves it.
template <class F> void each_city(const Cpu& c, const Player& p, F f) {
	for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i)
		if (const City city = city_at(c, i); owns(p, city)) f(city);
}

void summary(Cpu& c, uint32_t depth, uint32_t key) {
	civ3::method_at(c, depth, civ3_message_log_add_summary, civ3::globals::message_log, {key, 0});
}
// The tile at a place, as the original inlines tile_at's index, and its
// territory.
Tile tile_at(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, index);
}
int32_t territory(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return static_cast<int32_t>(civ3::virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::get_territory) & 0xFF);
}

// The popup's destructor as the revolution's confirmation inlines it
// (Steam 0x00427180's, popup_destruct, but for its member at 0x1468's,
// which it calls): its members' destructors, and its part's and its own.
void destruct_popup(Cpu& c, uint32_t depth, uint32_t popup) {
	using civ3::method_at;
	namespace g = civ3::globals;
	method_at(c, depth, civ3_popup_part_destruct, popup + popup_part);
	Field<uint32_t>(c.mem, popup) = g::popup_base_vtable;
	Field<uint32_t>(c.mem, popup + popup_part_vtable) = g::popup_part_base_vtable;
	method_at(c, depth, civ3_popup_base_destruct, popup);
	method_at(c, depth, civ3_table_destruct, popup + 0x1f1c);
	method_at(c, depth, civ3_popup_1468_destruct, popup + 0x1468);
	method_at(c, depth, civ3_popup_list_destruct, popup + 0x1418);
	method_at(c, depth, civ3_popup_list_destruct, popup + 0x13e8);
	Field<uint32_t>(c.mem, popup + 0x13a8) = g::popup_13a8_vtable;
	method_at(c, depth, civ3_popup_13a8_destruct, popup + 0x13a8);
	method_at(c, depth, civ3_button_destruct, popup + 0xcb0);
	method_at(c, depth, civ3_button_destruct, popup + 0x5dc);
	method_at(c, depth, civ3_popup_5a4_destruct, popup + 0x5a4);
	method_at(c, depth, civ3_popup_part_destruct, popup);
}

// Whether a unit counts in a war's weariness: one with an attack, a
// defence, a bombard without ability 3, or else unit_has_military_ability's
// (ability 0x10, or a bombard with ability 3), as the original tests them.
bool military(Cpu& c, uint32_t depth, const Unit& u) {
	if (civ3::direct_at<civ3::units::attack_strength>(c, depth, u) > 0) return true;
	if (civ3::direct_at<civ3::units::defence_strength>(c, depth, u) > 0) return true;
	const auto type = civ3::Ptr<civ3::biq::UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(u.type())];
	if (type.bombard_strength() > 0 && !civ3::direct_at<civ3::units::has_ability>(c, depth, u, ability_3)) return true;
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_unit_has_military_ability, u.addr)) != 0;
}

} // namespace

namespace civ3::players {

// The original calls the optimal number twice where the quotient is at
// most 3 and reads the city count again for the second.
int32_t anarchy_length(rc::Cpu& c, int32_t id) {
	if (static_cast<uint8_t>(virtual_at(c, 4, civ_of(c, nth<int32_t>(c, globals::players_race, id)).addr,
	                                    biq::Civilization::has_trait, {trait_short_anarchy})))
		return least_anarchy;
	constexpr uint32_t depth = 0x10;
	const Game game = the_game(c);
	int32_t turns = plus(direct_at<random::draw>(c, depth, game.random(), anarchy_draw) & 0xFFFF, least_anarchy);
	turns = plus(turns, direct_at<random::draw>(c, depth, game.random(), anarchy_draw) & 0xFFFF);
	const Player p{c.mem, player_at(id)};
	const auto for_cities = [&] {
		const int32_t count = nth<int32_t>(c, globals::players_city_count, id);
		return quotient(c, times(count, 3), direct_at<optimal_city_count>(c, depth, p), "player_anarchy_length");
	};
	int32_t extra = for_cities();
	if (extra > most_for_cities) extra = most_for_cities;
	else extra = for_cities();
	turns = plus(turns, extra);
	if (human(c, nth<int32_t>(c, globals::players_id, id))) return turns;
	const int32_t most =
		Ptr<biq::Difficulty>(c.mem, globals::scenario_difficulties)[u32(game.difficulty())].max_government_transition();
	return most != 0 && most < turns ? most : turns;
}

// The old government is read before the new one is set, as the
// resettlement asks whether they differ.
void set_government(rc::Cpu& c, Player p, int32_t g) {
	constexpr uint32_t depth = 0x10;
	const int32_t old = p.government();
	p.government() = g;
	if (old != g && government(c, g).force_resettlement())
		each_city(c, p, [&](const City& city) { direct_at<cities::force_resettlement>(c, depth, city); });
	method_at(c, depth, civ3_player_recompute_auto_improvements, p.addr);
	direct_at<recompute_maintenance>(c, depth, p);
	each_city(c, p, [&](const City& city) { direct_at<cities::recompute_yields_and_happiness>(c, depth, city); });
}

// The AI's choice is its vtable's; the person's, on the game's popup, of
// the governments but anarchy whose tech it knows or that need none (a tech
// of the count's index, which no one knows, rules one out). In a network
// game the network asks instead.
void choose_government(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	if (!human(c, p.id())) {
		const int32_t g = static_cast<int32_t>(virtual_at(c, depth, p.addr, best_government_slot));
		if (g != -1) direct_at<set_government>(c, depth, p, g);
		return;
	}
	if (p.id() != screen_player(c)) return;
	if (multiplayer(c, depth)) {
		const uint32_t pending = globals::mp_object + mp_pending;
		rc::wr32(c.mem, pending, pending_choose_government);
		for (uint32_t k = 1; k < 5; ++k) rc::wr32(c.mem, pending + 4 * k, none);
		return;
	}
	virtual_at(c, depth, popup, popup_text_slot,
	           {globals::script_path, globals::str_change_government, none, 0, popup_flags_government, 0});
	const Scenario scenario = the_scenario(c);
	int32_t choices = 0;
	for (int32_t g = 0; g < scenario.government_count(); ++g) {
		if (g == scenario.transition_government()) continue;
		const int32_t tech = government(c, g).required_tech();
		if (tech != -1) {
			if (tech == Field<int32_t>(c.mem, globals::scenario_tech_count)) continue;
			if (!(static_cast<uint32_t>(the_game(c).per_tech_1()[u32(tech)].get()) & bit(p.id()))) continue;
		}
		method_at(c, depth, civ3_popup_add_choice, popup + popup_choices, {government(c, g).name().addr, u32(g)});
		++choices;
	}
	if (choices == 0) return;
	const int32_t answer = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0}));
	if (answer >= 0) direct_at<set_government>(c, depth, p, answer);
}

// GOG's tail-jumps to the choice.
void start_revolution(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0xc;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const int32_t old = p.government();
	const int32_t anarchy = the_scenario(c).transition_government();
	if (anarchy == -1 || old == anarchy) return;
	direct_at<set_government>(c, depth, p, anarchy);
	c.ecx = globals::leader_titles;
	const int32_t turns = direct_at<anarchy_length>(c, depth, p.id());
	if (turns <= 1) {
		direct_at<choose_government>(c, off(depth, 0), p);
		return;
	}
	p.unknown_9c() = turns;
	if (p.id() != screen_player(c)) return;
	call_at(c, depth, civ3_text_param_string, {0, government(c, old).name().addr, none, none});
	const uint32_t flag = popup_flag(c, depth);
	virtual_at(c, depth, popup, popup_text_slot, {globals::script_path, globals::str_revolution, none, 0, flag, 0});
	method_at(c, depth, civ3_popup_show, popup, {0, 0});
}

// The weariness of its wars: the mean over the players in the game it has
// contact with (0 for none) of its weariness toward those it is at war
// with.
int32_t war_weariness(rc::Cpu& c, Player p) {
	int32_t sum = 0, count = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!in_game(c, Player{c.mem, player_at(q)}.id()) || !(p.contact()[u32(q)] & 1)) continue;
		++count;
		if (p.at_war()[u32(q)]) sum = plus(sum, p.unknown_cb0()[u32(q)]);
	}
	return count > 0 ? sum / count : 0;
}

// Toward each player in the game: at war, the weariness grows by both
// sides' losses [guess], by one for a military unit of its in the other's
// territory, else falls by one above 30 unless a military unit of the
// other's that it sees is in its territory, and grows by one mobilized; at
// peace, unless mobilized, it falls by a twentieth. Then each military
// unit it sees of a player at war with it in its territory has the players
// of its alliances [guess] at peace with that player declare war.
void update_war_weariness(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x2c;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!in_game(c, nth<int32_t>(c, globals::players_id, q))) continue;
		Field<int32_t> weariness = p.unknown_cb0()[u32(q)];
		if (!p.at_war()[u32(q)]) {
			if (p.mobilized() != mobilized && weariness > 0) weariness = times(weariness, 19) / 20;
			continue;
		}
		bool theirs_entered = false, ours_seen = false;
		weariness = plus(weariness, p.relations()[u32(q)][relation_weariness]);
		const int32_t other = Field<int32_t>(c.mem, player_at(q) + uint32_t{offsetof(Player::Layout, relations)} +
		                                                (u32(p.id()) * 19 + relation_weariness) * 4);
		weariness = plus(weariness, other);
		const IdList units = the_unit_list(c);
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u{c.mem, units.object(i)};
			if (!u || !military(c, depth, u)) continue;
			if (u.owner() == p.id() && territory(c, depth, u.x(), u.y()) == q) theirs_entered = true;
			const int32_t id = p.id();
			const int32_t seen =
				direct_at<units::has_ability>(c, depth, u, hidden_nationality) && id != -1 && id != 0 && id != u.owner()
					? 0
					: u.owner();
			if (seen == q && direct_at<units::is_visible_to>(c, depth, u, p.id(), 1) &&
			    territory(c, depth, u.x(), u.y()) == p.id())
				ours_seen = true;
		}
		if (theirs_entered) weariness = plus(weariness, 1);
		else if (!ours_seen && weariness > weariness_floor) weariness = weariness - 1;
		if (p.mobilized() == mobilized) weariness = plus(weariness, 1);
	}
	const Map map = the_map(c);
	for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(c, t, half, "player_update_war_weariness");
		const int32_t x = (y & 1) + remainder(c, t, half, "player_update_war_weariness") * 2;
		if (territory(c, depth, x, y) != p.id()) continue;
		const int32_t invader =
			static_cast<int32_t>(call_at(c, depth, civ3_map_military_owner_at, {u32(x) & 0xFFFF, u32(y) & 0xFFFF, u32(p.id()), 1}));
		if (invader <= 0 || !p.at_war()[u32(invader)]) continue;
		for (int32_t r = 1; r < int32_t{Player::count}; ++r) {
			const Player ally{c.mem, player_at(r)};
			if (r == p.id() || r == invader || !in_game(c, ally.id())) continue;
			const uint32_t treaty = p.treaties()[u32(r)];
			if (!(treaty & treaty_4) && !(treaty & treaty_1)) continue;
			if (ally.at_war()[u32(invader)]) continue;
			method_at(c, depth, civ3_player_declare_war, ally.addr, {u32(invader), u32(plus(p.id(), war_reason_offset))});
		}
	}
}

// A golden age of the RULE's turns, none for 0, from this turn: its cities
// anew, the person's summary, and the replay's event at its capital.
void start_golden_age(rc::Cpu& c, Player p) {
	const int32_t turns = the_scenario(c).rules().golden_age_turns();
	if (turns == 0) return;
	p.golden_age_end() = plus(turns, the_game(c).turn());
	each_city(c, p, [&](const City& city) { direct_at<cities::recompute_yields_and_happiness>(c, 0x10, city); });
	if (p.id() == screen_player(c)) summary(c, 8, globals::str_summary_golden_age);
	const City capital = city_at(c, p.capital());
	if (capital)
		method_at(c, 8, civ3_replay_add, globals::replay,
		          {replay_golden_age, u32(p.id()), u32(int32_t{capital.x()}), u32(int32_t{capital.y()}), 0, 0});
}

// A scientific age of 20 turns from this one, with the person's summary,
// or its end.
void set_science_age(rc::Cpu& c, Player p, bool start) {
	if (!start) {
		p.unknown_15d0() = p.unknown_15d0() & ~1u;
		return;
	}
	p.unknown_15d0() = p.unknown_15d0() | 1;
	p.unknown_15d4() = plus(the_game(c).turn(), science_age_turns);
	if (p.id() == screen_player(c)) summary(c, 0, globals::str_summary_science_age);
}

// Each of its cities' upkeep, a turn off the loss of its capital, the end
// of a scientific age past its turn (the flag cleared whether or not it was
// set), and its airbases' airlifts of the turn cleared.
void update_cities_and_units(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x10;
	each_city(c, p, [&](const City& city) { method_at(c, depth, civ3_city_do_upkeep, city.addr); });
	if (p.capital_loss_turns() > 0) p.capital_loss_turns() = p.capital_loss_turns() - 1;
	const bool age = (p.unknown_15d0() & 1) != 0;
	if (!age || the_game(c).turn() > p.unknown_15d4()) {
		if (age && p.id() == screen_player(c)) summary(c, depth, globals::str_summary_end_science_age);
		p.unknown_15d0() = p.unknown_15d0() & ~1u;
	}
	const IdList airbases{c, globals::airbase_list};
	for (int32_t i = 0; i <= airbases.last(); ++i) {
		const MapBuilding b{c.mem, airbases.object(i)};
		if (b && int32_t{b.owner()} == p.id()) method_at(c, depth, civ3_airbase_reset_airlift, b.addr);
	}
}

} // namespace civ3::players

namespace civ3::cities {

// A city of a government that forces resettlement loses citizens by its
// size: 3 above the second level's largest size, 2 above the first's, else
// 1, and none that would leave it with none.
void force_resettlement(rc::Cpu& c, City city) {
	const int32_t size = city.population().size();
	const auto level_max = [&](uint32_t k) {
		return int32_t{Field<int32_t>(c.mem, globals::scenario_city_level_max_size + 4 * k)};
	};
	const int32_t most = size > level_max(1) ? resettle_large : size > level_max(0) ? resettle_medium : resettle_small;
	for (int32_t lose = most; lose >= resettle_small; --lose)
		if (size > lose) {
			direct<remove_population>(c, city, lose, -1, false);
			return;
		}
}

} // namespace civ3::cities

namespace civ3::main_screen {

// The screen player's request of a revolution: none in anarchy
// (ALREADYREVOLTING), none with no government but its own to go to
// (REVOLUTIONNOTAVAILABLE, counting the governments but anarchy whose tech
// it knows, its own among them), else confirmed on a popup on the stack,
// through the network in a network game. The popup's text is set through
// its vtable's slot, read from the vtable the original stores.
void confirm_revolution(rc::Cpu& c, gaddr<void> screen) {
	constexpr uint32_t depth = off(0x26d4, 0x26d8);
	const uint32_t popup_local = c.esp - 0x26c0;
	const auto who = [&] { return int32_t{Field<int32_t>(c.mem, screen.addr + main_screen_player)}; };
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const Scenario scenario = the_scenario(c);
	if (scenario.transition_government() == nth<int32_t>(c, globals::players_government, who())) {
		call_at(c, depth, civ3_text_param_string, {0, method_at(c, depth, civ3_player_civ_noun, player_at(who())), none, none});
		const uint32_t flag = popup_flag(c, depth);
		method_at(c, depth, civ3_popup_form_set_text, popup, {globals::script_path, globals::str_already_revolting, none, 0, flag, 0});
		method_at(c, depth, civ3_popup_show, popup, {0, 0});
		return;
	}
	int32_t open = 0;
	for (int32_t g = 0; g < scenario.government_count(); ++g)
		if (g != scenario.transition_government() &&
		    direct_at<players::has_tech>(c, depth, Player{c.mem, player_at(who())}, government(c, g).required_tech()))
			++open;
	if (open <= 1) {
		const uint32_t flag = popup_flag(c, depth);
		virtual_at(c, depth, popup, popup_text_slot,
		           {globals::script_path, globals::str_revolution_not_available, none, 0, flag, 0});
		method_at(c, depth, civ3_popup_show, popup, {0, 0});
		return;
	}
	method_at(c, depth, civ3_popup_construct, popup_local);
	method_at(c, depth, civ3_popup_part_construct, popup_local + popup_part);
	Field<uint32_t>(c.mem, popup_local) = globals::popup_vtable;
	Field<uint32_t>(c.mem, popup_local + popup_part_vtable) = globals::popup_part_vtable;
	Field<uint8_t>(c.mem, popup_local + popup_part_flag) = 0;
	c.ecx = popup_local;
	call_indirect_at(c, depth, Field<uint32_t>(c.mem, globals::popup_vtable + popup_text_slot),
	                 {globals::script_path, globals::str_confirm_revolution, none, 0, 0, 0});
	if (method_at(c, depth, civ3_popup_show, popup_local, {0, 0}) == 0) {
		if (multiplayer(c, depth))
			method_at(c, depth, civ3_mp_start_revolution, globals::mp_object, {u32(who())});
		else
			direct_at<players::start_revolution>(c, depth, Player{c.mem, player_at(who())});
	}
	destruct_popup(c, depth, popup_local);
}

} // namespace civ3::main_screen

CIV3_ADAPTER(player_anarchy_length, civ3::players::anarchy_length);
CIV3_ADAPTER(player_set_government, civ3::players::set_government);
CIV3_ADAPTER(player_choose_government, civ3::players::choose_government);
CIV3_ADAPTER(player_start_revolution, civ3::players::start_revolution);
CIV3_ADAPTER(player_war_weariness, civ3::players::war_weariness);
CIV3_ADAPTER(player_update_war_weariness, civ3::players::update_war_weariness);
CIV3_ADAPTER(player_start_golden_age, civ3::players::start_golden_age);
CIV3_ADAPTER(player_set_science_age, civ3::players::set_science_age);
CIV3_ADAPTER(player_update_cities_and_units, civ3::players::update_cities_and_units);
CIV3_ADAPTER(city_force_resettlement, civ3::cities::force_resettlement);
CIV3_ADAPTER(main_screen_confirm_revolution, civ3::main_screen::confirm_revolution);
