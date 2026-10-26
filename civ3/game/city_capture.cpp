// The taking of a city (civ3/include/civ3/game/city.h, player.h,
// docs/re/cities.md, "Taking a city"): a player's capture of a city (C3X's
// Leader_capture_city), the barbarians' raid that takes its place, the
// change of owner (C3X's Leader_do_capture_city), a city razed by its taker,
// the loser's new capital and lost spaceship, the citizens' resistance and
// the city's animation off the map. The code is the same in both releases
// but for the order of a few reads, GOG's moves of the link's constant
// strings where Steam has strcat, and the frames' locals, which GOG keeps
// elsewhere and nothing reads after.
//
// The original reads some of the players' fields through the player's
// address and others through the players_ globals of the first player's,
// indexed by a player, and the releases differ in which for a few (the
// loser's treasury in the gold taken): the game has each in one place. The
// hand-written code mostly follows Steam's, and writes where both write.
// The locals whose addresses go to callees stay where Steam's frames have
// them, and the calls are below them: the city order's type and id, the
// change of owner's copy of the city's CTPG, a sea's direction and
// neighbor_offset's offsets.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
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
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(popup_form_set_text);
CIV3_RECOMPILED(popup_set_text_key);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(text_param_int);
CIV3_RECOMPILED(government_leader_title);
CIV3_RECOMPILED(player_leader_gender);
CIV3_RECOMPILED(play_city_sound);
CIV3_RECOMPILED(main_screen_map_message);
CIV3_RECOMPILED(city_size_level);
CIV3_RECOMPILED(city_bombard_defence);
CIV3_RECOMPILED(city_bombard_building);
CIV3_RECOMPILED(city_count_citizens_of_race);
CIV3_RECOMPILED(city_remove_population);
CIV3_RECOMPILED(city_order_cost);
CIV3_RECOMPILED(city_get_order);
CIV3_RECOMPILED(city_raze);
CIV3_RECOMPILED(city_reset_specialists);
CIV3_RECOMPILED(city_stop_working_tile);
CIV3_RECOMPILED(city_resisting_citizens);
CIV3_RECOMPILED(city_has_unprotected_improvement);
CIV3_RECOMPILED(city_largest_adjacent_sea);
CIV3_RECOMPILED(city_recompute_cultural_level);
CIV3_RECOMPILED(city_force_resettlement);
CIV3_RECOMPILED(city_zoom_to);
CIV3_RECOMPILED(city_ctpg_construct);
CIV3_RECOMPILED(dataio_assign);
CIV3_RECOMPILED(citizen_update_resistance);
CIV3_RECOMPILED(unit_animation_release);
CIV3_RECOMPILED(player_landmass_changed);
CIV3_RECOMPILED(player_spawn_unit);
CIV3_RECOMPILED(player_set_capital);
CIV3_RECOMPILED(player_set_relation);
CIV3_RECOMPILED(player_recompute_auto_improvements);
CIV3_RECOMPILED(player_recompute_maintenance);
CIV3_RECOMPILED(player_recompute_landmasses);
CIV3_RECOMPILED(map_sea_direction);
CIV3_RECOMPILED(map_view_refresh);
CIV3_RECOMPILED(tile_road_bonus);
CIV3_RECOMPILED(replay_add);
CIV3_RECOMPILED(mp_forget_city);
CIV3_RECOMPILED(mp_send_city);
CIV3_RECOMPILED(mp_send_city_owner);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(dataio_destruct);

namespace {

using civ3::City;
using civ3::Citizen;
using civ3::CityCtpg;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::gaddr;
using civ3::biq::Building;
using civ3::biq::Civilization;
using civ3::biq::Government;
using civ3::biq::UnitType;
using civ3::biq::WorkerJob;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
// The popup's text method and its flag of a network game.
constexpr uint32_t popup_text_slot = 0x170, popup_network = 0x4000;
// The barbarians' raid: the shields up to which it takes a citizen or gold
// rather than the production, and the sound of a raid (play_city_sound's
// 0; its 1 to 3 are a riot's).
constexpr int32_t raid_shields = 10;
constexpr uint32_t raid_sound = 0;
// The city's levels (city_size_level): a town, a city, a metropolis.
constexpr int32_t town = 0, city_level = 1;
// The unit types' special actions that double the gold taken [guess: which
// actions].
constexpr uint32_t plunders = 0x10080000;
// The game's flags of the score of cities taken and of the end of a player
// who loses as many cities as unknown_340[0] [guess: which modes], and
// unknown_340's points of a citizen taken and that count.
constexpr uint32_t score_games = 0x26000, elimination_games = 0x400;
constexpr uint32_t city_points = 8, cities_to_eliminate = 0;
// A player's relations with another (Player::relations) that a capture
// counts [guess: what they mean]: 13 and 14 the cities taken by force, 15 a
// conversion refused, 16 a city razed; and what a capture adds to them.
constexpr uint32_t taken_13 = 13, taken_14 = 14, refused = 15;
constexpr int32_t taken_weight = 0x10;
// The network object's pending message of a city converted (Steam
// 0x00767364 on): its kind, the city's id, the taker, the loser and -1;
// the kinds of a city with a wonder and of one without.
constexpr uint32_t mp_pending = 0x2064;
constexpr uint32_t pending_wonder = 0x1000, pending_plain = 0x800;
// The BLDG flags a change of owner asks: the palace's (removed with the
// capital), and the small wonders' (removed); and the chance in 4 of a
// building's survival lost to a city taken by force without its
// taker's citizens.
constexpr uint32_t palace = Building::center_of_empire, small_wonder = Building::small_wonder;
constexpr uint32_t sacked = 4;
// The city's status bits a change of owner clears [guess: what they are].
constexpr uint32_t status_cleared = 0x1f;
// The turns of grace from the culture flip of a city taken by force, and of
// one that changed hands otherwise.
constexpr int32_t grace_taken = 1, grace_other = 10;
// The replay's kind of a city taken.
constexpr uint32_t replay_taken = 4;
// The city's animation kind that a change of owner leaves [guess: what it
// is], and CTPG's byte that keeps it.
constexpr int32_t kept_animation = 0xb;
// The tiles around a city that the change of owner's refresh looks at, and
// the 288 the new capital counts.
constexpr int32_t area_tiles = 21, capital_tiles = 0x121;
// The roads of a city's tile.
constexpr uint32_t road = 1, road_and_railroad = 3;
constexpr int32_t railroad_job = 4;
// The class of sea units, and the seas a ship flees to its capital on
// (more tiles than this).
constexpr int32_t sea = 1, small_sea = 0x14;
// count_units_at's filter of the units a new capital counts [guess].
constexpr uint32_t capital_units = 4;
// The orders (Unit::State) of a unit of the loser's sent home.
constexpr int32_t no_orders = 0;
// The city order's kinds (City::OrderType).
constexpr int32_t order_improvement = 1, order_unit = 2;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
uint32_t network(Cpu& c, uint32_t depth) { return multiplayer(c, depth) ? popup_network : 0; }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
Civilization civ_of(const Cpu& c, int32_t race) {
	return Ptr<Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(race)];
}
Building building(const Cpu& c, int32_t b) { return Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)]; }
int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
UnitType type_of(const Cpu& c, int32_t t) { return Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)]; }
int32_t level_size(const Cpu& c, uint32_t k) {
	return Field<int32_t>(c.mem, civ3::globals::scenario_city_level_max_size + 4 * k);
}
// The city's level, as the original inlines city_size_level.
int32_t size_level(const Cpu& c, const City& city) {
	const int32_t size = city.population().size();
	return size > level_size(c, 1) ? 2 : size > level_size(c, 0) ? 1 : 0;
}
// A relation of `p` with another (Player::relations).
Field<int32_t> relation(const Player& p, int32_t other, uint32_t k) { return p.relations()[u32(other)][k]; }

// idiv's: a divide error for none and for the one quotient that does not fit.
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

// A treasury anew, split by timeGetTime as player_set_treasury splits it:
// none for less than none.
void set_gold(Cpu& c, uint32_t depth, Field<int32_t> key, Field<int32_t> rest, int32_t total) {
	if (total < 0) total = 0;
	const uint32_t time = civ3::import_at(c, depth, civ3::imports::timeGetTime);
	const int32_t k = total > 0 ? minus(static_cast<int32_t>(time % u32(total)), 0x3039)
	                            : minus(static_cast<int32_t>(time % 0xd431u), 0x8235);
	key = k;
	rest = minus(total, k);
}
void set_gold(Cpu& c, uint32_t depth, const Player& p, int32_t total) {
	set_gold(c, depth, p.gold_key(), p.gold_rest(), total);
}
int32_t gold(const Player& p) { return plus(p.gold_rest(), p.gold_key()); }

void text_param(Cpu& c, uint32_t depth, uint32_t index, uint32_t text) {
	civ3::call_at(c, depth, civ3_text_param_string, {index, text, none, none});
}
void int_param(Cpu& c, uint32_t depth, uint32_t index, int32_t value) {
	civ3::call_at(c, depth, civ3_text_param_int, {index, u32(value)});
}
// The leader's title of a player of its government and gender, as the
// original inlines player_leader_gender; the noun and adjective of its
// civilization, as it inlines player_civ_noun and player_civ_adjective.
uint32_t leader_title(Cpu& c, uint32_t depth, const Player& p) {
	const int32_t gender = rc::rd8(c.mem, p.custom_leader_name().addr) ? p.custom_gender().get()
	                                                                     : civ_of(c, p.race()).leader_gender().get();
	return civ3::method_at(c, depth, civ3_government_leader_title, civ3::globals::leader_titles,
	                       {u32(p.government()), u32(gender)});
}
uint32_t noun(Cpu& c, uint32_t depth, const Player& p) {
	if (rc::rd8(c.mem, p.custom_noun().addr)) return p.custom_noun().addr;
	return civ3::virtual_at(c, depth, civ_of(c, p.race()).addr, Civilization::get_noun);
}
uint32_t adjective(Cpu& c, uint32_t depth, const Player& p) {
	if (rc::rd8(c.mem, p.custom_adjective().addr)) return p.custom_adjective().addr;
	return civ3::virtual_at(c, depth, civ_of(c, p.race()).addr, Civilization::get_adjective);
}
// A raiding barbarian's tribe: the first RACE record's city names, 0x18
// bytes each.
uint32_t tribe_name(const Cpu& c, const Unit& u) {
	const uint32_t names = rc::rd32(c.mem, Field<uint32_t>(c.mem, civ3::globals::scenario_civilizations) + 0x14);
	return names + u32(u.barbarian_tribe()) * 0x18;
}

// The popup's text through its virtual method, popup_form_set_text or
// popup_set_text_key, and its show.
void popup_text(Cpu& c, uint32_t depth, uint32_t popup, uint32_t key) {
	const uint32_t flag = network(c, depth);
	civ3::virtual_at(c, depth, popup, popup_text_slot, {civ3::globals::script_path, key, none, 0, flag, 0});
}
void popup_form_text(Cpu& c, uint32_t depth, uint32_t popup, uint32_t key) {
	const uint32_t flag = network(c, depth);
	civ3::method_at(c, depth, civ3_popup_form_set_text, popup, {civ3::globals::script_path, key, none, 0, flag, 0});
}
void popup_key(Cpu& c, uint32_t depth, uint32_t popup, uint32_t key) {
	const uint32_t flag = network(c, depth);
	civ3::method_at(c, depth, civ3_popup_set_text_key, popup, {civ3::globals::script_path, key, none, 0, flag});
}
int32_t show(Cpu& c, uint32_t depth, uint32_t popup) {
	return static_cast<int32_t>(civ3::method_at(c, depth, civ3_popup_show, popup, {0, 0}));
}

// The C runtime's strcat into the game's temporary string.
void append(Cpu& c, uint32_t s) {
	uint32_t to = civ3::globals::temp_str;
	while (rc::rd8(c.mem, to)) ++to;
	for (uint8_t b = 1; b;) rc::wr8(c.mem, to++, b = rc::rd8(c.mem, s++));
}
// The city's great wonders as a link in the temporary string, the text's
// fourth parameter: each wonder's link starts the string anew, so only the
// last one's is in it. Whether it has one.
bool wonders_param(Cpu& c, uint32_t depth, const City& city) {
	bool any = false;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if ((building(c, b).characteristics() & 0xff & Building::wonder) != Building::wonder) continue;
		if (!civ3::direct_at<civ3::cities::has_improvement>(c, depth, city, b, false)) continue;
		rc::wr8(c.mem, civ3::globals::temp_str, 0);
		append(c, civ3::globals::str_link_open);
		append(c, building(c, b).name().addr);
		append(c, civ3::globals::str_link_equals);
		append(c, building(c, b).civilopedia().addr);
		append(c, civ3::globals::str_link_close);
		any = true;
	}
	if (any) text_param(c, depth, 3, civ3::globals::temp_str);
	return any;
}

// The loser's count of cities lost, and its end checked: in the game of
// elimination it is out with as many as the game's count. The flag is the
// low byte of an argument slot that the original reuses (`high` the rest
// of it, as Steam leaves it; GOG reuses another slot), which the callee
// reads as a byte.
void count_loss(Cpu& c, uint32_t depth, const Player& loser, int32_t landmass, int32_t taker, uint32_t high) {
	loser.cities_lost() += 1;
	const Game game = civ3::the_game(c);
	const bool out = (game.flags() & elimination_games) && loser.cities_lost() >= game.unknown_340()[cities_to_eliminate];
	civ3::method_at(c, depth, civ3_player_landmass_changed, loser.addr,
	                {u32(landmass), u32(taker), (high & ~0xffu) | (out ? 1u : 0u)});
}

} // namespace

namespace civ3::players {

// The city order's type and id are below the entry esp, at -4 and -8.
bool capture_city(rc::Cpu& c, Player p, City city, Unit u, bool involuntary, bool converted) {
	constexpr uint32_t depth = 8;
	const uint32_t order_type = c.esp - 4, order_id = c.esp - 8;
	int32_t bonus = 0;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	bool wonders = false;
	const int32_t owner = city.owner();
	const Tile here = direct_at<map::tile_at>(c, depth, city.x(), city.y());
	const int32_t landmass = static_cast<int16_t>(virtual_at(c, depth, here.addr, Tile::get_landmass));
	const int32_t level = city.unknown_5c();
	const Player loser = player_of(c, owner);

	if (p.id() == 0) {
		if (!u) return true;
		const auto count_owners = [&] {
			return static_cast<int32_t>(method_at(c, depth, civ3_city_count_citizens_of_race, city.addr,
			                                      {u32(of_player<int32_t>(c, globals::players_race, owner))}));
		};
		const auto owner_gold = [&] {
			return plus(of_player<int32_t>(c, globals::players_gold_rest, owner),
			            of_player<int32_t>(c, globals::players_gold_key, owner));
		};
		bool production = false;
		if (static_cast<int32_t>(method_at(c, depth, civ3_city_size_level, city.addr)) <= town &&
		    static_cast<int32_t>(method_at(c, depth, civ3_city_bombard_defence, city.addr)) > 0) {
			// The walls go.
			const int32_t b = static_cast<int32_t>(method_at(c, depth, civ3_city_bombard_building, city.addr, {0}));
			if (b != -1 && owner == screen_player(c)) {
				text_param(c, depth, 0, leader_title(c, depth, loser));
				text_param(c, depth, 1, city.name().addr);
				text_param(c, depth, 2, tribe_name(c, u));
				text_param(c, depth, 3, building(c, b).name().addr);
				call_at(c, depth, civ3_play_city_sound, {raid_sound});
				popup_key(c, depth, popup, globals::str_barbarian_destroy_walls);
				show(c, depth, popup);
			}
		} else if (city.shields() > raid_shields || (count_owners() <= 1 && owner_gold() == 0)) {
			production = true;
		} else if (count_owners() > 1) {
			// A citizen.
			method_at(c, depth, civ3_city_remove_population, city.addr,
			          {1, u32(of_player<int32_t>(c, globals::players_race, owner)), 0});
			if (owner == screen_player(c)) {
				text_param(c, depth, 0, city.name().addr);
				text_param(c, depth, 1, tribe_name(c, u));
				popup_form_text(c, depth, popup, globals::str_barbarian_capture_city_population);
				call_at(c, depth, civ3_play_city_sound, {raid_sound});
				show(c, depth, popup);
			}
		} else {
			// The gold of a city of its owner's: at least 1 of what there is.
			int32_t taken = quotient(c, owner_gold(), of_player<int32_t>(c, globals::players_city_count, owner),
			                         "player_capture_city");
			if (taken == 0) taken = owner_gold() > 1 ? 1 : owner_gold();
			set_gold(c, depth, of_player<int32_t>(c, globals::players_gold_key, owner),
			         of_player<int32_t>(c, globals::players_gold_rest, owner), minus(owner_gold(), taken));
			if (owner == screen_player(c)) {
				text_param(c, depth, 0, city.name().addr);
				text_param(c, depth, 1, tribe_name(c, u));
				int_param(c, depth, 0, taken);
				popup_form_text(c, depth, popup, globals::str_barbarian_capture_city_gold);
				call_at(c, depth, civ3_play_city_sound, {raid_sound});
				show(c, depth, popup);
			}
		}
		if (production) {
			// The production: the shields, or what an order with none
			// costs.
			const auto cost = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_city_order_cost, city.addr)); };
			city.shields() = cost() > 0 ? 0 : cost();
			if (owner == screen_player(c)) {
				text_param(c, depth, 0, city.name().addr);
				text_param(c, depth, 1, tribe_name(c, u));
				method_at(c, depth, civ3_city_get_order, city.addr, {order_type, order_id});
				const int32_t type = Field<int32_t>(c.mem, order_type), id = Field<int32_t>(c.mem, order_id);
				if (type == order_improvement)
					text_param(c, depth, 2, building(c, id).name().addr);
				else if (type == order_unit)
					text_param(c, depth, 2, type_of(c, id).name().addr);
				popup_key(c, depth, popup, globals::str_barbarian_capture_city_production);
				call_at(c, depth, civ3_play_city_sound, {raid_sound});
				show(c, depth, popup);
			}
		}
		direct_at<units::despawn>(c, depth, u, 0, false, false, false, false, false, false);
		return true;
	}

	if (multiplayer(c, depth)) {
		const uint32_t listed = direct_at<id_list::object>(c, depth, the_city_list(c), city.id());
		if (listed) Field<uint8_t>(c.mem, globals::mp_city_flags + u32(City(c.mem, listed).id())) = 1;
		method_at(c, depth, civ3_mp_forget_city, globals::mp_object, {u32(city.id())});
	}

	if (converted) {
		// The city's people go over to the taker: a person is asked, unless
		// in a network game, where the answer is a pending message; the AI
		// asks its slot_14.
		wonders = wonders_param(c, depth, city);
		if (p.id() == screen_player(c)) {
			if (multiplayer(c, depth)) {
				const uint32_t pending = globals::mp_object + mp_pending;
				Field<uint32_t>(c.mem, pending) = wonders ? pending_wonder : pending_plain;
				Field<int32_t>(c.mem, pending + 0xc) = owner;
				Field<int32_t>(c.mem, pending + 8) = p.id();
				Field<int32_t>(c.mem, pending + 4) = city.id();
				Field<int32_t>(c.mem, pending + 0x10) = -1;
				return false;
			}
			text_param(c, depth, 0, leader_title(c, depth, p));
			text_param(c, depth, 1, city.name().addr);
			popup_form_text(c, depth, popup, wonders ? globals::str_we_convert_city_with_wonder : globals::str_we_convert_city);
			if (show(c, depth, popup) == 1) {
				relation(loser, p.id(), refused) += 1;
				return false;
			}
			return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);
		}
		if (!human(c, p.id()) && !static_cast<uint8_t>(virtual_at(c, depth, p.addr, Player::slot_14, {city.addr}))) {
			if (owner == screen_player(c)) {
				text_param(c, depth, 0, leader_title(c, depth, loser));
				text_param(c, depth, 1, city.name().addr);
				text_param(c, depth, 2, adjective(c, depth, p));
				text_param(c, depth, 3, noun(c, depth, p));
				popup_form_text(c, depth, popup, globals::str_they_refused_to_convert_city);
				show(c, depth, popup);
			}
			relation(loser, p.id(), refused) += 1;
			return false;
		}
		if (human(c, p.id()) && multiplayer(c, depth)) return false;
		if (owner == screen_player(c)) {
			text_param(c, depth, 0, leader_title(c, depth, loser));
			text_param(c, depth, 1, city.name().addr);
			text_param(c, depth, 2, noun(c, depth, p));
			popup_form_text(c, depth, popup,
			                wonders ? globals::str_they_convert_city_with_wonder : globals::str_they_convert_city);
			show(c, depth, popup);
		}
		return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);
	}
	if (!involuntary) return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);

	// Taken by force: the loser's counts of it, the score, and the gold.
	if (p.id() != 0 && of_player<int32_t>(c, globals::players_id, owner) != 0 && owner != p.id()) {
		relation(loser, p.id(), taken_13) += taken_weight;
		method_at(c, depth, civ3_player_set_relation, loser.addr,
		          {u32(p.id()), taken_14, u32(plus(relation(loser, p.id(), taken_14), taken_weight))});
	}
	const Game game = the_game(c);
	if (game.flags() & score_games) {
		p.unknown_11cc()[0] += times(game.unknown_340()[city_points], city.population().size());
		p.unknown_15b8()[3] += times(game.unknown_340()[city_points], city.population().size());
	}
	// All of the gold of a last city, else a share by its level, twice that
	// for a unit that plunders.
	int32_t taken;
	if (of_player<int32_t>(c, globals::players_city_count, owner) == 1) {
		taken = gold(loser);
	} else {
		taken = quotient(c, gold(loser), of_player<int32_t>(c, globals::players_city_count, owner), "player_capture_city");
		const int32_t at = size_level(c, city);
		if (at == town)
			taken /= 2;
		else if (at == city_level)
			taken = times(taken, 3) / 4;
		if (u && (type_of(c, u.type()).actions()[UnitType::special_actions] & plunders)) bonus = taken;
	}
	set_gold(c, depth, p, plus(plus(plus(p.gold_rest(), bonus), taken), p.gold_key()));
	set_gold(c, depth, loser, minus(gold(loser), taken));

	// A city of none of the taker's citizens and none of its culture: a lone
	// citizen of the loser's in a city of the first cultural level is
	// destroyed with it, else the city loses a citizen.
	if (method_at(c, depth, civ3_city_count_citizens_of_race, city.addr, {u32(p.race())}) == 0 &&
	    city.culture()[u32(p.id())] == 0) {
		if (city.population().size() == 1) {
			if (static_cast<int32_t>(method_at(c, depth, civ3_city_count_citizens_of_race, city.addr,
			                                   {u32(of_player<int32_t>(c, globals::players_race, owner))})) == 1 &&
			    level == 1) {
				if (p.id() == screen_player(c)) {
					text_param(c, depth, 0, leader_title(c, depth, p));
					text_param(c, depth, 1, city.name().addr);
					int_param(c, depth, 0, plus(bonus, taken));
					popup_text(c, depth, popup, globals::str_we_destroy_city_gold);
					show(c, depth, popup);
				} else if (owner == screen_player(c)) {
					text_param(c, depth, 0, leader_title(c, depth, loser));
					text_param(c, depth, 1, city.name().addr);
					text_param(c, depth, 2, noun(c, depth, p));
					int_param(c, depth, 0, taken);
					popup_text(c, depth, popup, globals::str_they_destroy_city_gold);
					show(c, depth, popup);
				}
				method_at(c, depth, civ3_city_raze, city.addr, {u32(p.id()), 0});
				count_loss(c, depth, loser, landmass, p.id(), city.addr);
				return false;
			}
		} else {
			if (p.id() != 0 && of_player<int32_t>(c, globals::players_id, owner) != 0 && owner != p.id()) {
				relation(loser, p.id(), taken_13) += 1;
				relation(loser, p.id(), taken_14) += 1;
			}
			method_at(c, depth, civ3_city_remove_population, city.addr, {1, none, 0});
		}
	}

	// Kept or razed: a person on the screen chooses, the AI by its slot_18.
	wonders = wonders_param(c, depth, city);
	if (p.id() == screen_player(c) && !multiplayer(c, depth)) {
		text_param(c, depth, 0, leader_title(c, depth, p));
		text_param(c, depth, 1, city.name().addr);
		int_param(c, depth, 0, plus(bonus, taken));
		popup_text(c, depth, popup, wonders ? globals::str_seize_city_with_wonder : globals::str_we_capture_city_gold);
		if (show(c, depth, popup) != 1) return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);
		direct_at<raze_captured_city>(c, depth, p, city);
		count_loss(c, depth, loser, landmass, p.id(), city.addr);
		return false;
	}
	if (!human(c, p.id()) && static_cast<uint8_t>(virtual_at(c, depth, p.addr, Player::slot_18, {city.addr}))) {
		if (owner == screen_player(c)) {
			text_param(c, depth, 0, leader_title(c, depth, loser));
			text_param(c, depth, 1, city.name().addr);
			text_param(c, depth, 2, noun(c, depth, p));
			int_param(c, depth, 0, taken);
			popup_text(c, depth, popup, wonders ? globals::str_city_razed_with_wonder : globals::str_they_raze_city_gold);
			show(c, depth, popup);
		}
		direct_at<raze_captured_city>(c, depth, p, city);
		count_loss(c, depth, loser, landmass, p.id(), city.addr);
		return false;
	}
	if (owner == screen_player(c)) {
		text_param(c, depth, 0, leader_title(c, depth, loser));
		text_param(c, depth, 1, city.name().addr);
		text_param(c, depth, 2, noun(c, depth, p));
		int_param(c, depth, 0, taken);
		popup_text(c, depth, popup, wonders ? globals::str_city_lost_with_wonder : globals::str_they_capture_city_gold);
		show(c, depth, popup);
	}
	return direct_at<do_capture_city>(c, depth, p, city, involuntary, converted);
}

// The copy of the city's CTPG is a local at -0x3c to -0xc, a sea's
// direction at -0x44 and neighbor_offset's offsets at -0x4c and -0x48.
bool do_capture_city(rc::Cpu& c, Player p, City city, bool involuntary, bool converted) {
	constexpr uint32_t depth = 0x4c;
	const uint32_t copy = c.esp - 0x3c, direction = c.esp - 0x44, dx = c.esp - 0x4c, dy = c.esp - 0x48;

	// The city's CTPG is kept through the change and put back after it.
	method_at(c, depth, civ3_city_ctpg_construct, copy);
	method_at(c, depth, civ3_dataio_assign, copy, {city.ctpg().addr});
	const CityCtpg saved{c.mem, copy};
	saved.unknown_1c() = city.ctpg().unknown_1c();
	saved.unknown_20() = city.ctpg().unknown_20();
	saved.year() = city.ctpg().year();
	saved.unknown_28() = city.ctpg().unknown_28();
	saved.unknown_2c() = city.ctpg().unknown_2c();
	const int32_t owner = city.owner();
	const int32_t level = city.unknown_5c();
	const Tile here = direct_at<map::tile_at>(c, depth, city.x(), city.y());
	const int32_t landmass = static_cast<int16_t>(virtual_at(c, depth, here.addr, Tile::get_landmass));
	const Player loser = player_of(c, owner);
	const auto has = [&](int32_t b) { return direct_at<cities::has_improvement>(c, depth, city, b, false); };
	const auto remove = [&](int32_t b) { direct_at<cities::add_or_remove_improvement>(c, depth, city, b, 0u, 0u); };
	const auto unprotected = [&](int32_t b) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_city_has_unprotected_improvement, city.addr, {u32(b)})) != 0;
	};

	// The capital: the spaceship lost, the loser's new capital, the palace
	// gone.
	if (city.id() == of_player<int32_t>(c, globals::players_capital, owner)) {
		direct_at<lose_spaceship>(c, depth, loser, p.id());
		loser.capital_taker() = p.id();
		loser.capital_loss_turns() = 1;
		direct_at<choose_capital>(c, depth, loser, city);
		for (int32_t b = 0; b < building_count(c); ++b)
			if (has(b) && (building(c, b).flags() & palace)) remove(b);
	}
	// The buildings of culture go, and by force without the taker's
	// citizens a building in 4 more; the small wonders.
	for (int32_t b = 0; b < building_count(c); ++b)
		if (unprotected(b) && building(c, b).culture() > 0) remove(b);
	if (involuntary && !converted &&
	    method_at(c, depth, civ3_city_count_citizens_of_race, city.addr, {u32(p.race())}) == 0) {
		for (int32_t b = 0; b < building_count(c); ++b) {
			if (!unprotected(b)) continue;
			if ((direct_at<random::draw>(c, depth, the_game(c).random(), sacked) & 0xffff) == 0) remove(b);
		}
	}
	for (int32_t b = 0; b < building_count(c); ++b)
		if (has(b) && (building(c, b).characteristics() & 0xff & small_wonder) == small_wonder) remove(b);

	// The players' cities by landmass that it was [guess: their targets].
	const Game game = the_game(c);
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = player(c, k);
		if (!(game.player_bits() & bit(q.id()))) continue;
		if (q.unknown_1608()[u32(landmass)] == city.id()) q.unknown_1608()[u32(landmass)] = -1;
		if (q.unknown_160c()[u32(landmass)] == city.id()) q.unknown_160c()[u32(landmass)] = -1;
	}
	// The units it was the city of wake.
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (u && u.ai_city() == city.id()) direct_at<units::wake>(c, depth, u);
	}
	direct_at<cities::set_production>(c, depth, city, 0, -1, 0u);

	// The counts of its buildings, cities and cities by landmass, and its
	// owner.
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!has(b)) continue;
		Field<int16_t> lost{c.mem, of_player<uint32_t>(c, globals::players_building_counts, owner) + 2 * u32(b)};
		if (lost > 0) lost -= 1;
		p.building_counts()[u32(b)] += 1;
	}
	of_player<int32_t>(c, globals::players_city_count, owner) -= 1;
	p.city_count() += 1;
	loser.cities_on_landmass()[u32(landmass)] -= 1;
	p.cities_on_landmass()[u32(landmass)] += 1;
	city.owner() = static_cast<uint8_t>(p.id());

	// Its tile's roads, with the railroad where the taker knows its tech.
	const int32_t x = city.x(), y = city.y();
	const Map map = the_map(c);
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
	if (method_at(c, depth, civ3_tile_road_bonus, direct_at<map::tile>(c, depth, map, index).addr)) {
		const auto jobs = Ptr<WorkerJob>(c.mem, globals::scenario_worker_jobs);
		const bool railroad = direct_at<has_tech>(c, depth, p, jobs[railroad_job].required_tech());
		virtual_at(c, depth, direct_at<map::tile>(c, depth, map, index).addr, Tile::set_flags,
		           {0, railroad ? road_and_railroad : road, u32(x), u32(y)});
	}

	// The loser's units there: by force they go; else they go home to its
	// capital, ships of a small sea to the sea near the city, and those left
	// go.
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || u.x() != city.x() || u.y() != city.y() || u.owner() != owner) continue;
		if (direct_at<units::containing_army>(c, depth, u)) continue;
		if (involuntary) {
			direct_at<units::despawn>(c, depth, u, p.id(), false, false, false, false, false, false);
			continue;
		}
		const City capital = find_city(the_city_list(c), of_player<int32_t>(c, globals::players_capital, owner));
		if (capital) {
			direct_at<units::set_state>(c, depth, u, no_orders);
			bool home = true;
			if (type_of(c, u.type()).unit_class() == sea) {
				const int32_t s = static_cast<int32_t>(method_at(c, depth, civ3_city_largest_adjacent_sea, capital.addr));
				const uint32_t continents = Field<uint32_t>(c.mem, globals::map_continents);
				if (s == -1 || static_cast<int32_t>(rc::rd32(c.mem, continents + u32(s) * 0x28 + 0x24)) <= small_sea) {
					home = false;
					method_at(c, depth, civ3_map_sea_direction, globals::map,
					          {u32(int32_t{city.x()}), u32(int32_t{city.y()}), u32(owner), direction, 0});
					const int32_t dir = Field<int32_t>(c.mem, direction);
					if (dir) {
						direct_at<map::neighbor_offset>(c, depth, dir, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
						const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx)));
						const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(city.y(), Field<int32_t>(c.mem, dy)));
						if (nx >= 0 && nx < map.width() && ny >= 0 && ny < map.height())
							direct_at<units::move>(c, depth, u, nx, ny);
					}
				}
			}
			if (home) direct_at<units::move>(c, depth, u, capital.x(), capital.y());
		}
		if (u.x() == city.x() && u.y() == city.y())
			direct_at<units::despawn>(c, depth, u, owner, false, false, false, false, false, false);
	}
	if (multiplayer(c, depth)) method_at(c, depth, civ3_mp_send_city, globals::mp_object, {u32(city.id()), 0});

	// The taker's first city is its capital, with the palace.
	if (p.city_count() == 1) {
		method_at(c, depth, civ3_player_set_capital, p.addr, {city.addr});
		for (int32_t b = 0; b < building_count(c); ++b) {
			if (!(building(c, b).flags() & palace)) continue;
			direct_at<cities::add_or_remove_improvement>(c, depth, city, b, 1u, 0u);
			break;
		}
	}
	method_at(c, depth, civ3_player_recompute_auto_improvements, p.addr);
	method_at(c, depth, civ3_player_recompute_auto_improvements, loser.addr);

	// Its fields anew: no food, no shields toward its new order, its grace,
	// the unhappiness of the draft and of rushing halved by force but
	// between people, its status bits, propaganda and CTPG.
	city.food() = 0;
	const auto cost = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_city_order_cost, city.addr)); };
	city.shields() = cost() > 0 ? 0 : cost();
	direct_at<cities::set_flip_grace>(c, depth, city, involuntary && !converted ? grace_taken : grace_other);
	if (involuntary && (!human(c, p.id()) || !human(c, of_player<int32_t>(c, globals::players_id, owner)))) {
		city.draft_unhappy_turns() = city.draft_unhappy_turns() / 2;
		city.rush_unhappy_turns() = city.rush_unhappy_turns() / 2;
	}
	city.status() &= ~status_cleared;
	city.propaganda_unhappy() = 0;
	for (uint32_t k = 4; k < 0x28; k += 4) rc::wr32(c.mem, city.ctpg().addr + k, rc::rd32(c.mem, copy + k));
	city.ctpg().unknown_28() = saved.unknown_28();
	city.ctpg().unknown_2c() = saved.unknown_2c();
	direct_at<cities::release_animation>(c, depth, city, false);

	// Its governor, a network game's person's left to the network.
	if (multiplayer(c, depth) && human(c, of_player<int32_t>(c, globals::players_id, city.owner()))) {
		if (int32_t{city.owner()} == screen_player(c))
			method_at(c, depth, civ3_mp_send_city_owner, globals::mp_object, {u32(city.id()), u32(screen_player(c))});
	} else {
		direct_at<cities::set_default_governor>(c, depth, city);
	}
	// Its culture: the loser's, with the GAME section's rule, else its own
	// income anew.
	if (Field<uint8_t>(c.mem, globals::game_setup_retain_culture)) {
		const int32_t kept = city.culture()[u32(owner)];
		city.culture()[u32(int32_t{city.owner()})] = kept > 0 ? kept : 0;
	} else {
		direct_at<cities::recompute_culture_income>(c, depth, city);
	}
	method_at(c, depth, civ3_city_recompute_cultural_level, city.addr, {1, 0, 0});
	const auto governments = Ptr<Government>(c.mem, globals::scenario_governments);
	if (governments[u32(p.government())].force_resettlement()) call_at(c, depth, civ3_city_force_resettlement, {city.addr});
	direct_at<cities::capture_citizens>(c, depth, city, p.id(), owner, involuntary, converted);
	direct_at<cities::recompute_yields_and_happiness>(c, depth, city);
	method_at(c, depth, civ3_player_recompute_maintenance, p.addr);
	method_at(c, depth, civ3_player_recompute_maintenance, loser.addr);
	virtual_at(c, depth, city.addr, City::method_38, {0});
	virtual_at(c, depth, city.addr, City::method_58, {0});
	method_at(c, depth, civ3_replay_add, globals::replay,
	          {replay_taken, u32(p.id()), u32(int32_t{city.x()}), u32(int32_t{city.y()}), city.name().addr, 0});

	// A defender for a converted city, or one that changed hands between
	// AIs; the taker on the screen sees a city taken by force.
	if (converted || (!involuntary && !human(c, p.id()) && !human(c, of_player<int32_t>(c, globals::players_id, owner)))) {
		const uint32_t type = virtual_at(c, depth, city.addr, City::method_20, {0, 1});
		method_at(c, depth, civ3_player_spawn_unit, p.addr,
		          {type, u32(int32_t{city.x()}), u32(int32_t{city.y()}), none, none, 0, 0, none});
	}
	if (involuntary && p.id() == screen_player(c) && !multiplayer(c, depth))
		method_at(c, depth, civ3_city_zoom_to, city.addr, {0});

	// The map around it refreshed: the original looks for a tile of the area
	// that the screen player sees, but its index is the flag, which is not 0
	// past the last tile, so the refresh always comes.
	for (int32_t k = 0; k < area_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const int32_t nx = plus(city.x(), Field<int32_t>(c.mem, dx));
		const int32_t ny = plus(city.y(), Field<int32_t>(c.mem, dy));
		const int32_t wx = !(map.wrap_flags() & Map::wraps_x) ? nx : nx < 0 ? plus(nx, map.width()) : nx >= map.width() ? minus(nx, map.width()) : nx;
		const int32_t wy = !(map.wrap_flags() & Map::wraps_y) ? ny : ny < 0 ? plus(ny, map.height()) : ny >= map.height() ? minus(ny, map.height()) : ny;
		if (wx < 0 || wx >= map.width() || wy < 0 || wy >= map.height()) continue;
		const int32_t at = static_cast<int32_t>((u32(map.width() >> 1) * u32(wy) + ((u32(wx) & 0xffff) >> 1)) & 0xffff);
		const int32_t viewer = of_player<int32_t>(c, globals::players_id, screen_player(c));
		if (direct_at<map::tile>(c, depth, map, at).explored() & bit(viewer)) break;
	}
	method_at(c, depth, civ3_map_view_refresh, globals::map_view, {u32(int32_t{city.x()}), u32(int32_t{city.y()}), u32(level)});
	Field<uint8_t>(c.mem, globals::map_redraw) = 1;

	count_loss(c, depth, loser, landmass, p.id(), 0);
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = player(c, k);
		if (game.player_bits() & bit(q.id())) method_at(c, depth, civ3_player_recompute_landmasses, q.addr, {1});
	}
	method_at(c, depth, civ3_dataio_destruct, copy);
	return false;
}

void raze_captured_city(rc::Cpu& c, Player p, City city) {
	constexpr uint32_t depth = 0;
	const int32_t owner = city.owner();
	Field<int32_t>(c.mem, globals::players_relations_16 + u32(owner) * player_size + u32(p.id()) * 0x4c) += 1;
	for (int32_t n = city.population().size() / 2; n > 0; --n) {
		method_at(c, depth, civ3_player_spawn_unit, p.addr,
		          {Field<uint32_t>(c.mem, globals::scenario_captured_unit), u32(int32_t{city.x()}), u32(int32_t{city.y()}),
		           none, none, 0, 0, u32(of_player<int32_t>(c, globals::players_race, city.owner()))});
	}
	method_at(c, depth, civ3_city_raze, city.addr, {u32(p.id()), 0});
}

// neighbor_offset's offsets are at -8 and -4.
void choose_capital(rc::Cpu& c, Player p, City lost) {
	constexpr uint32_t depth = 8;
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	City best{c.mem, 0};
	int32_t most = 0;
	const IdList cities = the_city_list(c);
	const Map map = the_map(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || city == lost || int32_t{city.owner()} != p.id()) continue;
		const int32_t race = p.race();
		int32_t score = city.population().size();
		score = plus(score, direct_at<map::count_units_at>(c, depth, city.x(), city.y(), capital_units, -1, 0, -1));
		score = plus(score, times(static_cast<int32_t>(method_at(c, depth, civ3_city_count_citizens_of_race, city.addr,
		                                                         {u32(race)})), 2));
		for (int32_t k = 1; k < capital_tiles; ++k) {
			direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
			int32_t x = plus(city.x(), Field<int32_t>(c.mem, dx));
			if (map.wrap_flags() & Map::wraps_x) x = x < 0 ? plus(x, map.width()) : x >= map.width() ? minus(x, map.width()) : x;
			int32_t y = plus(city.y(), Field<int32_t>(c.mem, dy));
			if (map.wrap_flags() & Map::wraps_y) y = y < 0 ? plus(y, map.height()) : y >= map.height() ? minus(y, map.height()) : y;
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const City near = direct_at<map::city_at>(c, depth, x, y);
			if (!near || near == lost || int32_t{near.owner()} != p.id()) continue;
			score = plus(score, plus(size_level(c, near), 1));
		}
		if (score > most) {
			most = score;
			best = city;
		}
	}
	if (!best) {
		method_at(c, depth, civ3_player_set_capital, p.addr, {0});
		return;
	}
	method_at(c, depth, civ3_player_set_capital, p.addr, {best.addr});
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!(building(c, b).flags() & palace)) continue;
		direct_at<cities::add_or_remove_improvement>(c, depth, best, b, 1u, 0u);
		return;
	}
}

void lose_spaceship(rc::Cpu& c, Player p, int32_t taker) {
	constexpr uint32_t depth = 0;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	bool lost = false;
	for (int32_t k = 0; k < Field<int32_t>(c.mem, globals::scenario_spaceship_part_count); ++k) {
		if (p.spaceship_parts()[u32(k)] <= 0) continue;
		p.spaceship_parts()[u32(k)] = 0;
		lost = true;
	}
	if (!lost) return;
	if (p.id() == screen_player(c)) {
		text_param(c, depth, 0, noun(c, depth, player_of(c, taker)));
		popup_text(c, depth, popup, globals::str_lostspaceship);
	} else if (taker == screen_player(c)) {
		text_param(c, depth, 0, adjective(c, depth, p));
		popup_text(c, depth, popup, globals::str_destroyedspaceship);
	} else {
		return;
	}
	show(c, depth, popup);
}

} // namespace civ3::players

namespace civ3::cities {

void capture_citizens(rc::Cpu& c, City city, int32_t taker, int32_t loser, bool involuntary, bool converted) {
	constexpr uint32_t depth = 0;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	int32_t resisting = 0;
	const IdList zs = city.citizens();
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z{c.mem, zs.object(i)};
		if (!z) continue;
		direct_at<citizens::set_owner>(c, depth, z, taker);
		if (involuntary) {
			if (!converted && static_cast<uint8_t>(method_at(c, depth, civ3_citizen_update_resistance, z.addr, {1})))
				++resisting;
		} else if (z.race() == of_player<int32_t>(c, globals::players_race, loser)) {
			z.race() = z.owner_race();
			z.race_turn() = the_game(c).turn();
			z.owner_race() = -1;
			z.owner_turn() = -1;
		}
	}
	if (screen_player(c) != int32_t{city.owner()} || resisting <= 0) return;
	int_param(c, depth, 0, resisting);
	const int32_t owner = city.owner();
	const int32_t government = of_player<int32_t>(c, globals::players_government, owner);
	const uint32_t gender = method_at(c, depth, civ3_player_leader_gender, player_of(c, owner).addr);
	text_param(c, depth, 0, method_at(c, depth, civ3_government_leader_title, globals::leader_titles, {u32(government), gender}));
	text_param(c, depth, 1, city.name().addr);
	popup_text(c, depth, popup, globals::str_resisters);
	show(c, depth, popup);
}

void release_animation(rc::Cpu& c, City city, bool force) {
	const int32_t kind = city.animation_id();
	if (!kind) return;
	if (!force && kind == kept_animation && city.ctpg().unknown_28()) return;
	method_at(c, 0, civ3_unit_animation_release, globals::map_directions, {city.animation().addr});
	city.animation_id() = 0;
}

} // namespace civ3::cities

namespace civ3::citizens {

void set_owner(rc::Cpu& c, Citizen z, int32_t player) {
	const int32_t race = of_player<int32_t>(c, globals::players_race, player);
	if (race != z.race()) {
		z.owner_race() = race;
		z.owner_turn() = the_game(c).turn();
		return;
	}
	direct<set_resisting>(c, z, false);
	z.owner_race() = -1;
	z.owner_turn() = -1;
}

// The flag is compared and stored as the byte it is.
void set_resisting(rc::Cpu& c, Citizen z, bool resisting) {
	constexpr uint32_t depth = 0;
	if (z.status() == static_cast<uint8_t>(resisting)) return;
	const City city = find_city(the_city_list(c), z.city_id());
	if (!city) return;
	z.status() = static_cast<uint8_t>(resisting);
	virtual_at(c, depth, city.addr, City::method_38, {0});
	const int32_t worker = the_scenario(c).default_citizen();
	if (z.status()) {
		if (z.worker_type() != worker)
			method_at(c, depth, civ3_city_reset_specialists, city.addr, {1, u32(z.index())});
		else
			method_at(c, depth, civ3_city_stop_working_tile, city.addr, {u32(z.unknown_21()[0].get())});
		virtual_at(c, depth, city.addr, City::method_38, {0});
		z.mood() = Citizen::resisting;
		return;
	}
	z.mood() = z.worker_type() == worker ? Citizen::content : Citizen::specialist;
	if (int32_t{city.owner()} != screen_player(c)) return;
	if (method_at(c, depth, civ3_city_resisting_citizens, city.addr, {none})) return;
	text_param(c, depth, 0, city.name().addr);
	method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
	          {u32(int32_t{city.x()}), u32(int32_t{city.y()}), globals::str_resistanceends, 1});
}

} // namespace civ3::citizens

CIV3_ADAPTER(player_capture_city, civ3::players::capture_city);
CIV3_ADAPTER(player_do_capture_city, civ3::players::do_capture_city);
CIV3_ADAPTER(player_raze_captured_city, civ3::players::raze_captured_city);
CIV3_ADAPTER(player_choose_capital, civ3::players::choose_capital);
CIV3_ADAPTER(player_lose_spaceship, civ3::players::lose_spaceship);
CIV3_ADAPTER(city_capture_citizens, civ3::cities::capture_citizens);
CIV3_ADAPTER(city_release_animation, civ3::cities::release_animation);
CIV3_ADAPTER(citizen_set_owner, civ3::citizens::set_owner);
CIV3_ADAPTER(citizen_set_resisting, civ3::citizens::set_resisting);
