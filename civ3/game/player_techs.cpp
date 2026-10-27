// What a new tech does for a player (civ3/include/civ3/game/player.h,
// docs/re/players.md, "New techs and eras"): the tech given and what
// follows from it, the cities' works and builds it changes, a new era with
// its free techs, the barbarians' uprising at an era's second player, and
// the person's offer of a new government. The code is the same in both
// releases but for the compilers' arrangement of blocks and registers, and
// three frames that GOG's keeps smaller.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. Its calls are at the depths of the
// original's, below the locals whose addresses it passes.

#include <bit>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(get_popup_form);
CIV3_RECOMPILED(popup_13a8_construct);
CIV3_RECOMPILED(popup_13a8_destruct);
CIV3_RECOMPILED(government_leader_title);
CIV3_RECOMPILED(player_leader_gender);
CIV3_RECOMPILED(scenario_era_name);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(text_param_link);
CIV3_RECOMPILED(civilopedia_link);
CIV3_RECOMPILED(civilopedia_open);
CIV3_RECOMPILED(popup_set_text_key);
CIV3_RECOMPILED(tech_picture);
CIV3_RECOMPILED(popup_picture_set);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(player_recompute_auto_improvements);
CIV3_RECOMPILED(trade_net_recompute_city_connections);
CIV3_RECOMPILED(trade_net_recompute_player_connections);
CIV3_RECOMPILED(trade_net_recompute_resources);
CIV3_RECOMPILED(player_spawn_unit);
CIV3_RECOMPILED(main_screen_map_message);
CIV3_RECOMPILED(replay_add);
CIV3_RECOMPILED(mp_unlock_technology);
CIV3_RECOMPILED(mp_send_research);
CIV3_RECOMPILED(message_log_add_summary);
CIV3_RECOMPILED(player_contact_count);
CIV3_RECOMPILED(diplomacy_screen_open);
CIV3_RECOMPILED(map_reveal);
CIV3_RECOMPILED(city_upgrade_type);
CIV3_RECOMPILED(city_set_production);
CIV3_RECOMPILED(player_tech_reachable);
CIV3_RECOMPILED(palace_earn_upgrade);
CIV3_RECOMPILED(initialize_map_music);
CIV3_RECOMPILED(advisor_close);
CIV3_RECOMPILED(play_sound_effect);
CIV3_RECOMPILED(era_splash_show);
CIV3_RECOMPILED(unit_refresh_art);
CIV3_RECOMPILED(player_place_barbarian_camp);
CIV3_RECOMPILED(map_sea_direction);
CIV3_RECOMPILED(player_city_for_message);
CIV3_RECOMPILED(player_start_revolution);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// TECH flags: the contact's offer of the diplomats' screen (WRITING), two
// that change the trade network's connections [guess: roads and harbours],
// a free tech to the first to learn it, and the map revealed.
constexpr uint32_t tech_writing = 1, tech_connections = 0x2000 | 0x4000, tech_free = 0x200000, tech_reveal_map = 0x400000;
// Game::flags of a score kept (the wonders' and techs' points) and of
// scientific leaders.
constexpr uint32_t score_rules = 0x26000, science_leaders = 0x40000;
// The game's victory conditions' points of an advance (Game::unknown_340).
constexpr uint32_t advance_points = 7;
// A scientific leader's chance in 100, more for a scientific civilization
// (trait 3), and the replay's event of one.
constexpr int32_t leader_chance = 3, scientific_leader_chance = 5;
constexpr uint32_t trait_scientific = 3, replay_leader = 0xd;
// The civilopedia's kinds of a tech's and a government's links.
constexpr uint32_t link_tech = 6, link_government = 4;
// The popup's flag in a network game, its picture's fields and the vtable
// slot through which it sets its text.
constexpr uint32_t popup_network = 0x4000, popup_picture_flag = 0x1590, popup_picture = 0x13d8, popup_image = 0x1508,
                   popup_text_slot = 0x170;
// The network's pending message (the mp object's 0x2064 on): its kind of
// the diplomats' offer and of a new government.
constexpr uint32_t mp_pending = 0x2064, pending_writing = 1, pending_government = 0x40;
// The worker job whose tech, once known, has the cities' tiles' flags
// set [guess: which], by its offset in the TFRM records.
constexpr uint32_t job_tech_at = 0x218;
// A city's tile's flags so set, a city's order of a unit, and the sound of
// a new era.
constexpr uint32_t tile_flags_kind = 0, tile_flags_mask = 3;
constexpr int32_t order_unit = 2;
constexpr uint32_t sound_new_era = 0x36;
// The palace's upgrade of each era, and the eras.
constexpr uint32_t era_palace[4] = {1, 2, 4, 8};
constexpr int32_t last_era = 3;
// A sea's size above which it is no lake.
constexpr int32_t lake_tiles = 20;
// TECH flags of a tech that an era's end does not need, and the main
// screen's player.
constexpr uint32_t tech_optional = 0x20000, main_screen_player = 0x4dbc;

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
// A coordinate wrapped onto a map that wraps that way.
int32_t wrap(bool wraps, int32_t size, int32_t v) {
	if (!wraps) return v;
	if (v < 0) return plus(size, v);
	return v >= size ? v - size : v;
}

int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool popups_off(const Cpu& c) { return Field<uint8_t>(c.mem, civ3::globals::popups_off) != 0; }
template <class T> Field<T> nth(const Cpu& c, uint32_t first, int32_t q) { return {c.mem, first + u32(q) * player_size}; }
uint32_t player_at(int32_t q) { return civ3::globals::players + u32(q) * player_size; }

int32_t tech_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_tech_count); }
civ3::biq::Tech tech(const Cpu& c, int32_t t) { return civ3::Ptr<civ3::biq::Tech>(c.mem, civ3::globals::scenario_techs)[u32(t)]; }
uint32_t tech_mask(const Cpu& c, int32_t t) { return static_cast<uint32_t>(civ3::the_game(c).per_tech_1()[u32(t)].get()); }
civ3::biq::Civilization civ_of(const Cpu& c, int32_t race) {
	return civ3::Ptr<civ3::biq::Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(race)];
}
civ3::biq::Government government(const Cpu& c, int32_t g) {
	return civ3::Ptr<civ3::biq::Government>(c.mem, civ3::globals::scenario_governments)[u32(g)];
}
civ3::biq::Rules rules(const Cpu& c) { return civ3::the_scenario(c).rules(); }
City city_at(const Cpu& c, int32_t i) { return civ3::find_city(civ3::the_city_list(c), i); }
bool owns(const Player& p, const City& city) { return city && int32_t{city.owner()} == p.id(); }

bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
void text_param(Cpu& c, uint32_t depth, uint32_t i, uint32_t text) {
	civ3::call_at(c, depth, civ3_text_param_string, {i, text, none, none});
}
void summary(Cpu& c, uint32_t depth, uint32_t key) {
	civ3::method_at(c, depth, civ3_message_log_add_summary, civ3::globals::message_log, {key, 0});
}
// The popup's picture: of the tech, or the government's of a tech, kept in
// the popup unless it has one of its own.
void show_picture(Cpu& c, uint32_t depth, uint32_t popup, uint32_t picture, int32_t t) {
	Field<uint32_t>(c.mem, popup + popup_picture) = Field<uint32_t>(c.mem, popup + popup_picture_flag) == 0 ? picture : 0;
	civ3::method_at(c, depth, civ3_popup_picture_set, popup + popup_image, {picture, 0, u32(t)});
}
// A unit's name: its own, else its type's.
uint32_t unit_name(const Cpu& c, const Unit& u) {
	return rc::rd8(c.mem, u.name().addr)
	           ? u.name().addr
	           : civ3::Ptr<civ3::biq::UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(u.type())].name().addr;
}

// The tile at a place of the map, as the original inlines tile_at's index.
Tile tile_at(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, index);
}

// A tech to a player, by the network in a network game but for `local`.
void give(Cpu& c, uint32_t depth, const Player& p, int32_t t, uint32_t researched, uint32_t silent, uint32_t era_check, bool local) {
	if (multiplayer(c, depth) && !local)
		civ3::method_at(c, depth, civ3_mp_unlock_technology, civ3::globals::mp_object,
		                {u32(p.id()), u32(t), researched, silent, era_check});
	else
		civ3::direct_at<civ3::players::unlock_technology>(c, depth, p, t, researched, silent, era_check);
}

// The C runtime's strcat onto the game's temporary string, which the
// original inlines.
void append(Cpu& c, uint32_t from) {
	uint32_t end = civ3::globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	uint8_t b;
	do {
		b = rc::rd8(c.mem, from++);
		rc::wr8(c.mem, end++, b);
	} while (b);
}

} // namespace

namespace civ3::players {

// The future tech (the tech count) counts one more and leaves the research
// at none; another tech it lacks goes into the game's mask of who knows it.
// What the person learns other than by research and not silently it is
// told of (TECH_FREE). Then its cities and trade, the score, a scientific
// leader to the first to learn it, the eras, the next research, the
// governments it allows, the wonders it makes obsolete, its contacts'
// diplomats, the revealed map, the achievement, and the free tech of
// Philosophy's kind. The popup's picture is a local below the entry esp.
void unlock_technology(rc::Cpu& c, Player p, int32_t t, uint32_t researched_arg, uint32_t silent_arg, uint32_t era_check) {
	const bool researched = static_cast<uint8_t>(researched_arg) != 0, silent = static_cast<uint8_t>(silent_arg) != 0;
	constexpr uint32_t depth = 0x50, inner = 0x54, picture_at = 0x38;
	const uint32_t picture = c.esp - picture_at;
	method_at(c, depth, civ3_popup_13a8_construct, picture);
	bool free_tech = false;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const auto finish = [&] {
		Field<uint32_t>(c.mem, picture) = globals::popup_13a8_vtable;
		method_at(c, depth, civ3_popup_13a8_destruct, picture);
	};
	if (t < 0) return finish();
	if (t == tech_count(c)) {
		p.research_bulbs() = 0;
		p.research_turns() = 0;
		p.unknown_104() = p.unknown_104() + 1;
		return finish();
	}
	if (t == -1 || (tech_mask(c, t) & bit(p.id()))) return finish();
	the_game(c).per_tech_1()[u32(t)] = static_cast<int32_t>(tech_mask(c, t) | bit(p.id()));
	p.unknown_1a0() = p.unknown_1a0() + 1;
	const bool screen = p.id() == screen_player(c);
	if (screen && !researched && !silent) {
		const int32_t gender = rc::rd8(c.mem, p.custom_leader_name().addr) ? p.custom_gender().get()
		                                                                     : int32_t{civ_of(c, p.race()).leader_gender()};
		text_param(c, inner, 0, method_at(c, inner, civ3_government_leader_title, globals::leader_titles,
		                                  {u32(p.government()), u32(gender)}));
		text_param(c, inner, 1, method_at(c, inner, civ3_scenario_era_name, globals::scenario, {u32(p.era())}));
		const uint32_t link = method_at(c, inner, civ3_civilopedia_link, globals::civilopedia, {u32(t), link_tech});
		call_at(c, inner, civ3_text_param_link, {0, tech(c, t).name().addr, link});
		const uint32_t flag = multiplayer(c, inner) ? popup_network : 0;
		method_at(c, inner, civ3_popup_set_text_key, popup, {globals::script_path, globals::str_tech_free, none, 0, flag});
		method_at(c, inner, civ3_tech_picture, globals::tech_pictures, {u32(t), picture});
		show_picture(c, inner, popup, picture, t);
		method_at(c, inner, civ3_popup_show, popup, {0, 0});
	}
	direct_at<after_new_tech>(c, inner, p);
	method_at(c, inner, civ3_player_recompute_auto_improvements, p.addr);
	const Game game = the_game(c);
	if (game.turn() > 0 && (game.flags() & score_rules)) {
		const int32_t points = game.unknown_340()[advance_points];
		p.unknown_11cc()[0] = plus(times(tech(c, t).cost(), points), p.unknown_11cc()[0]);
		p.unknown_15b8()[2] = plus(times(tech(c, t).cost(), points), p.unknown_15b8()[2]);
	}
	if (tech(c, t).flags() & tech_connections)
		method_at(c, inner, civ3_trade_net_recompute_city_connections, globals::trade_net, {0});
	for (int32_t g = 0; g < Field<int32_t>(c.mem, globals::scenario_good_count); ++g) {
		if (Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(g)].required_tech() != t) continue;
		method_at(c, inner, civ3_trade_net_recompute_player_connections, globals::trade_net, {u32(p.id()), 1, 0, none});
		method_at(c, inner, civ3_trade_net_recompute_resources, globals::trade_net, {silent_arg});
		for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
			const City city{c, direct_at<id_list::object>(c, inner, the_city_list(c), i)};
			if (city && int32_t{city.owner()} == p.id()) direct_at<cities::recompute_yields_and_happiness>(c, inner, city);
		}
		break;
	}
	// The first to learn it.
	bool first = true;
	for (int32_t q = 1; q < int32_t{Player::count} && first; ++q) {
		const int32_t id = nth<int32_t>(c, globals::players_id, q);
		if (id != p.id() && t != tech_count(c) && (tech_mask(c, t) & bit(id))) first = false;
	}
	if (first) {
		free_tech = (tech(c, t).flags() & tech_free) != 0;
		if (researched && game.turn() > 0 && (game.flags() & science_leaders)) {
			const int32_t type = rules(c).battle_created_unit();
			const int32_t chance = static_cast<uint8_t>(call_virtual(c, civ_of(c, p.race()).addr,
			                                                         biq::Civilization::has_trait, {trait_scientific}))
			                           ? scientific_leader_chance
			                           : leader_chance;
			const City capital = find_city(the_city_list(c), p.capital());
			if ((direct_at<random::draw>(c, inner, game.random(), 100) & 0xFFFF) < chance && capital) {
				const Unit u{c.mem, method_at(c, inner, civ3_player_spawn_unit, p.addr,
				                              {u32(type), u32(int32_t{capital.x()}), u32(int32_t{capital.y()}), none, none, 1, 2, none})};
				if (u) {
					if (screen_player(c) == p.id()) {
						text_param(c, inner, 0, unit_name(c, u));
						method_at(c, inner, civ3_main_screen_map_message, globals::main_screen,
						          {u32(u.x()), u32(u.y()), globals::str_newscileader, 0});
					}
					method_at(c, inner, civ3_replay_add, globals::replay,
					          {replay_leader, u32(u.owner()), u32(u.x()), u32(u.y()), unit_name(c, u), 0});
				}
			}
		}
	}
	if (static_cast<uint8_t>(era_check))
		while (direct_at<advance_era>(c, inner, p)) direct_at<enter_new_era>(c, inner, p, silent_arg, 0);
	if (p.research() == t) {
		const int32_t next = direct_at<choose_research>(c, inner, p, researched_arg);
		if (next != p.research()) {
			p.research() = next;
			p.research_bulbs() = 0;
			p.research_turns() = 0;
		}
		if (multiplayer(c, inner) && p.id() == screen_player(c))
			method_at(c, inner, civ3_mp_send_research, globals::mp_object, {u32(p.research())});
	}
	// What the screen's player hears of, outside a popup-less game.
	const auto told = [&] { return p.id() == screen_player(c) && !popups_off(c) && (researched || !silent); };
	if (game.human_players() & bit(p.id())) {
		if (told() && !multiplayer(c, inner))
			direct_at<main_screen::new_government_available>(c, inner, gaddr<void>(globals::main_screen), t);
	} else {
		for (int32_t g = 0; g < the_scenario(c).government_count(); ++g) {
			if (government(c, g).required_tech() == t) {
				virtual_at(c, inner, p.addr, Player::update_government);
				break;
			}
		}
	}
	if (told()) {
		const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
		for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b) {
			const biq::Building bldg = buildings[u32(b)];
			if (!(bldg.characteristics() & biq::Building::wonder) || bldg.obsolete_by() != t) continue;
			const City city = find_city(the_city_list(c), direct_at<game::wonder_city>(c, inner, game, b));
			if (!city || int32_t{city.owner()} != p.id()) continue;
			text_param(c, inner, 0, tech(c, t).name().addr);
			text_param(c, inner, 1, Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)].name().addr);
			summary(c, inner, globals::str_summary_wonder_obsolete);
		}
		if ((tech(c, t).flags() & tech_writing) &&
		    static_cast<int32_t>(method_at(c, inner, civ3_player_contact_count, player_at(screen_player(c)))) > 0) {
			if (multiplayer(c, inner)) {
				const uint32_t pending = globals::mp_object + mp_pending;
				rc::wr32(c.mem, pending, pending_writing);
				for (uint32_t k = 1; k < 5; ++k) rc::wr32(c.mem, pending + 4 * k, none);
			} else {
				virtual_at(c, inner, popup, popup_text_slot, {globals::script_path, globals::str_writing, none, 0, 0, 0});
				if (static_cast<int32_t>(method_at(c, inner, civ3_popup_show, popup, {0, 0})) == 0)
					method_at(c, inner, civ3_diplomacy_screen_open, globals::diplomacy_screen, {none});
			}
		}
	}
	if (tech(c, t).flags() & tech_reveal_map) {
		method_at(c, inner, civ3_map_reveal, globals::map, {1});
		if (told()) {
			text_param(c, inner, 0, tech(c, t).name().addr);
			summary(c, inner, globals::str_summary_reveal_map);
		}
	}
	if (!multiplayer(c, inner) && !multiplayer(c, inner) && Field<uint8_t>(c.mem, globals::achievements_on) && told()) {
		rc::wr8(c.mem, globals::temp_str, 0);
		append(c, globals::str_achieved);
		append(c, tech(c, t).civilopedia().addr);
		method_at(c, inner, civ3_message_log_add_summary, globals::message_log, {globals::temp_str, 0});
	}
	if (free_tech) {
		int32_t next = p.research();
		if (next == -1) next = static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::choose_research, {1}));
		if (next != -1) give(c, depth, p, next, 1, 1, 1, false);
	}
	finish();
}

// Where it knows the tech of the fifth worker job [guess: which], each of
// its cities' tiles has flags set; and each city building a unit builds
// the type it upgrades to, if any.
void after_new_tech(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = off(0x20, 0x18);
	const int32_t job_tech = static_cast<int32_t>(rc::rd32(c.mem, Field<uint32_t>(c.mem, globals::scenario_worker_jobs) + job_tech_at));
	const bool knows = job_tech == -1 ? true : job_tech == tech_count(c) ? false : (tech_mask(c, job_tech) & bit(p.id())) != 0;
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
		const City city = city_at(c, i);
		if (!owns(p, city)) continue;
		if (knows) {
			const int32_t x = city.x(), y = city.y();
			virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::set_flags, {tile_flags_kind, tile_flags_mask, u32(x), u32(y)});
		}
		if (city.order().type() != order_unit) continue;
		const int32_t upgrade = static_cast<int32_t>(method_at(c, depth, civ3_city_upgrade_type, city.addr, {u32(city.order().id())}));
		if (upgrade != -1) method_at(c, depth, civ3_city_set_production, city.addr, {u32(order_unit), u32(upgrade), 0});
	}
}

// Whether it enters the next era: none of the techs of its era or before
// that the era needs (not TECH flag 0x20000) is left that it lacks and
// could reach (player_tech_reachable of each prerequisite). The first in
// the game to enter it earns its palace's upgrade of the era; the era is
// counted up to the last.
bool advance_era(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = off(0x14, 0x10);
	call_at(c, depth, civ3_get_popup_form);
	bool done = true;
	for (int32_t t = 0; t < tech_count(c) && done; ++t) {
		const biq::Tech record = tech(c, t);
		const int32_t era = record.era();
		if (era == -1 || era > p.era() || (record.flags() & tech_optional) || t == -1 ||
		    (t != tech_count(c) && (tech_mask(c, t) & bit(p.id()))))
			continue;
		if (direct_at<has_tech>(c, depth, p, t)) {
			done = false;
			continue;
		}
		if (tech(c, t).era() == -1 && !direct_at<has_tech>(c, depth, p, t)) continue;
		bool reachable = true;
		for (uint32_t k = 0; k < 4 && reachable; ++k)
			reachable = static_cast<uint8_t>(method_at(c, depth, civ3_player_tech_reachable, p.addr,
			                                           {u32(tech(c, t).prerequisites()[k])})) != 0;
		if (reachable) done = false;
	}
	if (!done) return false;
	bool ahead = true;
	for (int32_t q = 0; q < int32_t{Player::count}; ++q)
		if ((the_game(c).player_bits() & bit(nth<int32_t>(c, globals::players_id, q))) &&
		    nth<int32_t>(c, globals::players_era, q) > p.era())
			ahead = false;
	if (ahead && u32(p.era()) <= u32(last_era))
		method_at(c, depth, civ3_palace_earn_upgrade, globals::palaces + u32(p.id()) * 0xb0, {era_palace[u32(p.era())]});
	if (p.era() >= last_era) return false;
	p.era() = p.era() + 1;
	return true;
}

// The screen player's music and the era's splash; the era's free techs,
// of its LEAD record in a scenario that has them, else its
// civilization's; a scientific civilization's tech of the era; the
// barbarians' uprising where it is the second player in the era; and its
// units' art.
void enter_new_era(rc::Cpu& c, Player p, uint32_t silent, uint32_t local_arg) {
	const bool local = static_cast<uint8_t>(local_arg) != 0;
	constexpr uint32_t depth = 0x10;
	const Game game = the_game(c);
	if (p.id() == screen_player(c)) {
		call_at(c, depth, civ3_initialize_map_music, {u32(p.id()), u32(p.era()), 1});
		call_at(c, depth, civ3_advisor_close);
		if (!popups_off(c) && !multiplayer(c, depth) && game.turn() > 0) {
			call_at(c, depth, civ3_play_sound_effect, {sound_new_era});
			method_at(c, depth, civ3_era_splash_show, globals::era_splash, {u32(p.era())});
		}
	}
	const auto era_tech = [&](int32_t t) {
		if (tech(c, t).era() == p.era()) give(c, depth, p, t, 0, silent, 0, local);
	};
	const int32_t lead = p.id() >= 0 ? p.id() - 1 : p.id();
	const Scenario scenario = the_scenario(c);
	if (scenario.leader_count() > 0 && scenario.first_human_player() > -1 &&
	    scenario.leaders()[u32(lead)].custom_civ_data() != 0) {
		for (int32_t i = 0; i < the_scenario(c).leaders()[u32(lead)].start_tech_count(); ++i)
			era_tech(the_scenario(c).leaders()[u32(lead)].start_techs()[u32(i)]);
	} else {
		for (uint32_t k = 0; k < 4; ++k) {
			const int32_t t = static_cast<int32_t>(call_virtual(c, civ_of(c, p.race()).addr, biq::Civilization::get_free_tech, {k}));
			if (t > -1) era_tech(t);
		}
	}
	if (static_cast<uint8_t>(call_virtual(c, civ_of(c, p.race()).addr, biq::Civilization::has_trait, {trait_scientific}))) {
		const int32_t t = direct_at<era_free_tech>(c, depth, p, true);
		if (t != -1) give(c, depth, p, t, 0, silent, 0, local);
	}
	if (game.turn() > 0) {
		int32_t in_era = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q)
			if ((game.player_bits() & bit(nth<int32_t>(c, globals::players_id, q))) &&
			    nth<int32_t>(c, globals::players_era, q) == p.era())
				++in_era;
		if (in_era == 2) direct_at<barbarian_uprising>(c, depth, player(c, 0));
	}
	for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
		const Unit u{c.mem, the_unit_list(c).object(i)};
		if (u && u.owner() == p.id()) method_at(c, depth, civ3_unit_refresh_art, globals::unit_art, {u.addr});
	}
}

// A tech it lacks below the count, of its era or before (`this_era`: of
// its era alone), whose prerequisites it knows (or that have none), drawn
// at random among them by the game's random number; -1 for none, or where
// the list's allocation fails.
int32_t era_free_tech(rc::Cpu& c, Player p, bool this_era) {
	constexpr uint32_t depth = off(0x20, 0x1c);
	const uint32_t list = direct_at<crt::operator_new>(c, depth, u32(tech_count(c)) * 4).addr;
	if (!list) return -1;
	int32_t n = 0;
	for (int32_t t = 0; t < tech_count(c); ++t) {
		if (t == -1 || t == tech_count(c) || (tech_mask(c, t) & bit(p.id())) || t >= tech_count(c)) continue;
		const int32_t era = tech(c, t).era();
		if (era > p.era() || era == -1) continue;
		bool ready = true;
		for (uint32_t k = 0; k < 4 && ready; ++k) {
			const int32_t pre = tech(c, t).prerequisites()[k];
			ready = pre == -1 || (pre != tech_count(c) && (tech_mask(c, pre) & bit(p.id())));
		}
		if (!ready || (this_era && era != p.era())) continue;
		rc::wr32(c.mem, list + 4 * u32(n++), u32(t));
	}
	int32_t chosen = -1;
	if (n > 0) {
		const int32_t k = direct_at<random::draw>(c, depth, the_game(c).random(), u32(n)) & 0xFFFF;
		chosen = static_cast<int32_t>(rc::rd32(c.mem, list + 4 * u32(k)));
	}
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(list));
	return chosen;
}

// The barbarians' uprising (on the barbarians' player): new camps up to one
// fewer than the players in the game, then at each camp the activity times
// 8 of the advanced barbarian unit, and one of the sea unit on a sea beside
// it that is no lake; where there were camps, the screen's player hears of
// it in a city of its own (SUMMARY_BARBARIAN_EXPLOSION_CITY). The
// direction toward the sea and neighbor_offset's offsets are locals below
// the entry esp.
void barbarian_uprising(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x30, inner = 0x34, direction_at = 0xc, dx_at = 8, dy_at = 4;
	const uint32_t entry = c.esp;
	const Map map = the_map(c);
	if (p.id() != 0 || map.world().barbarian_activity() <= 0) return;
	int32_t camps = 0;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i)
		if (static_cast<uint8_t>(virtual_at(c, depth, direct_at<map::tile>(c, depth, map, i).addr, Tile::has_camp, {0})))
			++camps;
	const auto players = [&] { return std::popcount(uint32_t{the_game(c).player_bits()}); };
	for (int32_t k = 0; k < players() - camps - 1; ++k) method_at(c, depth, civ3_player_place_barbarian_camp, p.addr);
	int32_t erupted = 0;
	const auto spawn = [&](int32_t type, int32_t x, int32_t y, const Tile& camp) {
		const auto tribe = static_cast<int16_t>(virtual_at(c, inner, camp.addr, Tile::get_barbarian_tribe));
		const Unit u{c.mem, method_at(c, inner, civ3_player_spawn_unit, p.addr,
		                              {u32(type), u32(x), u32(y), u32(int32_t{tribe}), none, 0, 0, none})};
		if (u) u.experience() = 0;
	};
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(c, i & 0xFFFF, half, "player_barbarian_uprising");
		const int32_t x = plus(y & 1, times(remainder(c, i & 0xFFFF, half, "player_barbarian_uprising"), 2));
		if (!static_cast<uint8_t>(virtual_at(c, inner, tile_at(c, inner, x, y).addr, Tile::has_camp, {0}))) continue;
		++erupted;
		const int32_t cx = x & 0xFFFF, cy = y & 0xFFFF;
		for (int32_t k = 0; k < times(map.world().barbarian_activity(), 8); ++k)
			spawn(rules(c).advanced_barbarian(), cx, cy, tile_at(c, inner, x, y));
		const Field<int32_t> direction{c.mem, entry - direction_at};
		if (!static_cast<uint8_t>(method_at(c, inner, civ3_map_sea_direction, globals::map,
		                                    {u32(cx), u32(cy), u32(p.id()), direction.addr, 0})) ||
		    direction == 0)
			continue;
		const Field<int32_t> dx{c.mem, entry - dx_at}, dy{c.mem, entry - dy_at};
		direct_at<map::neighbor_offset>(c, inner, direction, gaddr<int32_t>(dx.addr), gaddr<int32_t>(dy.addr));
		const int32_t nx = wrap(map.wrap_flags() & Map::wraps_x, map.width(), plus(cx, dx));
		const int32_t ny = wrap(map.wrap_flags() & Map::wraps_y, map.height(), plus(cy, dy));
		const int16_t landmass = static_cast<int16_t>(virtual_at(c, inner, tile_at(c, inner, nx, ny).addr, Tile::get_landmass));
		if (Ptr<Continent>(c.mem, globals::map_continents)[u32(int32_t{landmass})].tile_count() <= lake_tiles) continue;
		spawn(rules(c).barbarian_sea_unit(), nx, ny, tile_at(c, inner, x, y));
	}
	if (erupted <= 0 || popups_off(c)) return;
	const City city{c, method_at(c, depth, civ3_player_city_for_message, player_at(screen_player(c)), {none, 0})};
	if (!city) return;
	text_param(c, depth, 0, city.name().addr);
	summary(c, depth, globals::str_summary_barbarian_explosion_city);
}

} // namespace civ3::players

namespace civ3::main_screen {

// Outside a network game (where it is a pending message), for each
// government the tech allows: the offer of a revolution
// (NEW_GOVERNMENT_AVAILABLE) with its civilopedia entry, until it is
// answered; the second answer starts one.
void new_government_available(rc::Cpu& c, gaddr<void> screen, int32_t t) {
	const auto who = [&] { return int32_t{Field<int32_t>(c.mem, screen.addr + main_screen_player)}; };
	constexpr uint32_t depth = 0x18;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	if (multiplayer(c, depth)) {
		const uint32_t pending = globals::mp_object + mp_pending;
		rc::wr32(c.mem, pending, pending_government);
		rc::wr32(c.mem, pending + 4, u32(t));
		for (uint32_t k = 2; k < 5; ++k) rc::wr32(c.mem, pending + 4 * k, none);
		return;
	}
	for (int32_t g = 0; g < the_scenario(c).government_count(); ++g) {
		if (multiplayer(c, depth)) return;
		if (government(c, g).required_tech() != t) continue;
		const int32_t gov = nth<int32_t>(c, globals::players_government, who());
		const uint32_t gender = method_at(c, depth, civ3_player_leader_gender, player_at(who()));
		text_param(c, depth, 0, method_at(c, depth, civ3_government_leader_title, globals::leader_titles, {u32(gov), gender}));
		text_param(c, depth, 2, government(c, nth<int32_t>(c, globals::players_government, who())).name().addr);
		const uint32_t name = government(c, g).name().addr;
		call_at(c, depth, civ3_text_param_link,
		        {0, name, method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {u32(g), link_government})});
		virtual_at(c, depth, popup, popup_text_slot, {globals::script_path, globals::str_new_government_available, none, 0, 0, 0});
		show_picture(c, depth, popup, Field<uint32_t>(c.mem, globals::government_pictures) + u32(t) * 0x2c, t);
		int32_t answer;
		while ((answer = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0}))) == 0)
			method_at(c, depth, civ3_civilopedia_open, globals::civilopedia, {government(c, g).civilopedia().addr, 1});
		if (answer == 1) method_at(c, depth, civ3_player_start_revolution, player_at(who()));
	}
}

} // namespace civ3::main_screen

CIV3_ADAPTER(player_unlock_technology, civ3::players::unlock_technology);
CIV3_ADAPTER(player_after_new_tech, civ3::players::after_new_tech);
CIV3_ADAPTER(player_advance_era, civ3::players::advance_era);
CIV3_ADAPTER(player_enter_new_era, civ3::players::enter_new_era);
CIV3_ADAPTER(player_era_free_tech, civ3::players::era_free_tech);
CIV3_ADAPTER(player_barbarian_uprising, civ3::players::barbarian_uprising);
CIV3_ADAPTER(main_screen_new_government_available, civ3::main_screen::new_government_available);

